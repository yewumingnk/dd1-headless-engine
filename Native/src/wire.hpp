#pragma once
#include "display.hpp"
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace wire {
namespace j=rapidjson;
using namespace battle;
using std::string;
using std::to_string;
using Doc=j::Document;
using V=j::Value;
using Pool=Doc::AllocatorType;
using Err=std::runtime_error;
inline V obj() { return V(j::kObjectType); }
inline V array() { return V(j::kArrayType); }
inline V val(Pool& p,string_view s) { return V(s.data()?s.data():"",j::SizeType(s.size()),p); }
inline V val(Pool&,long long n){V q;q.SetInt64(n);return q;}
inline V val(Pool&,int n) { return V(n); }
inline V val(Pool&,u32 n) { return V(n); }
inline V val(Pool&,bool b) { return V(b); }
inline V val(Pool& p,const char* s) { return val(p,string_view(s)); }
inline V val(Pool&,V&& v) { return std::move(v); }
template<class T> void put(Pool& p,V& o,string_view k,T&& v) {
    o.AddMember(val(p,k),val(p,std::forward<T>(v)),p);
}
inline void health(Pool& p,V& o,int current,int cap){
    put(p,o,"hp_version",2);put(p,o,"hp_scale",HP_SCALE);
    put(p,o,"hp",current);put(p,o,"max_hp",cap);
    put(p,o,"hp_display",hpPanel(current));put(p,o,"max_hp_display",hpPanel(cap));
}
inline V copy(Pool& p,const V& v) { return V(v,p); }
inline string_view str(const V& s) {
    if(!s.IsString()) throw Err("bad_string");
    return {s.GetString(),s.GetStringLength()};
}
inline const V& get(const V& o,const char* key) {
    if(!o.IsObject() || !o.HasMember(key)) throw Err(std::string("missing_field:")+key);
    return o[key];
}
inline string_view field(const V& o,const char* key) { return str(get(o,key)); }
inline int number(const V& o,const char* key) {
    auto& v=get(o,key);
    if(!v.IsInt()) throw Err("bad_integer");
    return v.GetInt();
}
inline u32 seedOf(const V& o) {
    auto& v=get(o,"seed");
    if(!v.IsUint()) throw Err("bad_seed");
    return v.GetUint();
}
inline Scene sceneOf(const V& o) {
    string_view name=o.HasMember("scenario")?field(o,"scenario"):"judgement";
    int i=book().scene(name);
    if(i>=0) return i;
    throw Err("unknown_scenario");
}
inline void validate(const V& v,int depth=0,bool pack=false,bool sourceTable=false) {
    if(depth>22) throw Err("json_too_deep");
    if(v.IsObject()) {
        if(v.MemberCount()>(sourceTable?8192u:64u)) throw Err("too_many_fields");
        std::unordered_set<string_view> names;
        for(auto it=v.MemberBegin();it!=v.MemberEnd();++it) {
            const auto k=str(it->name);
            if(k.find('\0')!=string_view::npos || (sourceTable?!names.insert(k).second:v.FindMember(it->name)!=it))
                throw Err("bad_or_duplicate_key");
            validate(it->value,depth+1,false,pack && depth==0 && k=="sources");
        }
    } else if(v.IsArray()) for(auto& item:v.GetArray()) validate(item,depth+1);
}
inline Doc parse(string_view text,bool pack=false) {
    Doc d;
    if(text.find('\0')!=string_view::npos || d.Parse<j::kParseValidateEncodingFlag|j::kParseIterativeFlag>(text.data(),text.size()).HasParseError() || !d.IsObject())
        throw Err("bad_json");
    validate(d,0,pack);
    return d;
}
inline string encode(const V& v) {
    j::StringBuffer b;
    j::Writer<j::StringBuffer> w(b);
    if(!v.Accept(w)) throw Err("encoding_failed");
    return {b.GetString(),b.GetSize()};
}
inline string hex(u64 n) {
    string s(16,'0');
    for(int i=15;i>=0;--i,n>>=4) s[i]="0123456789abcdef"[n&15];
    return s;
}
inline string digest(string_view bytes) {
    // FNV is a regression summary only. Replay verification also compares the entire frame.
    u64 hash=14695981039346656037ULL;
    for(unsigned char b:bytes) { hash^=b; hash*=1099511628211ULL; }
    return hex(hash);
}
inline V dice(Pool& p,const Dice& d) {
    auto r=obj();
    auto& ex=book().expedition;
    int count=book().format>=8?int(Stream::Count):
        (ex.resolve.enabled || ex.stall.enabled || ex.illness.capacity)?int(Stream::Opening):int(Stream::Resolve);
    for(int i=0;i<count;++i) put(p,r,streams[i],hex(d.value[i]));
    return r;
}
inline void recipients(Pool& p,V& o,const Recipients& group,bool random=false) {
    if(!group.front()) return;
    auto items=array();
    for(int id:group) if(id) items.PushBack(id,p);
    put(p,o,random?"random_targets":"targets",std::move(items));
}
inline V action(Pool& p,const Action& a,bool normal=false) {
    auto o=obj();
    put(p,o,"v",a.v); put(p,o,"id",normal?1:a.id); put(p,o,"seq",a.seq);
    put(p,o,"actor",a.actor); put(p,o,"skill",key(a.skill)); put(p,o,"target",a.target); put(p,o,"name",skillName(a.skill));
    put(p,o,"ref",abilityRef(a.skill)); put(p,o,"iid",a.iid);
    recipients(p,o,a.targets,a.target==0);
    if(a.remaining) put(p,o,"remaining",a.remaining);
    return o;
}
inline Action decode(const V& o) {
    string_view name=field(o,"skill");
    if(o.MemberCount()!=(o.HasMember("name")?9u:8u)+(o.HasMember("targets")?1u:0u)
        +(o.HasMember("random_targets")?1u:0u)+(o.HasMember("remaining")?1u:0u)) throw Err("bad_action");
    const auto ref=field(o,"ref");
    Skill k=Invalid;
    for(int i=Retreat;i<0;++i) if(abilityRef(i)==ref) {k=i;break;}
    if(k==Invalid) {
        auto it=book().byRef.find(string(ref));
        if(it==book().byRef.end()) throw Err("unknown_skill");
        k=it->second;
    }
    if(key(k)!=name || (o.HasMember("name") && field(o,"name")!=skillName(k))) throw Err("bad_action");
    Action a{number(o,"v"),number(o,"id"),number(o,"seq"),number(o,"actor"),k,number(o,"target"),number(o,"iid")};
    if(o.HasMember("remaining")!=(k>=0 && book().skills[k].limit>0)) throw Err("bad_action");
    if(o.HasMember("remaining")) {
        a.remaining=number(o,"remaining");
        if(a.remaining<=0 || a.remaining>book().skills[k].limit) throw Err("bad_action");
    }
    if(o.HasMember("targets")!=(k>=0 && book().skills[k].group)) throw Err("bad_action");
    const bool random=k>=0 && book().skills[k].random;
    if(o.HasMember("random_targets")!=random || (random?a.target!=0:a.target<=0)) throw Err("bad_action");
    if(random || o.HasMember("targets")) {
        auto& list=get(o,random?"random_targets":"targets");
        if(!list.IsArray() || list.Empty() || list.Size()>a.targets.size()) throw Err("bad_action");
        int i=0;
        for(auto& item:list.GetArray()) {
            if(!item.IsInt() || item.GetInt()<=0 || std::find(a.targets.begin(),a.targets.end(),item.GetInt())!=a.targets.end())
                throw Err("bad_action");
            a.targets[i++]=item.GetInt();
        }
        if(!random && a.targets.front()!=a.target) throw Err("bad_action");
    }
    return a;
}
constexpr string_view effectCodes[]={
    "bleed","blight","blind","protection","speed","healing","poison_chance","mark","stun","recovery",
    "precision","dodge","crit","crit_received","bleed_chance","bleed_resist","blight_resist","stun_resist","debuff_resist","move_resist",
    "damage","damage_marked","damage_bleeding","damage_blighted","damage_stunned","stress_received","stress_healing","damage_received","healing_received","stealth",
    "crit_received_marked","max_hp","dodge_scale","disease_resist","death_resist","resolve_bonus","trap_resist","horror","stress_heal_received","stun_chance","debuff_chance","move_chance","pierce","untaggable","burn_hit","burn","hot","burn_decay","guard_block","launch_any","target_any","ignore_stealth","burn_power","wildfire","poison_duration","guard_length","hot_length","wild","reflection","shuffle_tick"
};
static_assert(std::size(effectCodes)==int(Buff::Count));
inline V trinketList(Pool& p,const Unit& u) {
    auto result=array();
    for(auto& worn:u.trinkets) if(worn.item) {
        auto item=obj();
        put(p,item,"iid",worn.iid); put(p,item,"uid",worn.uid);
        if(worn.slot>=0)put(p,item,"slot",worn.slot);
        if(worn.item->charges>=0)put(p,item,"spent",worn.spent);
        put(p,item,"def",worn.item->key); put(p,item,"ref",worn.item->origin.uid);
        result.PushBack(item,p);
    }
    return result;
}
inline V attributes(Pool& p,const Unit& u) {
    auto a=obj();
    put(p,a,"base_hp",hpTicks(u.baseHp())); health(p,a,u.hp,u.maxHp());
    put(p,a,"base_speed",u.baseSpeed()); put(p,a,"speed",u.speed());
    put(p,a,"base_low",u.baseLow()); put(p,a,"base_high",u.baseHigh());
    put(p,a,"base_dodge_bp",u.baseDodge()); put(p,a,"dodge_bp",u.defense(0));
    put(p,a,"base_protection_bp",u.baseProt()); put(p,a,"protection_bp",u.protection());
    put(p,a,"survival_bp",u.survival());
    put(p,a,"base_accuracy_bp",u.baseAcc()); put(p,a,"base_crit_bp",u.baseCrit());
    for(auto b:{Buff::Damage,Buff::Crit,Buff::MaxHp,Buff::Precision,Buff::StressReceived})
        put(p,a,(string(effectCodes[int(b)])+"_bp").c_str(),u.sum(b));
    return a;
}
inline V appliedPassives(Pool& p,const Unit& u) {
    auto stats=obj();
    for(int i=0;i<int(Buff::Count);++i) {
        const int value=book().format>=18?u.passive(Buff(i)):u.permanent[i];
        if(!value) continue;
        auto name=i==int(Buff::PoisonChance)?"blight_chance":i==int(Buff::ResolveBonus)?"resolve_check":effectCodes[i].data();
        put(p,stats,name,value);
    }
    return stats;
}
inline V townList(Pool& p,const Unit& u) {
    auto result=array();
    const auto& options=book().expedition.town;
    for(size_t i=0;i<options.size();++i) if(u.townMask&(u32(1)<<i))
        for(const auto& id:options[i].ids) result.PushBack(val(p,id),p);
    return result;
}
inline V quirkList(Pool& p,const Unit& u) {
    auto names=array();
    if(u.quirks) for(int n:*u.quirks) names.PushBack(val(p,book().expedition.quirks[n].key),p);
    return names;
}
inline void guardView(Pool& p,V& row,const Unit& u) {
    if(u.guarding) put(p,row,"guarding",u.guarding);
    if(u.wards.size()>1){auto ids=array();for(int id:u.wards)ids.PushBack(id,p);put(p,row,"guard_targets",std::move(ids));}
    if(u.guardedBy) {
        put(p,row,"guarded_by",u.guardedBy);
        if(u.guardRule->cross)put(p,row,"cross_guard",true);
        put(p,row,"guard_turns",u.guardTurns);
        put(p,row,"guard_iid",u.guardIid);
        put(p,row,"guard_effect_uid",u.guardRule->origin.uid);
    }
}
inline const char* paceName(Pace pace) {
    static constexpr const char* names[]={"holder","round","tile","room","week","encounter","quest"};
    return names[int(pace)];
}
inline V state(Pool& p,const Observation& s,bool normal=false) {
    auto o=obj(), units=array();
    put(p,o,"v",version); put(p,o,"id",normal?1:s.id); put(p,o,"seq",s.seq);
    if(!s.clock.uid.empty()){
        auto& c=s.clock;
        auto clock=obj();
        put(p,clock,"uid",c.uid); put(p,clock,"serial",c.serial); put(p,clock,"fixture",c.fixture);
        put(p,clock,"phase",c.home?"home":c.pending?"before":c.closed?"between":s.status==Status::Running?"battle":"terminal");
        put(p,clock,"forward",c.steps); put(p,clock,"back",c.back); put(p,clock,"door",c.doors);
        put(p,clock,"room",c.rooms);put(p,clock,"week",c.weeks);put(p,clock,"ends",c.ends);put(p,clock,"rounds",c.rounds);
        put(p,o,"clock",std::move(clock));put(p,o,"clock_text",c.label);
    }
    put(p,o,"battle",s.battle); put(p,o,"round",s.round); put(p,o,"actor",s.actor);
    put(p,o,"status",outcomes[int(s.status)]); put(p,o,"reason",reasons[int(s.reason)]); put(p,o,"scenario",book().scenes[s.scene].key);
    const auto& spec=book().scenes[s.scene];
    if(spec.region>=0) {
        const auto& district=book().expedition.stall.pools[spec.region];
        auto info=obj();
        put(p,info,"district",district.region); put(p,info,"difficulty",district.difficulty);
        put(p,info,"basis",spec.sensitivity?"sensitivity":"source_group");
        if(!spec.sensitivity) put(p,info,"encounter",spec.encounter);
        if(!spec.groupName.empty()) put(p,info,"group",spec.groupName);
        if(!spec.questId.empty()) put(p,info,"quest_id",spec.questId);
        if(spec.requiresEntry || s.surprise!=Surprise::None) {
            put(p,info,"surprise",surprises[int(s.surprise)]);
            put(p,info,"stall_enabled",spec.stallEnabled);
        }
        if(s.offer) {
            put(p,info,"offer_ref",s.offer->key); put(p,info,"region_level",s.offer->regionLevel);
            put(p,info,"quest",s.offer->type); put(p,info,"length",s.offer->length);
        } else if(spec.length) {
            put(p,info,"quest",spec.quest); put(p,info,"length",spec.length);
        }
        put(p,o,"mission",std::move(info));
    }
    if(s.lightBP>=0) {
        auto light=obj();
        put(p,light,"value_bp",s.lightBP); put(p,light,"band",s.lightBand); put(p,light,"mode",s.localLighting?"custom":"base");
        if(s.localLighting){
            auto& v=s.localLighting->bands[s.lightBand];
            put(p,light,"hero_dodge",v.heroDodge);put(p,light,"hero_crit",v.heroCrit);
        }
        put(p,o,"light",std::move(light));
    }
    for(auto& u:s.units) if(u.id) {
        auto unit=obj(), tags=array();
        if(!u.mode.empty())put(p,unit,"mode",u.mode);
        if(!u.def().locks.empty()||!u.layers.empty()||u.blocks||!u.rewards.empty()||u.scatter){
            V layers(j::kArrayType),pending(j::kArrayType);
            for(auto& x:u.layers){V el(j::kObjectType);put(p,el,"key",x.def->key);put(p,el,"iid",x.iid);put(p,el,"remaining",x.quest?-1:x.turns);layers.PushBack(el,p);}
            for(auto& reward:u.rewards){auto el=obj();put(p,el,"table",reward.table);put(p,el,"index",reward.index);put(p,el,"roll",reward.roll);pending.PushBack(el,p);}
            put(p,unit,"ability_layers",std::move(layers));put(p,unit,"pending_rewards",std::move(pending));put(p,unit,"blocks",u.blocks);put(p,unit,"shuffle_turns",u.scatter);
        }
        if(u.def().counter>=0)put(p,unit,"counter_turns",u.counterTurns);
        put(p,unit,"id",u.id); put(p,unit,"def",u.def().key); put(p,unit,"name",display::caption(u));
        if(u.controlled){put(p,unit,"controller",u.master);put(p,unit,"control_turns",u.controlled);}
        if(u.prisoner)put(p,unit,"prisoner",u.prisoner);
        if(u.marks)put(p,unit,"target_rank_bits",u.marks);
        put(p,unit,"side",u.hero()?"hero":"enemy"); put(p,unit,"rank",u.rank); health(p,unit,u.hp,u.maxHp()); put(p,unit,"stress",u.stress); put(p,unit,"alive",u.alive());
        put(p,unit,"door",u.door());
        if(book().format>=19 && u.hero()) put(p,unit,"attributes",attributes(p,u));
        if(u.width()>1) put(p,unit,"size",u.width());
        if(u.quirks) put(p,unit,"quirks",quirkList(p,u));
        if(u.townMask) put(p,unit,"town_buffs",townList(p,u));
        if(u.hero() && book().format>=10) put(p,unit,"trinkets",trinketList(p,u));
        if(!u.bag.empty()){auto spent=obj();for(auto& t:u.bag)put(p,spent,t.uid.c_str(),t.spent);put(p,unit,"bag_spent",std::move(spent));}
        if(u.resolveLevel>=0) put(p,unit,"resolve_level",u.resolveLevel);
        if(u.hero() && book().format>=9) {
            auto gear=array();
            for(int slot=0;slot<2;++slot) {
                auto item=obj();
                put(p,item,"iid",u.gear[slot]); put(p,item,"slot",slot?"armour":"weapon");
                put(p,item,"level",u.equipmentLevel(slot)); put(p,item,"ref",u.equipmentRef(slot));
                if(!u.gearUids[slot].empty())put(p,item,"uid",u.gearUids[slot]);
                put(p,item,"def",u.equipmentKey(slot));
                gear.PushBack(item,p);
            }
            put(p,unit,"equipment",std::move(gear));
        }
        if(u.trait) {
            put(p,unit,"trait",u.trait->key); put(p,unit,"virtue",u.trait->virtue);
            tags.PushBack(val(p,display::traitLabel(*u.trait)),p);
        }
        if(u.diseaseCount) {
            auto diseases=array();
            for(int i=0;i<u.diseaseCount;++i) {
                diseases.PushBack(val(p,u.disease[i]->key),p);
                tags.PushBack(val(p,"疾病 · "+u.disease[i]->label),p);
            }
            put(p,unit,"diseases",std::move(diseases));
        }
        if(u.heartRecovery) {
            put(p,unit,"heart_recovery",true);
            tags.PushBack(val(p,"心脏病后遗症"),p);
        }
        guardView(p,unit,u);
        for(int id:u.wards)tags.PushBack(val(p,"守护 #"+to_string(id)),p);
        if(u.guardedBy) tags.PushBack(val(p,"受 #"+to_string(u.guardedBy)+" 守护 ×"+to_string(u.guardTurns)),p);
        if(u.door()) tags.PushBack(val(p,"死门"),p);
        else if(u.scar && u.alive()) tags.PushBack(val(p,"死门后遗症"),p);
        if(u.def().inert && u.alive()) tags.PushBack(val(p,"残留 "+to_string(u.lifetime)+" 回合"),p);
        for(int i=0;i<u.size;++i) {
            auto& b=u.effects[i];
            auto label=display::effect(int(b.kind),b.amount,b.turns,b.rule,u.kind);
            if(b.requiresGuarded) label+=u.guardedBy?" · 生效":" · 未生效";
            tags.PushBack(val(p,label),p);
        }
        if(!s.clock.uid.empty() && u.hero()){
            const auto& l=s.clock.members[u.id-1];
            auto counts=obj(),layers=array();
            put(p,counts,"turns",l.actions); put(p,counts,"door_entries",l.door);put(p,counts,"door_leaves",l.leave);
            put(p,counts,"afflictions",l.afflicted);put(p,counts,"recoveries",l.recovered);put(p,counts,"last_event",l.last);
            put(p,unit,"occurrences",std::move(counts));
            for(int i=0;i<u.size;++i){
                auto& e=u.effects[i];auto layer=obj();
                put(p,layer,"iid",e.iid);put(p,layer,"source",e.source);
                if(!e.fieldSource.empty()){put(p,layer,"field_source",e.fieldSource);put(p,layer,"gate",e.gate);}
                if(e.origin)put(p,layer,"origin",e.origin->origin.uid);
                put(p,layer,"kind",effectCodes[int(e.kind)]); put(p,layer,"amount",e.amount);
                put(p,layer,"remaining",e.turns); put(p,layer,"battle_only",e.removeAfterBattle || e.turns<0);
                put(p,layer,"clock",e.pace!=Pace::Holder?paceName(e.pace):e.turns<0?"battle_end":
                    (e.kind==Buff::Bleed || e.kind==Buff::Blight || e.kind==Buff::Burn || e.kind==Buff::Horror)?"turn_open":"turn_end");
                layers.PushBack(layer,p);
            }
            put(p,unit,"layers",std::move(layers));
            if(s.clock.expeditionScope){
            for(auto b:{Buff::TrapResist,Buff::DiseaseResist,Buff::BleedResist,Buff::BlightResist,Buff::HealingReceived,Buff::ReliefReceived})
                put(p,unit,(string(effectCodes[int(b)])+"_field").c_str(),u.evaluate(b));
            put(p,unit,"recovering",u.scar||u.heartRecovery);
            }
            put(p,unit,"bleed_resist_delta",u.sum(Buff::BleedResist));
            put(p,unit,"blight_resist_delta",u.sum(Buff::BlightResist));
        }
        put(p,unit,"states",std::move(tags));
        units.PushBack(unit,p);
    }
    put(p,o,"units",std::move(units));
    return o;
}
inline V journal(Pool& p,const Battle& b) {
    auto list=array();
    for(auto& e:b.events()) {
        auto item=obj();
        if(e.type==Type::Conversion){put(p,item,"quirk",book().expedition.quirks[e.detail].origin.uid);put(p,item,"chance_bp",e.value);}
        if(e.type==Type::SourceMod){put(p,item,"instance",e.detail);put(p,item,"amount_bp",e.value);}
        if(e.type==Type::Form||e.type==Type::Counter||e.type==Type::Passive){
            if(e.rule)put(p,item,"effect_id",e.rule->key);
            if(e.type==Type::Form&&e.rule)put(p,item,"mode",e.rule->mode);
        }
        put(p,item,"n",e.n); put(p,item,"type",display::categories[int(e.type)]);
        put(p,item,"source",e.source); put(p,item,"target",e.target); put(p,item,"before",e.before);
        if(display::hpState(e.type)){put(p,item,"hp_scale",HP_SCALE); put(p,item,"before_display",hpPanel(e.before));put(p,item,"after_display",hpPanel(e.after));}
        put(p,item,"after",e.after); put(p,item,"text",display::describe(e,b.observe()));
        if(e.type==Type::Resolve || e.type==Type::Recover) {
            auto& t=book().expedition.resolve.traits[e.detail];
            put(p,item,"trait",t.key); put(p,item,"virtue",t.virtue); put(p,item,"hp_clamped",e.value);
        }
        if(e.type==Type::ActOut || e.type==Type::Refuse || e.type==Type::Feedback) {
            put(p,item,"trait",book().expedition.resolve.traits[e.value].key);
            put(p,item,"reaction",e.type==Type::ActOut?display::actNames[e.detail]:display::responseNames[e.detail]);
        }
        if(e.type==Type::Illness) {
            auto& all=book().expedition.illness.entries;
            put(p,item,"disease",all[e.detail].key);
            if(e.value>=0) put(p,item,"replaced",all[e.value].key);
        }
        if(e.type==Type::Reinforce || e.type==Type::Displace) put(p,item,"def",book().units[e.detail].key);
        if(e.type==Type::Reinforce && e.rule){
            put(p,item,"arrival_kind","skill"); put(p,item,"effect_uid",e.rule->origin.uid);
            put(p,item,"requested",e.rule->summonCount);
            put(p,item,"result",e.target?"joined":"no_space");
        }
        if(e.type==Type::Skip && book().conditionalSelection){
            constexpr const char* why[]={"no_target","stunned","excluded_stunned_targets","all_weights_zero","cooldown"};
            put(p,item,"skip_reason",why[e.detail]);
        }
        if(e.type==Type::ResolveSkipped) put(p,item,"reason","below_threshold");
        if(e.type==Type::Surprise) put(p,item,"side",surprises[e.after]);
        if(e.rule && e.rule->op==Op::Apply && e.rule->buff==Buff::Horror) {
            put(p,item,"kind","horror"); put(p,item,"effect_uid",e.rule->origin.uid);
            put(p,item,"base",e.rule->amount);
            if(e.iid) put(p,item,"effect_iid",e.iid);
            if(e.type==Type::Stress) put(p,item,"turns_left",e.detail);
        }
        if(e.type==Type::Guard || e.type==Type::GuardEnd || e.type==Type::Intercept) {
            put(p,item,"guard_iid",e.iid); put(p,item,"effect_uid",e.rule->origin.uid);
            if(e.type==Type::GuardEnd) put(p,item,"reason",guardReasons[e.detail]);
            else {
                put(p,item,"actor",e.value); put(p,item,"ref",abilityRef(e.ability));
                if(e.type==Type::Guard) {
                    put(p,item,"reverse",bool(e.detail)); put(p,item,"clock","protected_turn_end");
                } else {
                    put(p,item,"original_target",e.before); put(p,item,"actual_target",e.after);
                }
            }
        }
        if(book().format>=8 && e.type==Type::Use) {
            put(p,item,"ref",abilityRef(e.detail)); put(p,item,"iid",e.iid);
        }
        if(e.type==Type::HpLoss) {
            put(p,item,"origin",e.cause==Cause::Heart?"heart":"trait");
            put(p,item,"amount",e.detail);put(p,item,"amount_scale",HP_SCALE);
        }
        if(e.type==Type::Heart) put(p,item,"already_door",e.detail==1);
        if(e.type==Type::Damage && e.cause==Cause::Absorbed) put(p,item,"death_check","absorbed_inferred");
        if(e.type==Type::Door && e.cause==Cause::Leave && book().expedition.resolve.enabled)
            put(p,item,"recovery",e.detail?"heart":"mortality");
        if(e.type==Type::Stress && book().expedition.resolve.enabled) put(p,item,"cause",display::causes[int(e.cause)]);
        if(e.type==Type::Light) put(p,item,"requested_bp",e.detail);
        list.PushBack(item,p);
    }
    return list;
}
inline V legal(Pool& p,const Battle& b,bool normal=false) {
    auto list=array();
    for(auto a:b.legal()) list.PushBack(action(p,a,normal),p);
    return list;
}
inline V internal(Pool& p,const Battle& b) {
    auto& h=Auditor::data(b);
    auto o=obj(), q=array(), us=array();
    put(p,o,"rng",dice(p,h.rng)); put(p,o,"attempts",h.attempts); put(p,o,"misses",h.misses);
    put(p,o,"serial",h.serial); put(p,o,"eventCount",h.eventCount);
    put(p,o,"stall",h.stall); put(p,o,"idle",h.idle);
    put(p,o,"stall_breaks",h.stallBreaks); put(p,o,"accelerated",h.accelerated);
    if(h.doorEntries) put(p,o,"entry_mask",h.doorEntries);
    if(book().expedition.resolve.enabled) {
        put(p,o,"last_forced",h.lastForced); put(p,o,"refused",h.blocked);
        auto pending=array();
        for(int i=0;i<h.awaitingCount;++i) pending.PushBack(h.awaiting[i],p);
        put(p,o,"pending_thresholds",std::move(pending));
    }
    put(p,o,"last_instance",h.lastInstance); put(p,o,"next_enemy",h.nextEnemy);
    for(int i=h.head;i<h.tail;++i) q.PushBack(h.tickets[i].instance,p);
    put(p,o,"pending",std::move(q));
    for(auto& u:b.observe().units) if(u.id) {
        auto x=obj(), buffs=array(), equipment=array(), abilities=array();
        put(p,x,"id",u.id); put(p,x,"scar",u.scar); put(p,x,"lifetime",u.lifetime);
        if(!u.mode.empty()||u.def().counter>=0||!u.def().onAttack.empty()){
            put(p,x,"actions",u.actions);put(p,x,"holder_turns",u.holderTurns);
            if(u.counterRule)put(p,x,"counter_rule",u.counterRule->key);
            auto uses=array();for(auto n:u.turnUses)uses.PushBack(n,p);put(p,x,"turn_uses",std::move(uses));
        }
        if(u.def().trackTurns) put(p,x,"performed",u.performed);
        if(u.kit && book().format>=8 && !u.hero()) {
            auto cds=array();
            for(size_t j=0;j<u.kit->size();++j) {
                auto& a=book().skills[(*u.kit)[j]];
                if(!a.cooldown) continue;
                auto cd=obj(); put(p,cd,"ref",a.ref); put(p,cd,"iid",u.equipped[j]);
                put(p,cd,"actions_left",std::max(0,u.readyAfter[j]-u.performed)); cds.PushBack(cd,p);
            }
            if(!cds.Empty()) put(p,x,"cooldowns",std::move(cds));
        }
        if(u.hasPassives()) {
            put(p,x,"speed",u.speed());
            put(p,x,"damage_mod_bp",u.sum(Buff::Damage));
            put(p,x,"stun_resist_bp",u.def().stunResist+u.sum(Buff::StunResist)+u.sum(Buff::Recovery));
        }
        if(u.hero()) {
            if(book().format>=9) {
                auto a=obj();
                put(p,a,"low",u.baseLow()); put(p,a,"high",u.baseHigh());
                put(p,a,"speed",u.baseSpeed()); put(p,a,"crit",u.baseCrit()); put(p,a,"acc",u.baseAcc());
                put(p,a,"max_hp",hpTicks(u.baseHp())); put(p,a,"hp_version",2);put(p,a,"hp_scale",HP_SCALE); put(p,a,"dodge",u.baseDodge()); put(p,a,"protection",u.baseProt());
                put(p,x,"base_stats",std::move(a));
            }
            if(b.admission()) {
                put(p,x,"roster_uid",b.admission()->uids[u.id-1]);
                put(p,x,"death_event",b.heroDeath(u.id));
            }
            if(book().expedition.resolve.enabled) {
                put(p,x,"last_act",bool(h.lastAct[u.id-1])); put(p,x,"resolve_bonus",u.resolveBonus);
                put(p,x,"heart_injury",u.heartInjury);
                auto prior=obj();
                for(const auto& t:book().expedition.resolve.traits)
                    if(auto n=h.history[u.id-1][t.index]) put(p,prior,t.key,int(n));
                put(p,x,"trait_history",std::move(prior));
            }
            for(int slot:{1,2}) {
                auto e=obj(); put(p,e,"iid",u.gear[slot-1]); put(p,e,"def",u.equipmentKey(slot-1));
                put(p,e,"ref",u.equipmentRef(slot-1));
                if(book().format>=9) put(p,e,"level",u.equipmentLevel(slot-1));
                equipment.PushBack(e,p);
            }
        }
        auto equip=[&](int i,int used=0) {
            auto skill=obj(); put(p,skill,"iid",u.abilityId(i)); put(p,skill,"def",key(i)); put(p,skill,"ref",abilityRef(i));
            if(i>=0 && book().skills[i].limit) put(p,skill,"remaining",book().skills[i].limit-used);
            abilities.PushBack(skill,p);
        };
        if(u.kit) for(size_t i=0;i<u.kit->size();++i) equip((*u.kit)[i],u.uses[i]);
        if(u.hero()) for(auto k:{Move,Pass,Retreat}) equip(k);
        for(int i=0;i<u.size;++i) {
            auto& e=u.effects[i];
            auto item=obj(); put(p,item,"iid",e.iid); put(p,item,"source",e.source); put(p,item,"type",int(e.kind));
            put(p,item,"amount",e.amount); put(p,item,"turns",e.turns);
            if(e.removeAfterBattle) put(p,item,"remove_after_battle",true);
            if(b.admission() && e.origin) put(p,item,"origin_uid",e.origin->origin.uid);
            if(e.requiresGuarded) {
                put(p,item,"requires_guarded",true); put(p,item,"active",bool(u.guardedBy));
            }
            if(e.rule) {
                put(p,item,"effect_uid",e.rule->origin.uid);
                if(!e.rule->requiredSkill.empty()) put(p,item,"requires_skill",e.rule->requiredSkill);
                if(!e.rule->clearDebuffValid) put(p,item,"clear_debuff_valid",false);
            }
            buffs.PushBack(item,p);
        }
        put(p,x,"equipment",std::move(equipment)); put(p,x,"abilities",std::move(abilities));
        put(p,x,"effects",std::move(buffs)); us.PushBack(x,p);
    }
    put(p,o,"units",std::move(us));
    return o;
}
inline V diseasePending(Pool& p,const Unit& u){
    auto list=array();
    for(int i=0;i<u.diseaseCount;++i)for(auto& link:u.disease[i]->pending){
        auto x=obj();put(p,x,"definition",u.disease[i]->origin.uid);put(p,x,"instance",u.id);
        put(p,x,"binding",link);put(p,x,"status","external_unverified");list.PushBack(x,p);
    }
    return list;
}
inline V valueLedger(Pool& p,const Unit& u){
    auto ledger=array();
    auto trace=[&](string_view name,int result,const Unit::Ledger& t){
        auto item=obj(),steps=array();
        put(p,item,"name",name);put(p,item,"unit",t.unit);
        put(p,item,"base",t.base);put(p,item,"origin",t.origin);
        put(p,item,"instance",u.id);put(p,item,"level",u.resolveLevel);
        put(p,item,"rounding",t.rounding);
        if(t.lo!=-2147483647) put(p,item,"minimum",t.lo);
        if(t.hi!=2147483647) put(p,item,"maximum",t.hi);
        for(auto& x:t.steps){
            auto step=obj();put(p,step,"order",int(steps.Size())+1);
            if(!x.refs.empty())put(p,step,"buff_refs",x.refs);
            put(p,step,"definition",x.source);put(p,step,"instance",x.instance);
            put(p,step,"condition",x.condition);put(p,step,"active",x.active);
            put(p,step,"operation",x.operation);put(p,step,"amount",x.amount);
            put(p,step,"before",x.before);put(p,step,"after",x.after);
            steps.PushBack(step,p);
        }
        put(p,item,"steps",std::move(steps));put(p,item,"final",result);ledger.PushBack(item,p);
    };
    for(auto stat:{Buff::Speed,Buff::MaxHp,Buff::Damage,Buff::Crit,Buff::Dodge,Buff::Protection,
                   Buff::Precision,Buff::StressReceived,Buff::DeathResist,Buff::BleedResist,Buff::BlightResist,
                   Buff::DebuffResist,Buff::MoveResist,Buff::DiseaseResist,Buff::StunResist,Buff::Healing,Buff::HealingReceived,Buff::DamageReceived,
                   Buff::PoisonChance,Buff::BleedChance,Buff::StunChance,Buff::DebuffChance,Buff::MoveChance}){
        Unit::Ledger t;int actual=u.evaluate(stat,&t);
        trace(effectCodes[int(stat)],actual,t);
    }
    if(u.def().trapBase>=0){ Unit::Ledger t;int actual=u.evaluate(Buff::TrapResist,&t);trace("trap_resist",actual,t); }
    for(int i=0;i<2;++i){
        Unit::Ledger t;t.base=i?u.baseHigh():u.baseLow();t.origin=u.equipmentRef(0);
        trace(i?"damage_high":"damage_low",t.base,t);
    }
    for(auto stat:{Buff::ReliefReceived,Buff::StressHealing,Buff::ResolveBonus}){
        Unit::Ledger t;int actual=u.evaluate(stat,&t);trace(effectCodes[int(stat)],actual,t);
    }
    return ledger;
}
inline V details(Pool& p,const Battle& b) {
    auto o=obj(),units=array(),skills=array();
    const auto& entry=book().scenes[b.observe().scene].encounterOrigin;
    if(entry.line) {
        auto ref=obj();
        put(p,ref,"uid",entry.uid); put(p,ref,"source",entry.path); put(p,ref,"line",entry.line);
        put(p,o,"encounter_source",std::move(ref));
    }
    auto cite=[](const Source& s){ return s.path.substr(s.path.find_last_of('/')+1)+":"+to_string(s.line); };
    std::vector<int> used;
    for(auto& u:b.observe().units) if(u.id) {
        auto unit=obj(),tags=array();
        auto& d=u.def();
        if(!u.mode.empty())put(p,unit,"mode",u.mode);
        if(!u.def().locks.empty()||!u.layers.empty()||u.blocks||!u.rewards.empty()||u.scatter){
            V layers(j::kArrayType),pending(j::kArrayType);
            for(auto& x:u.layers){V el(j::kObjectType);put(p,el,"key",x.def->key);put(p,el,"iid",x.iid);put(p,el,"remaining",x.quest?-1:x.turns);layers.PushBack(el,p);}
            for(auto& reward:u.rewards){auto el=obj();put(p,el,"table",reward.table);put(p,el,"index",reward.index);put(p,el,"roll",reward.roll);pending.PushBack(el,p);}
            put(p,unit,"ability_layers",std::move(layers));put(p,unit,"pending_rewards",std::move(pending));put(p,unit,"blocks",u.blocks);put(p,unit,"shuffle_turns",u.scatter);
        }
        if(u.def().counter>=0)put(p,unit,"counter_turns",u.counterTurns);
        put(p,unit,"id",u.id); put(p,unit,"uid",d.origin.uid); put(p,unit,"source",cite(d.origin));
        for(auto& tag:d.tags) tags.PushBack(val(p,tag),p);
        if(d.hero && book().format>=10) {
            put(p,unit,"passive_modifiers",appliedPassives(p,u));
            put(p,unit,"total_speed",u.speed());
            if(book().format>=19) {
                std::vector<Unit::Part> parts; u.explain(parts);
                auto items=array();
                for(const auto& part:parts) {
                    auto row=obj(); put(p,row,"source",part.source);
                    put(p,row,"stat",effectCodes[int(part.stat)]);
                    put(p,row,"amount",part.value); put(p,row,"active",part.active);
                    items.PushBack(row,p);
                }
                put(p,unit,"contributions",std::move(items));
                auto ledger=valueLedger(p,u);
                put(p,unit,"valuation",std::move(ledger));
                auto rows=array();
                auto context=[&](Buff stat,const Ability* skill,const Unit* target){
                    std::vector<Unit::Ledger::Step> log;
                    int value=b.scoped(u,stat,skill,target,&log);
                    int order=0;
                    for(auto& s:log){
                        auto z=obj();
                        put(p,z,"order",++order);put(p,z,"rounding","none");
                        put(p,z,"bounds","none_at_modifier_stage");
                        put(p,z,"reason",s.active?"matched":"condition_not_met");
                        put(p,z,"operation",s.operation);put(p,z,"round",b.observe().round);
                        put(p,z,"frame",b.observe().seq);
                        if(b.admission())put(p,z,"roster_uid",b.admission()->uids[u.id-1]);
                        put(p,z,"definition",s.source); put(p,z,"instance",u.id);
                        if(!s.refs.empty()){put(p,z,"inventory_uid",s.instance);put(p,z,"buff_refs",s.refs);}
                        put(p,z,"skill",skill?skill->ref:string(""));
                        put(p,z,"type",skill?skill->rangeTag:string(""));
                        put(p,z,"level",skill?skill->level:-1);put(p,z,"target",target?target->id:0);
                        put(p,z,"stat",effectCodes[int(stat)]);put(p,z,"condition",s.condition);
                        put(p,z,"amount",s.amount);put(p,z,"active",s.active);
                        put(p,z,"before",s.before);put(p,z,"after",s.after);put(p,z,"final",value);
                        put(p,z,"unit",stat==Buff::StressReceived||stat==Buff::Damage?"relative_bp":"percentage_point_bp");
                        rows.PushBack(z,p);
                    }
                };
                if(u.hasPassives()||!book().auras.empty()){
                    context(Buff::StressReceived,nullptr,nullptr);
                    if(u.kit)for(int k:*u.kit)if(k>=0)for(auto& t:b.observe().units)
                        if(t.id&&!t.hero())for(auto stat:{Buff::Precision,Buff::Crit,Buff::Damage})
                            context(stat,&book().skills[k],&t);
                }
                put(p,unit,"tag_context",std::move(rows));put(p,unit,"external_diseases",diseasePending(p,u));
                put(p,unit,"attributes",attributes(p,u));
            }
            put(p,unit,"survival",u.survival());
            put(p,unit,"combined_max_hp",u.maxHp());put(p,unit,"hp_scale",HP_SCALE);
        }
        put(p,unit,"tags",std::move(tags)); units.PushBack(unit,p);
        if(u.kit) for(int k:*u.kit) used.push_back(k);
    }
    auto casts=array();
    for(const auto& e:b.events()) if(e.type==Type::Use) {
        auto row=obj();
        put(p,row,"n",e.n); put(p,row,"skill",key(e.detail));
        put(p,row,"iid",e.iid); put(p,row,"ref",abilityRef(e.detail));
        const bool random=e.detail>=0 && book().skills[e.detail].random;
        recipients(p,row,e.targets,random);
        if(e.extraCandidates>=0) {
            put(p,row,"extra_candidates",e.extraCandidates);
            put(p,row,"extra_roll_bp",e.extraRoll);
            put(p,row,"extra_chance_bp",book().skills[e.detail].extraChance);
            put(p,row,"extra_limit",book().skills[e.detail].extraCount);
        }
        if(random) put(p,row,"random_index",e.value);
        else if(e.targets.front() && !book().skills[e.detail].friendly) {
            put(p,row,"shared_hit_roll",true); put(p,row,"roll_bp",e.value);
        }
        casts.PushBack(row,p);
        if(e.detail>=0) used.push_back(e.detail);
    }
    put(p,o,"casts",std::move(casts));
    if(book().format>=14) {
        auto rolls=array();
        for(const auto& e:b.events()) if(e.rule && e.rule->op==Op::Apply && e.rule->buff==Buff::Horror &&
                (e.type==Type::Status || e.type==Type::Resist)) {
            auto row=obj();
            put(p,row,"n",e.n); put(p,row,"source",e.source); put(p,row,"target",e.target);
            put(p,row,"effect_uid",e.rule->origin.uid); put(p,row,"chance",e.rule->chance);
            put(p,row,"roll",e.effectRoll); put(p,row,"applied",e.type==Type::Status);
            rolls.PushBack(row,p);
        }
        if(!rolls.Empty()) put(p,o,"periodic_stress_checks",std::move(rolls));
    }
    if(!b.statusChecks().empty()) {
        auto gates=array();
        for(const auto& q:b.statusChecks()) {
            auto item=obj();
            put(p,item,"n",q.event); put(p,item,"source",q.source); put(p,item,"target",q.target);
            put(p,item,"effect_uid",q.effect->origin.uid);
            put(p,item,"stat",q.effect->resist==Resist::Bleed?"bleed":"debuff");
            put(p,item,"base_bp",q.effect->chance); put(p,item,"bonus_bp",q.bonus);
            put(p,item,"resistance_bp",q.resistance); put(p,item,"chance_bp",q.chance);
            put(p,item,"roll",q.roll); put(p,item,"applied",q.applied);
            gates.PushBack(item,p);
        }
        put(p,o,"status_checks",std::move(gates));
    }
    if(!b.illnessChecks().empty()) {
        auto checks=array();
        const auto& all=book().expedition.illness.entries;
        for(const auto& q:b.illnessChecks()) {
            auto item=obj();
            put(p,item,"n",q.event); put(p,item,"source",q.actor); put(p,item,"target",q.target);
            put(p,item,"effect_uid",book().effects[q.rule].origin.uid);
            put(p,item,"chance_bp",q.chance); put(p,item,"roll",q.roll);
            put(p,item,"resistance_bp",q.resistance); put(p,item,"test",q.test);
            put(p,item,"weight",q.weight); put(p,item,"draw",q.draw);
            if(q.selected>=0) put(p,item,"disease",all[q.selected].key);
            if(q.replaced>=0) put(p,item,"replaced",all[q.replaced].key);
            checks.PushBack(item,p);
        }
        put(p,o,"illness_checks",std::move(checks));
    }
    if(!b.stallChecks().empty()) {
        auto checks=array();
        for(auto& q:b.stallChecks()) {
            auto it=obj();
            put(p,it,"through_n",q.event); put(p,it,"battle",q.battle); put(p,it,"round",q.round);
            put(p,it,"heroes",q.heroes); put(p,it,"enemies",q.enemies); put(p,it,"actions",q.actions);
            put(p,it,"before",q.before); put(p,it,"after",q.after); put(p,it,"accelerated",q.accelerated);
            put(p,it,"warning",q.warning); put(p,it,"threshold",q.threshold);
            if(q.region>=0) {
                const auto& region=book().expedition.stall.pools[q.region];
                put(p,it,"pool",region.key);
                put(p,it,"sensitivity",book().scenes[b.observe().scene].sensitivity);
                if(q.line) for(auto& group:region.draws) if(group.origin.line==q.line) {
                    put(p,it,"uid",group.origin.uid); put(p,it,"source",group.origin.path);
                    auto missing=array();
                    for(auto& key:group.unknown) missing.PushBack(val(p,key),p);
                    put(p,it,"unsupported",std::move(missing));
                }
            }
            put(p,it,"total",q.total); put(p,it,"draw",q.draw); put(p,it,"line",q.line); put(p,it,"joined",q.joined);
            checks.PushBack(it,p);
        }
        put(p,o,"stall_checks",std::move(checks));
    }
    if(!b.traitChecks().empty()) {
        auto checks=array();
        constexpr string_view phases[]{"resolve","selection","turn","relieved","reaction"};
        for(const auto& q:b.traitChecks()) {
            auto item=obj();
            put(p,item,"n",q.event); put(p,item,"actor",q.actor);
            if(q.trait>=0) put(p,item,"trait",book().expedition.resolve.traits[q.trait].key);
            put(p,item,"phase",phases[q.step]); put(p,item,"line",q.line); put(p,item,"total",q.total);
            put(p,item,"roll",q.roll); put(p,item,"weight",q.weight); put(p,item,"modifier",q.modifier);
            checks.PushBack(item,p);
        }
        put(p,o,"trait_checks",std::move(checks));
    }
    if(!b.reliefChecks().empty()){
        auto rows=array();
        for(auto& c:b.reliefChecks()){
            auto row=obj();put(p,row,"source",c.source);put(p,row,"target",c.target);
            put(p,row,"cause",display::causes[int(c.why)]);put(p,row,"effect",c.effect);
            put(p,row,"before",c.before);put(p,row,"after",c.after);put(p,row,"base",c.base);
            put(p,row,"outgoing_bp",c.done);put(p,row,"received_bp",c.received);
            put(p,row,"result",c.result);rows.PushBack(row,p);
        }
        put(p,o,"relief_checks",std::move(rows));
    }
    if(!b.stressChecks().empty()) {
        auto checks=array();
        const auto& scenario=book().scenes[b.observe().scene];
        const auto& condition=book().expedition.exposure[scenario.exposure];
        for(const auto& c:b.stressChecks()) {
            auto row=obj();
            put(p,row,"n",c.event); put(p,row,"source",c.source); put(p,row,"target",c.target);
            put(p,row,"cause",display::causes[int(c.cause)]); put(p,row,"profile",condition.key);
            put(p,row,"evidence",condition.evidence); put(p,row,"base",c.base);
            put(p,row,"effective_gap",c.gap); put(p,row,"difficulty_bp",c.difficulty);
            put(p,row,"extra_attack_bp",c.adjustment); put(p,row,"light_bp",c.field);
            put(p,row,"incoming_bp",c.incoming); put(p,row,"personal_bp",c.individual);
            put(p,row,"condition_bp",c.condition); put(p,row,"applied_incoming_bp",c.applied);
            if(c.cause==Cause::Door && condition.observedDoor) {
                put(p,row,"entry_model","stronger_environment_or_door");
                put(p,row,"entry_reference",condition.doorEvidence);
                put(p,row,"repeat_window","round");
            }
            put(p,row,"before",c.before); put(p,row,"after",c.after);
            checks.PushBack(row,p);
        }
        put(p,o,"stress_checks",std::move(checks));
    }
    if(!b.skillChecks().empty()) {
        auto trace=array();
        for(const auto& c:b.skillChecks()) {
            auto row=obj();
            put(p,row,"n",c.event); put(p,row,"source",c.source); put(p,row,"ref",abilityRef(c.ability));
            put(p,row,"required_skill",c.rule->requiredSkill); put(p,row,"matched",c.matched);
            const bool crit=c.stat==Buff::Crit;
            auto text=display::scope(c.rule,book().skills[c.ability].owner)+(crit?"暴击+":"伤害+")+
                display::percent(c.amount)+(c.matched?" · 生效":" · 未匹配");
            put(p,row,"label",text); put(p,row,"iid",c.iid); put(p,row,"effect_uid",c.rule->origin.uid);
            put(p,row,"stat",crit?"crit":"damage"); put(p,row,"amount",c.amount);
            trace.PushBack(row,p);
        }
        put(p,o,"skill_checks",std::move(trace));
    }
    auto impacts=array();
    for(const auto& c:b.strikes()) {
        auto row=obj();
        put(p,row,"n",c.event); put(p,row,"source",c.source); put(p,row,"target",c.target);
        put(p,row,"source_rank",c.sourceRank); put(p,row,"target_rank",c.targetRank);
        put(p,row,"base",c.base); put(p,row,"scale_bp",c.scaleBP);
        put(p,row,"protection_bp",c.protectionBP); put(p,row,"critical",c.critical);
        put(p,row,"damage",c.damage);
        impacts.PushBack(row,p);
    }
    put(p,o,"strikes",std::move(impacts));
    if(b.observe().lightBP>=0) {
        auto trace=array();
        for(const auto& e:b.events()) if(e.type==Type::Light) {
            auto item=obj();
            const auto& effect=book().effects[e.value];
            put(p,item,"n",e.n); put(p,item,"ref",abilityRef(e.ability));
            put(p,item,"effect_uid",effect.origin.uid); put(p,item,"source",cite(effect.origin));
            put(p,item,"trigger",effect.when==Trigger::Hit?"hit":"attempt");
            put(p,item,"band_before",book().lighting.bandFor(e.before));
            put(p,item,"band_after",book().lighting.bandFor(e.after));
            put(p,item,"actual_bp",e.after-e.before);
            trace.PushBack(item,p);
        }
        put(p,o,"lighting",std::move(trace));
    }
    auto choices=array(),skipped=array(),blocked=array();
    for(auto& c:b.selections()) {
        auto row=obj(), options=array(),group=array();
        put(p,row,"n",c.event); put(p,row,"actor",c.actor); put(p,row,"skill_roll",c.skillRoll);
        if(c.soleLegal)put(p,row,"resolution","sole_legal_zero");
        if(c.zeroWeight) {
            put(p,row,"reason","zero_skill_weight");
            put(p,row,"resolution",book().conditionalSelection?"end_turn":"missing_rule");
        } else if(c.skipped==Invalid) put(p,row,"target_roll",c.targetRoll);
        else {
            put(p,row,"ref",abilityRef(c.skipped)); put(p,row,"iid",c.skippedInstance);
            put(p,row,"reason","excluded_stunned_targets");
            used.push_back(c.skipped);
        }
        put(p,row,"brain",cite(book().units[book().skills[c.skills[0]].owner].brain));
        if(c.turn) put(p,row,"performed",c.turn);
        if(c.virtuousCount>=0) put(p,row,"virtuous_count",c.virtuousCount);
        if(c.guardedCount>=0) {
            put(p,row,"guarded_count",c.guardedCount); put(p,row,"monster_spaces",c.monsterSpaces);
            if(book().format>=16) put(p,row,"occupied_spaces",c.occupiedSpaces);
        }
        for(int i=0;i<c.skillCount;++i) {
            auto k=obj();
            auto legal=array();
            for(int id:c.anchors[i]) if(id)legal.PushBack(id,p);
            put(p,k,"eligible",std::move(legal)); put(p,k,"iid",c.instances[i]);
            put(p,k,"ref",abilityRef(c.skills[i])); put(p,k,"weight",c.skillWeights[i]);
            options.PushBack(k,p);
        }
        for(int i=0;i<c.targetCount;++i) {
            auto t=obj();
            put(p,t,"id",c.targets[i]); put(p,t,"weight",c.targetWeights[i]);
            group.PushBack(t,p);
        }
        put(p,row,"selected_slot",c.selected); put(p,row,"recipient_slot",c.recipient);
        put(p,row,"skills",std::move(options)); put(p,row,"targets",std::move(group));
        if(c.zeroWeight) blocked.PushBack(row,p);
        else if(c.skipped==Invalid) choices.PushBack(row,p);
        else skipped.PushBack(row,p);
    }
    put(p,o,"enemy_choices",std::move(choices));
    if(!skipped.Empty()) put(p,o,"enemy_skips",std::move(skipped));
    if(!blocked.Empty()) put(p,o,"enemy_zero_weight",std::move(blocked));
    std::vector<int> seen;
    for(int k:used) if(std::find(seen.begin(),seen.end(),k)==seen.end()) {
            seen.push_back(k);
            const auto& s=book().skills[k];
            auto skill=obj(),conditions=array();
            put(p,skill,"skill",s.key); put(p,skill,"uid",s.origin.uid); put(p,skill,"source",cite(s.origin));
            put(p,skill,"ref",s.ref); put(p,skill,"owner",book().units[s.owner].key);
            put(p,skill,"owner_uid",book().units[s.owner].origin.uid);
            put(p,skill,"native_id",s.native); put(p,skill,"level",s.level); put(p,skill,"variant",s.variant);
            if(s.random) conditions.PushBack(val(p,"提交后随机选一个目标"),p);
            for(int id:s.effects) {
                auto& e=book().effects[id];
                if(e.op==Op::Modifier) {
                    string rule=e.tag.empty()?"目标状态 "+e.status:"目标含 "+e.tag;
                    string text=rule+" · 伤害 "+(e.amount>=0?"+":"")+display::percent(e.amount);
                    if(e.critBonus) text+=" · 暴击 "+string(e.critBonus>0?"+":"")+display::percent(e.critBonus);
                    conditions.PushBack(val(p,text),p);
                } else if(e.op==Op::Heal) {
                    conditions.PushBack(val(p,string(e.self?"命中 · 自疗 ":"命中 · 治疗 ")+to_string(e.amount)),p);
                } else if(e.op==Op::Cure) conditions.PushBack(val(p,e.self?"清除自身流血和中毒":"清除目标流血和中毒"),p);
                else if(e.op==Op::Reveal) conditions.PushBack(val(p,"命中时解除潜行"),p);
                else if(e.op==Op::Shuffle) conditions.PushBack(val(p,"命中后打乱目标站位，可抵抗"),p);
                else if(e.op==Op::Light) {
                    string info=e.when==Trigger::Attempt?"施放":"命中";
                    info+=" · 光照 "+string(e.amount>0?"+":"")+display::points(e.amount)+" · 每次施放至多一次";
                    conditions.PushBack(val(p,info),p);
                }
                else if(e.op==Op::ClearCorpses) conditions.PushBack(val(p,"清除敌方尸体"),p);
                else {
                    string info=e.when==Trigger::Attempt?"出手":e.when==Trigger::Miss?"未命中":s.friendly?"施放":"命中";
                    info+=e.self?" · 自身":" · 目标";
                    if(e.op==Op::Apply) {
                        if(e.cleanse) info+="清除流血和中毒、";
                        info+=display::effect(int(e.buff),e.amount,e.battleLong?-1:e.turns,&e,s.owner);
                        for(auto& part:e.secondary) info+="、"+display::effect(int(part.buff),part.amount,e.battleLong?-1:e.turns,&e,s.owner);
                    } else if(e.op==Op::Disease)
                        info+=e.disease<0?"随机疾病，另判抗病":"疾病 · "+book().expedition.illness.entries[e.disease].label;
                    else if(e.op==Op::Stress) info+="压力 "+string(e.amount>0?"+":"")+to_string(e.amount);
                    else if(e.op==Op::Shift) info+=string(e.amount>0?"击退 ":"拉近 ")+to_string(std::abs(e.amount));
                    conditions.PushBack(val(p,info+" · 基础 "+display::percent(e.chance)),p);
                }
            }
            if(s.ignoreStealth) conditions.PushBack(val(p,"可选中潜行目标"),p);
            if(s.ignoreProtection) conditions.PushBack(val(p,"无视防护"),p);
            if(s.noDirectDamage) conditions.PushBack(val(p,"判定命中，无直接伤害"),p);
            put(p,skill,"conditions",std::move(conditions)); skills.PushBack(skill,p);
    }
    auto modifiers=array();
    for(auto& check:b.modifiers()) {
        auto item=obj(); auto& e=book().effects[check.effect];
        put(p,item,"source",check.source); put(p,item,"target",check.target);
        put(p,item,"uid",e.origin.uid); put(p,item,"rule",e.key); put(p,item,"requires_tag",e.tag); put(p,item,"requires_status",e.status);
        put(p,item,"matched",check.matched); put(p,item,"base",check.base);
        put(p,item,"bonus_bp",check.bonus); put(p,item,"damage",check.damage);
        put(p,item,"event_n",check.event); put(p,item,"protection_bp",check.protection);
        put(p,item,"attacker_bp",check.attacker); put(p,item,"critical",check.critical);
        if(e.critBonus) put(p,item,"crit_bonus_bp",check.matched?e.critBonus:0);
        modifiers.PushBack(item,p);
    }
    put(p,o,"modifiers",std::move(modifiers));
    put(p,o,"units",std::move(units)); put(p,o,"skills",std::move(skills)); return o;
}
inline V frame(Pool& p,const Battle& b) {
    auto o=obj();
    put(p,o,"state",state(p,b.observe(),true));
    put(p,o,"legal",legal(p,b,true));
    put(p,o,"events",journal(p,b));
    put(p,o,"internal",internal(p,b));
    auto summary=digest(encode(o));
    put(p,o,"hash",summary);
    return o;
}
}



