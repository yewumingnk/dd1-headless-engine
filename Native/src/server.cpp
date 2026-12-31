#include "wire.hpp"
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <memory>
#include <cstdio>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

namespace wire {
namespace fs=std::filesystem;
constexpr size_t maxRecord=32u<<20;
constexpr size_t maxLine=65536;
constexpr char format[]="battle-session/v2";
// Reject unknown keys before dispatch, even for quit. Required fields and their types
// are checked by the operation readers, preserving not_initialized and audit_only.
string_view requestOp(const V& request) {
    auto op=field(request,"op");
    auto only=[&](std::initializer_list<string_view> allowed) {
        for(auto it=request.MemberBegin();it!=request.MemberEnd();++it) {
            auto name=str(it->name);
            if(name!="op" && std::find(allowed.begin(),allowed.end(),name)==allowed.end())
                throw Err("unknown_field");
        }
    };
    if(op=="capacity") only({"base_points","relative_bp"});
    else if(op=="health") only({"rows"});
    else if(op=="field") only({"rules","timeline","heroes","kind","instance","uid","code","march_seed","light_bp"});
    else if(op=="clock") only({"v","id","seq","timeline","serial","events"});
    else if(op=="resume") only({"path"});
    else if(op=="step") only({"action"});
    else if(op=="profile") only({"scenario","entry"});
    else if(op=="reset") only({"seed","scenario","entry"});
    else if(op=="next") only({"v","id","seq","scenario","source_uid","light_bp","surprise","town_buffs","march","battle_tile","reserves","wave_modifier"});
    else if(op=="handoff" || op=="arrival") only({"v","id","seq"});
    else if(op=="capabilities") only({});
    else if(op=="save" || op=="load" || op=="verify") only({"path"});
    else if(op=="observe" || op=="legal" || op=="advance" || op=="quit") only({});
    else throw Err("unknown_op");
    return op;
}
fs::path filePath(const V& request) {
    auto raw=field(request,"path");
    if(raw.empty() || raw.size()>2048 || raw.find('\0')!=string_view::npos ||
        raw.starts_with("\\\\") || raw.starts_with("//") || raw.find(':',2)!=string_view::npos) throw Err("bad_path");
    auto path=fs::path(std::u8string(raw.begin(),raw.end()));
    if(path.extension()!=".json") throw Err("expected_json");
    return path;
}
Doc readReplay(const V& request) {
    auto path=filePath(request);
    std::error_code err;
    const auto size=fs::file_size(path,err);
    if(err || size>maxRecord) throw Err("replay_unavailable");
    std::ifstream in(path,std::ios::binary);
    string bytes(size,'\0');
    if(!in.read(bytes.data(),std::streamsize(size))) throw Err("read_failed");
    auto doc=parse(bytes);
    if(doc.HasMember("modules") != !book().modules.empty())throw Err("module_set_mismatch");
    if(!book().modules.empty() && encode(get(doc,"modules"))!=book().modules){
        Doc expected;expected.Parse(book().modules.c_str());
        auto& actual=get(doc,"modules");
        if(!actual.IsArray()||actual.Size()!=expected.Size())throw Err("module_count_mismatch");
        for(unsigned i=0;i<expected.Size();++i)for(auto k:{"id","version","sha256"})
            if(field(actual[i],k)!=field(expected[i],k))throw Err(string("module_mismatch_")+k+"_"+std::to_string(i));
        throw Err("module_metadata_mismatch");
    }
    if(field(doc,"format")!=format || field(doc,"kernel")!=kernel || field(doc,"data")!=book().data
       || field(doc,"rng")!=generator) throw Err("version_mismatch");
    if(!doc.HasMember("hp_version")||number(doc,"hp_version")!=2||number(doc,"hp_scale")!=HP_SCALE)throw Err("hp_replay_version");
    if(!get(doc,"steps").IsArray() || get(doc,"steps").Size()>8192 || !get(doc,"initial").IsObject()
        || !doc.HasMember("scenario")) throw Err("bad_replay");
    auto& p=doc.GetAllocator();
    int count=number(doc,"step_count");
    if(count<0 || count>8192) throw Err("bad_replay_length");
    if(get(doc,"streams")!=dice(p,Dice(seedOf(doc)))) throw Err("stream_mismatch");
    return doc;
}
void saveNew(const fs::path& path,const string& bytes) {
    if(bytes.size()>maxRecord) throw Err("record_too_large");
#ifdef _WIN32
    FILE* f=nullptr;
    if(_wfopen_s(&f,path.c_str(),L"wbx")!=0) throw Err("cannot_create_or_exists");
#else
    FILE* f=std::fopen(path.c_str(),"wbx");
    if(!f) throw Err("cannot_create_or_exists");
#endif
    size_t done=std::fwrite(bytes.data(),1,bytes.size(),f);
    if(std::fclose(f)!=0 || done!=bytes.size()) throw Err("write_failed");
    std::ifstream in(path,std::ios::binary);
    string back(bytes.size(),'\0');
    if(!in.read(back.data(),std::streamsize(back.size())) || back!=bytes) throw Err("readback_failed");
}
string difference(const V& expect,const V& actual,const string& path="frame") {
    if(expect.GetType()!=actual.GetType()) return path;
    if(expect.IsObject()) {
        // Preserve canonical field priority, independent of the file's property order.
        for(auto it=actual.MemberBegin();it!=actual.MemberEnd();++it) {
            auto hit=expect.FindMember(it->name);
            auto child=path+"."+string(str(it->name));
            if(hit==expect.MemberEnd()) return child;
            if(hit->value!=it->value) return difference(hit->value,it->value,child);
        }
    } else if(expect.IsArray()) {
        for(j::SizeType i=0;i<std::min(expect.Size(),actual.Size());++i)
            if(expect[i]!=actual[i]) return difference(expect[i],actual[i],path+"["+to_string(i)+"]");
    }
    return path;
}

#include "handoff.inc"

class Server {
    bool audit;
    int lastId=0;
    std::unique_ptr<Admission> party;
    std::unique_ptr<Battle> sim;
    Observation arrival;
    string initialEntry;
    Scene firstScene=0;
    u32 seed=0;
    // A trace is kept only in the verifier. Training never accumulates previous frames.
    std::vector<string> frames,inputs;
    string hash;
    std::optional<Doc> replay;
    bool failed=false;
    int fresh() const {
        if(lastId>=2147483646) throw Err("sessions_exhausted");
        return lastId+1;
    }
    void setup(Scene scenario,u32 requested,const V& request) {
        auto id=fresh();
        if(book().scenes[scenario].requiresEntry && !request.HasMember("entry")) throw Err("entry_required");
        auto start=request.HasMember("entry")?readParty(get(request,"entry"),scenario):nullptr;
        string raw=start?encode(get(request,"entry")):string{};
        Observation boundary;
        auto created=std::make_unique<Battle>(scenario,requested,id,true,start.get(),&boundary);
        sim=std::move(created);
        party=std::move(start);
        arrival=std::move(boundary);
        firstScene=scenario; initialEntry=std::move(raw);
        lastId=id; seed=requested;
        frames.clear(); inputs.clear(); replay.reset(); hash.clear(); failed=false;
        if(audit) record();
    }
    void record() {
        Doc d;
        auto f=frame(d.GetAllocator(),*sim);
        hash=field(f,"hash");
        frames.push_back(encode(f));
    }
    void save(const V& request) {
        if(replay) throw Err("replay_read_only");
        Doc doc(j::kObjectType);
        auto& p=doc.GetAllocator();
        if(!book().modules.empty()){
            Doc manifest;manifest.Parse(book().modules.c_str());put(p,doc,"modules",copy(p,manifest));
        }
        put(p,doc,"format",format); put(p,doc,"kernel",kernel); put(p,doc,"data",book().data);
        put(p,doc,"rng",generator); put(p,doc,"seed",seed); put(p,doc,"streams",dice(p,Dice(seed)));
        put(p,doc,"scenario",book().scenes[firstScene].key);
        if(!initialEntry.empty()){
            auto entry=copy(p,parse(initialEntry));
            for(auto& h:entry["heroes"].GetArray())if(!h.HasMember("hp_scale")){
                h["hp"].SetInt(readHp(h));put(p,h,"hp_scale",HP_SCALE);put(p,h,"hp_version",2);
            }
            put(p,doc,"entry",std::move(entry));
        }
        put(p,doc,"hp_version",2);put(p,doc,"hp_scale",HP_SCALE);
        put(p,doc,"initial",copy(p,parse(frames[0])));
        put(p,doc,"step_count",int(inputs.size()));
        auto steps=array();
        for(size_t i=0;i<inputs.size();++i) {
            auto step=obj();
            put(p,step,"input",copy(p,parse(inputs[i])));
            put(p,step,"frame",copy(p,parse(frames[i+1])));
            steps.PushBack(step,p);
        }
        put(p,doc,"steps",std::move(steps));
        saveNew(filePath(request),encode(doc)+"\n");
    }
    // Replay actions are stored with the normalized instance 1. Check it before binding the new process.
    bool accept(const V& req,string_view op,bool fromFile) {
        auto& s=sim->observe();
        int live=s.id;
        if(op=="clock"){
            if(!party || number(req,"v")!=version || number(req,"id")!=(fromFile?1:live) ||
               number(req,"seq")!=s.seq || field(req,"timeline")!=s.clock.uid || s.clock.uid.empty())return false;
            const auto& batch=get(req,"events");
            if(!batch.IsArray() || !batch.Size() || batch.Size()>64) throw Err("clock_batch");
            auto draft=std::make_unique<Battle>(*sim);
            auto boundary=arrival;
            int serial=bounded(req,"serial",1,1000000);
            for(const auto& item:batch.GetArray()){
                auto opName=field(item,"kind");
                int instance=0,code=0; string_view source; Pace pace=Pace::Holder;
                if(opName=="travel"){
                    fields(item,{"kind","uid","instance","code","op","key","src","turns","gate","stat","march_seed","combat"});
                    instance=bounded(item,"instance",1,int(party->heroes.size()));
                    if(field(item,"uid")!=party->uids[instance-1])throw Err("clock_identity");
                    code=bounded(item,"code",-1000000,1000000);
                    auto& q=draft->travel;
                    q.op=field(item,"op"); q.key=field(item,"key");q.src=field(item,"src");
                    q.turns=bounded(item,"turns",0,1000000);q.gate=bounded(item,"gate",0,10);
                    q.combat=bounded(item,"combat",0,1)!=0;
                    q.stat=-1;
                    for(int j=0;j<int(Buff::Count);++j)if(field(item,"stat")==effectCodes[j])q.stat=j;
                    draft->marchSeed=bounded(item,"march_seed",0,2147483647);
                }else if(opName=="touch" || opName=="attach"){
                    instance=bounded(item,"instance",1,int(party->heroes.size()));
                    if(field(item,"uid")!=party->uids[instance-1])throw Err("clock_identity");
                    if(opName=="touch"){
                        fields(item,{"kind","uid","instance","code"});code=number(item,"code");
                    }else{
                        fields(item,{"kind","uid","instance","origin","pace"});source=field(item,"origin");
                        auto value=field(item,"pace");
                        int n=0;
                        while(n<5 && value!=paceName(Pace(n))) ++n;
                        if(n==5)throw Err("clock_pace");
                        pace=Pace(n);
                    }
                }else if((opName=="forward" || opName=="back") && item.HasMember("march_seed")){
                    fields(item,{"kind","march_seed","light_bp"});
                    draft->marchSeed=bounded(item,"march_seed",0,2147483647);
                    draft->marchLight=bounded(item,"light_bp",0,10000);
                }else if(opName=="walk_pressure" || opName=="reverse_pressure"){
                    fields(item,{"kind","instance","uid","code","march_seed"});
                    instance=bounded(item,"instance",1,int(party->heroes.size()));
                    if(field(item,"uid")!=party->uids[instance-1])throw Err("clock_identity");
                    code=bounded(item,"code",1,200);draft->marchSeed=bounded(item,"march_seed",0,2147483647);
                }else if(opName=="abandon"){fields(item,{"kind","penalty"});code=number(item,"penalty");}
                else fields(item,{"kind"});
                if(batch.Size()>1 && opName!="touch" && opName!="attach")throw Err("clock_boundary_batch");
                try{draft->clockEvent(opName,serial,instance,code,source,pace,boundary,serial==number(req,"serial")); ++serial;}
                catch(const std::invalid_argument& e){throw Err(e.what());}
            }
            sim=std::move(draft); arrival=std::move(boundary);
            if(audit && !fromFile){
                Doc d(j::kObjectType); d.CopyFrom(req,d.GetAllocator());d["id"].SetInt(1);
                inputs.push_back(encode(d));
            }
        } else if(op=="step") {
            auto a=decode(get(req,"action"));
            if(fromFile && a.id!=1) return false;
            if(fromFile) a.id=live;
            if(!sim->submit(a)) return false;
            if(audit && !fromFile) {
                Doc d(j::kObjectType); auto& p=d.GetAllocator();
                put(p,d,"op","step"); put(p,d,"action",action(p,a,true));
                inputs.push_back(encode(d));
            }
        } else if(op=="next") {
            int id=number(req,"id"), v=number(req,"v"), seq=number(req,"seq");
            if(fromFile && id!=1) return false;
            Scene dest=req.HasMember("scenario")?sceneOf(req):-1;
            if(dest<0 && (party || req.HasMember("source_uid") || req.HasMember("light_bp") || req.HasMember("surprise"))) return false;
            Surprise surprise=dest>=0?checkEnvironment(req,book().scenes[dest]):Surprise::None;
            if(dest>=0 && party && !req.HasMember("source_uid")) throw Err("entry_origin");
            if(dest>=0 && req.HasMember("source_uid")) checkOrigin(req,dest);
            int light=req.HasMember("light_bp")?bounded(req,"light_bp",0,10000):-1;
            Observation boundary;
            const auto town=townAtBoundary(req,party.get());
            int tile=0;
            if(req.HasMember("battle_tile")){
                const auto mode=field(req,"battle_tile");
                tile=mode=="hall"?1:mode=="room"?2:0;
                if(!tile || req.HasMember("march"))throw Err("battle_tile");
            }
            std::vector<const Spawn*> reserves;
            if(req.HasMember("reserves")){
                const auto& rows=get(req,"reserves");
                if(dest<0||!rows.IsArray()||rows.Size()>128||req.HasMember("march"))return false;
                for(auto& row:rows.GetArray()){
                    if(!row.IsObject()||!row.HasMember("scenario"))return false;
                    const auto& group=book().scenes.at(sceneOf(row));
                    if(group.region!=book().scenes[dest].region)return false;
                    int take=bounded(row,"take",1,int(group.enemies.size()));
                    for(int i=0;i<take;++i)reserves.push_back(&group.enemies[i]);
                }
            }
            if(req.HasMember("march")) {
                if(!s.clock.uid.empty())throw Err("clock_double_input");
                if(book().format<17 || !party || dest<0) return false;
                const auto& moves=get(req,"march");
                if(!moves.IsArray() || moves.Size()>1024) return false;
                auto draft=std::make_unique<Battle>(*sim);
                for(const auto& e:moves.GetArray()) {
                    if(!e.IsObject() || e.MemberCount()!=2) return false;
                    fields(e,{"instance","code"});
                    if(!draft->march(number(e,"instance"),number(e,"code"))) return false;
                }
                if(!draft->next(v,fromFile?live:id,seq,dest,light,&boundary,surprise,town)) return false;
                boundary.marchEvents=int(moves.Size());
                sim=std::move(draft);
            } else {
                if(v!=version||seq!=s.seq||(!fromFile&&id!=live))return false;
                sim->waveModifier=req.HasMember("wave_modifier")?bounded(req,"wave_modifier",0,1023):-1;
                sim->incoming=std::move(reserves);sim->waveCursor=0;sim->waveVacancies=0;
                if(!sim->next(v,fromFile?live:id,seq,dest,light,&boundary,surprise,town,tile))return false;
            }
            arrival=std::move(boundary);
            if(audit && !fromFile) {
                Doc d(j::kObjectType); auto& p=d.GetAllocator();
                put(p,d,"op","next"); put(p,d,"v",v); put(p,d,"id",1); put(p,d,"seq",seq);
                for(auto k:{"scenario","source_uid","light_bp","surprise","town_buffs","march","battle_tile","reserves","wave_modifier"}) if(req.HasMember(k)) put(p,d,k,copy(p,req[k]));
                inputs.push_back(encode(d));
            }
        } else return false;
        if(audit && !fromFile) record();
        return true;
    }
    bool verifyFrame(Doc& reply,bool initial) {
        auto& p=reply.GetAllocator();
        auto& steps=get(*replay,"steps");
        const int index=sim->observe().seq+(initial?0:1);
        int declared=number(*replay,"step_count");
        if(!initial && (failed || index>std::max(declared,int(steps.Size())))) throw Err(failed?"replay_stopped":"replay_end");
        if(!initial && (unsigned(index)>steps.Size() || index>declared)) {
            failed=true;
            auto diff=obj();
            put(p,diff,"index",index);
            put(p,diff,"message",index>declared?"回放多出未声明的步骤":"回放截断，缺少已声明的步骤");
            put(p,diff,"before",frame(p,*sim)); put(p,diff,"expected",V()); put(p,diff,"actual",frame(p,*sim));
            put(p,reply,"diff",std::move(diff));
            return false;
        }
        V before=initial?V():frame(p,*sim);
        const V& entry=initial?*replay:steps[unsigned(index-1)];
        bool valid=true;
        if(!initial) {
            try {
                auto& input=get(entry,"input");
                valid=accept(input,requestOp(input),true);
            }
            catch(const Err&) { valid=false; }
        }
        auto actual=frame(p,*sim);
        hash=field(actual,"hash");
        const char* k=initial?"initial":"frame";
        auto expected=entry.IsObject() && entry.HasMember(k)?copy(p,entry[k]):V();
        if(valid && expected==actual) return true;
        failed=true;
        auto diff=obj();
        put(p,diff,"index",index);
        put(p,diff,"message",valid?("首个差异 · "+difference(expected,actual)):"回放输入不合法或序号过期");
        put(p,diff,"before",std::move(before)); put(p,diff,"expected",std::move(expected)); put(p,diff,"actual",std::move(actual));
        put(p,reply,"diff",std::move(diff));
        return false;
    }
    void process(const V& req,string_view op,Doc& reply) {
        if(op=="capacity"){
            int cap=hpCapacity(bounded(req,"base_points",1,10000),number(req,"relative_bp"));
            put(reply.GetAllocator(),reply,"max_hp",std::max(HP_SCALE,cap));return;
        }
        if(op=="health"){
            auto& p=reply.GetAllocator();auto results=array();auto& rows=get(req,"rows");
            if(!rows.IsArray()||rows.Size()>1024)throw Err("health_rows");
            for(auto& row:rows.GetArray()){
                fields(row,{"hp","max_hp","hp_version","hp_scale"});
                int current=readHp(row),cap=readHp(row,"max_hp");
                if(cap<HP_SCALE||current>cap)throw Err("health_range");
                auto item=obj(); health(p,item,current,cap);results.PushBack(item,p);
            }
            put(p,reply,"rows",std::move(results));return;
        }
        if(op=="field"){if(sim)throw Err("road_session");fieldTransaction(req,reply);return;}
        bool verify=op=="verify";
        if((op=="save" || op=="load" || op=="advance" || verify) && !audit) throw Err("audit_only");
        if(op=="capabilities") {
            auto& p=reply.GetAllocator(); auto info=obj();
            put(p,info,"hp_version",2);put(p,info,"hp_scale",HP_SCALE);put(p,info,"v",version); put(p,info,"kernel",kernel); put(p,info,"rules_sha256",book().data);
            put(p,info,"entry","battle.entry/1"); put(p,info,"transfer","battle.transfer/1");
            put(p,info,"dynamic_sources",book().expedition.enabled && book().expedition.resolve.enabled);
            put(p,info,"live_session",true); put(p,info,"audit",audit);
            put(p,info,"schema",book().format);put(p,info,"timeline",1);
            if(book().format>=17) put(p,info,"journey_march",1);
        if(book().format>=18) {
            put(p,info,"extra_targets",1); put(p,info,"ally_support",1);
            put(p,info,"target_scores",book().recipientScores?"per_recipient_stress_scaled":"legacy_split");
            put(p,info,"target_rules_native_verified",false);
        }
            if(!book().offers.empty()) {
                put(p,info,"offers",int(book().offers.size()));
                put(p,info,"situations",int(book().scenes.size()));
                put(p,info,"ordinary_requires","offer_ref");
            }
            if(book().format>=9) {
                put(p,info,"gear_rows",int(book().gear.size()));
                put(p,info,"max_gear_level",4);
                put(p,info,"gear_identity","uid");
            }
            put(p,info,"mode","base");
            auto available=array();
            for(auto f:{"uid","instance","rank","def","hp","hp_scale","hp_version","stress","skills","weapon_ref","armour_ref","trait","diseases",
                        "resolve_level","scar","heart_injury","heart_recovery"})
                available.PushBack(val(p,f),p);
            if(!book().expedition.quirks.empty()) available.PushBack(val(p,"quirks"),p);
            if(!book().expedition.trinkets.empty()) {
                available.PushBack(val(p,"trinkets"),p);
                put(p,info,"trinket_rows",int(book().expedition.trinkets.size()));
                put(p,info,"quirk_rows",int(book().expedition.quirks.size()));
                put(p,info,"trinket_slots",2);
            }
            if(book().format>=15) {
                put(p,info,"timed_resistance",true);
                put(p,info,"target_random_terms","sum");
                put(p,info,"monster_spaces",book().format>=16?"brain_counted_width":"occupied_including_corpses");
                if(book().format>=16) {
                    put(p,info,"zero_skill_weight",book().conditionalSelection?"sole_or_end_turn":"missing_rule");
                    put(p,info,"zero_skill_weight_native_verified",false);
                }
            }
            if(book().format>=14) {
                put(p,info,"horror_clock","turn_open");
                put(p,info,"horror_stacks","independent");
                put(p,info,"horror_difficulty",book().horrorDifficulty?"source_monster":"none");
                put(p,info,"horror_native_verified",false);
            }
            if(book().format>=13) {
                put(p,info,"guard_clock","protected_turn_end");
                put(p,info,"guard_area",book().partialGuard?"outside_targets":"none");
                put(p,info,"guard_stun",book().stunBreaksGuard?"end_outgoing":"suspend");
                put(p,info,"guard_native_verified",false);
            }
            if(!book().expedition.town.empty()) {
                put(p,info,"town_groups",int(book().expedition.town.size()));
                put(p,info,"town_clock","campaign");
                put(p,info,"entry_effects","empty_only");
                available.PushBack(val(p,"effects"),p);
                available.PushBack(val(p,"town_buffs"),p);
            }
            put(p,info,"supported_hero_fields",std::move(available));
            auto supported=array();
            for(int i=0;i<(book().format>=8?3:1);++i) supported.PushBack(val(p,surprises[i]),p);
            put(p,info,"supported_surprise",std::move(supported));
            put(p,info,"requires_entry",std::any_of(book().scenes.begin(),book().scenes.end(),[](const Scenario& s) { return s.requiresEntry; }));
            put(p,reply,"capabilities",std::move(info)); return;
        }
        if(op=="profile") {
            if(!audit)throw Err("audit_only");
            Doc rows(j::kArrayType);
            readParty(get(req,"entry"),sceneOf(req),&rows);
            auto& p=reply.GetAllocator();
            put(p,reply,"profiles",copy(p,rows));
            return;
        }
        if(op=="reset") { setup(sceneOf(req),seedOf(req),req); return; }
        if(op=="resume"){
            if(!audit || sim)throw Err("resume_fresh_reader");
            Server restored(true);
            restored.process(req,"verify",reply);
            if(restored.sim->observe().clock.uid.empty())throw Err("timeline_required");
            auto& file=*restored.replay;
            // setup() already recorded the verified initial frame.
            for(const auto& step:get(file,"steps").GetArray()){
                restored.inputs.push_back(encode(get(step,"input")));
                restored.frames.push_back(encode(get(step,"frame")));
            }
            restored.replay.reset(); *this=std::move(restored); return;
        }
        if(op=="load" || verify) {
            auto file=readReplay(req);
            auto scenario=sceneOf(file);
            setup(scenario,seedOf(file),file);
            replay.emplace(std::move(file));
            if(!verifyFrame(reply,true)) throw Err("divergence");
            if(verify) {
                const auto n=std::max(get(*replay,"steps").Size(),unsigned(number(*replay,"step_count")));
                while(unsigned(sim->observe().seq)<n) {
                    Doc delta(j::kObjectType);
                    if(!verifyFrame(delta,false)) { reply.Swap(delta); throw Err("divergence"); }
                }
            }
            return;
        }
        if(!sim) throw Err("not_initialized");
        if(op=="observe" || op=="legal") return;
        if(op=="handoff" || op=="arrival") {
            const auto& s=sim->observe();
            if(replay) throw Err("replay_read_only");
            if((s.clock.pending || s.clock.closed || s.clock.home) && !(op=="handoff" && s.clock.home && s.clock.closed))throw Err("clock_boundary");
            if(number(req,"v")!=version || number(req,"id")!=s.id || number(req,"seq")!=s.seq)
                throw Err("illegal_or_stale");
            if(op=="arrival" && (arrival.id!=s.id || arrival.battle!=s.battle)) throw Err("no_arrival");
            auto& p=reply.GetAllocator();
            put(p,reply,"transfer",handoff(p,*sim,op=="arrival"?&arrival:nullptr));
            if(audit && op=="arrival") {
                auto positions=array();
                for(auto& u:arrival.units)if(u.alive()&&!u.hero()){
                    auto unit=obj(); put(p,unit,"id",u.id); put(p,unit,"rank",u.rank);
                    put(p,unit,"def",u.def().key); put(p,unit,"width",u.width());
                    positions.PushBack(unit,p);
                }
                put(p,reply,"arrival_enemies",std::move(positions));
            }
            return;
        }
        if(op=="advance") {
            if(!replay) throw Err("no_replay");
            if(!verifyFrame(reply,false)) throw Err("divergence");
            return;
        }
        if(op=="save") { save(req); return; }
        if(op!="clock" && op!="step" && op!="next") throw Err("unknown_op");
        if(replay) throw Err("replay_read_only");
        if(audit && inputs.size()>=8192) throw Err("record_limit");
        if(!accept(req,op,false)) throw Err("illegal_or_stale");
    }
public:
    explicit Server(bool auditMode):audit(auditMode) {}
    string respond(string_view line,bool& quit) {
        Doc out(j::kObjectType);
        string error;
        try {
            auto msg=parse(line);
            auto op=requestOp(msg);
            if(op=="quit") { quit=true; return "{\"ok\":true}"; }
            process(msg,op,out);
        } catch(const Err& e) { error=e.what(); }
          catch(const std::exception&) { error="request_failed"; }
        auto& p=out.GetAllocator();
        put(p,out,"ok",error.empty()); put(p,out,"error",error);
        put(p,out,"state",sim?state(p,sim->observe()):V());
        put(p,out,"legal",sim?legal(p,*sim):array());
        put(p,out,"events",sim?journal(p,*sim):array());
        if(sim&&audit){auto fs=array();for(auto& f:sim->facts64)fs.PushBack(val(p,f),p);put(p,out,"facts",std::move(fs));}
        if(sim && std::getenv("HERO21_PRIVATE_CURSOR")) {
            Doc snapshot(j::kObjectType);
            put(snapshot.GetAllocator(),snapshot,"cursor",dice(snapshot.GetAllocator(),Auditor::data(*sim).rng));
            std::cerr<<encode(snapshot)<<std::endl;
        }
        if(audit && sim) {
            auto meta=obj(); put(p,meta,"hash",hash); put(p,meta,"index",sim->observe().seq);
            put(p,meta,"total",replay?std::max(int(get(*replay,"steps").Size()),number(*replay,"step_count")):-1);
            put(p,meta,"seed",seed);
            put(p,meta,"details",details(p,*sim));
            auto chain=array();
            for(const auto& e:sim->events()){
                auto a=obj(); const auto& t=e.trace;
                if(book().reactionAudit){
                    if(e.rule){
                        put(p,a,"effect_uid",e.rule->origin.uid);put(p,a,"effect",e.rule->key);
                    }
                    put(p,a,"detail",e.detail);put(p,a,"value",e.value);
                    if(e.type==Type::Hit||e.type==Type::Miss||e.type==Type::Heal){
                        put(p,a,"crit_allowed",e.audit.permitted);put(p,a,"crit_bp",e.audit.crit);
                        if(e.type==Type::Heal){
                            put(p,a,"base",e.audit.raw);put(p,a,"multiplier",e.audit.limit);put(p,a,"rounded",e.audit.chance);
                        }else{
                            put(p,a,"raw",e.audit.raw);put(p,a,"cap",e.audit.limit);put(p,a,"chance",e.audit.chance);put(p,a,"roll",e.audit.roll);
                        }
                    }
                    if(e.type==Type::Damage)for(auto& q:sim->strikes())if(q.event==e.n){
                        put(p,a,"base",q.base);put(p,a,"factor",q.scaleBP);put(p,a,"protection",q.protectionBP);
                        put(p,a,"critical",q.critical);put(p,a,"crit_scale",params().crit_scale);put(p,a,"amount",q.damage);
                    }
                }
                put(p,a,"event",e.n);put(p,a,"parent",t.parent);put(p,a,"holder",t.holder);
                put(p,a,"iid",t.instance);put(p,a,"requested",t.requested);put(p,a,"actual",e.type==Type::Intercept?e.after:e.target);
                auto draws=array();
                for(auto x:t.draws)draws.PushBack(j::Value().SetUint64(x),p);
                put(p,a,"draws",std::move(draws));chain.PushBack(a,p);
            }
            put(p,meta,"causality",std::move(chain));
            put(p,out,"audit",std::move(meta));
        }
        return encode(out);
    }
};
}
int serve(bool audit) {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY); _setmode(_fileno(stdout),_O_BINARY);
#endif
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    wire::Server server(audit);
    bool stop=false;
    std::string line;
    while(!stop && std::getline(std::cin,line)) {
        if(line.size()>wire::maxLine) line.clear();
        std::cout<<server.respond(line,stop)<<'\n'<<std::flush;
        if(!std::cout) break;
    }
    return 0;
}


