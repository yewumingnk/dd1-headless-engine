// Boundary only. Parse once, validate every edge, publish a const book, then run the simulation.
#include "wire.hpp"
#include <filesystem>
#include <fstream>
#include <set>
#include <tuple>
#include <memory>
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")

namespace battle {
namespace {
using namespace wire;
namespace fs=std::filesystem;
using std::vector;
const Book* current=nullptr;
void require(bool condition,const string& message) {
    if(!condition) throw Err("invalid rules: "+message);
}
string sha(const string& bytes) {
    BCRYPT_ALG_HANDLE alg=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) throw Err("SHA-256 unavailable");
    unsigned char out[32]{};
    auto rc=BCryptHash(alg,nullptr,0,(PUCHAR)bytes.data(),ULONG(bytes.size()),out,32);
    BCryptCloseAlgorithmProvider(alg,0);
    if(rc<0) throw Err("hashing failed");
    constexpr char hexChars[]="0123456789abcdef";
    string result;
    for(auto b:out) { result+=hexChars[b>>4]; result+=hexChars[b&15]; }
    return result;
}
int within(int n,int low,int high,string_view name) {
    require(n>=low && n<=high,string(name)+" out of range"); return n;
}
int integer(const V& o,const char* k,int low,int high) { return within(number(o,k),low,high,k); }
string readText(const V& o,const char* k,bool allowEmpty=false) {
    auto text=field(o,k);
    require((allowEmpty||!text.empty()) && text.size()<=384 && text.find('\0')==string_view::npos,k);
    return string(text);
}
bool flag(const V& o,const char* k) { auto& v=get(o,k); require(v.IsBool(),k); return v.GetBool(); }
auto rows(const V& o,const char* k,size_t low=0,size_t high=8192) {
    auto& v=get(o,k);
    require(v.IsArray() && v.Size()>=low && v.Size()<=high,k); return v.GetArray();
}
template<class T> int lookup(const vector<T>& list,string_view id) {
    for(size_t i=0;i<list.size();++i) if(list[i].key==id) return int(i);
    throw Err("unresolved reference: "+string(id));
}
template<class T> void add(vector<T>& list,T item) {
    for(auto& old:list)
        require(old.key!=item.key && old.origin.uid!=item.origin.uid,"duplicate "+item.key);
    list.push_back(std::move(item));
}
Source source(const V& v,const V& sources,bool actor=false) {
    auto s=Source{readText(v,actor?"unit_uid":"uid"),readText(v,"source"),integer(v,"line",1,1000000)};
    require(readText(v,"sha256")==field(sources,s.path.c_str()),"source version "+s.path);
    return s;
}
template<class T> T known(string_view name,std::initializer_list<std::pair<string_view,T>> choices) {
    for(auto& [key,value]:choices) if(name==key) return value;
    throw Err("unsupported mechanism: "+string(name));
}
Buff status(string_view name) {
    return known<Buff>(name,{{"burn",Buff::Burn},{"death_resist",Buff::DeathResist},{"hot",Buff::Hot},{"burn_decay",Buff::Decay},{"guard_block",Buff::GuardBlock},{"launch_any",Buff::LaunchAny},{"target_any",Buff::TargetAny},{"pierce",Buff::Pierce},{"ignore_stealth",Buff::See},{"burn_power",Buff::FirePower},{"wildfire",Buff::Wildfire},{"poison_duration",Buff::PoisonDuration},{"guard_length",Buff::GuardLength},{"hot_length",Buff::HotLength},{"wild",Buff::Wild},{"reflection",Buff::Reflect},{"bleed",Buff::Bleed},{"blight",Buff::Blight},{"accuracy",Buff::Blind},
        {"protection",Buff::Protection},{"speed",Buff::Speed},{"healing",Buff::Healing},{"blight_chance",Buff::PoisonChance},{"tagged",Buff::Mark},
        {"stun",Buff::Stun},
        {"precision",Buff::Precision},
        {"dodge",Buff::Dodge},
        {"crit",Buff::Crit},
        {"crit_received",Buff::CritReceived},
        {"bleed_chance",Buff::BleedChance},
        {"bleed_resist",Buff::BleedResist},
        {"blight_resist",Buff::BlightResist},
        {"stun_resist",Buff::StunResist},
        {"debuff_resist",Buff::DebuffResist},
        {"move_resist",Buff::MoveResist},
        {"damage",Buff::Damage},
        {"damage_tagged",Buff::DamageMarked},
        {"damage_bleeding",Buff::DamageBleeding},
        {"damage_poisoned",Buff::DamageBlighted},
        {"damage_stunned",Buff::DamageStunned},
        {"stress_received",Buff::StressReceived},
        {"stress_healing",Buff::StressHealing},
        {"damage_received",Buff::DamageReceived},{"healing_received",Buff::HealingReceived},
        {"stealth",Buff::Stealth},{"crit_received_marked",Buff::CritReceivedMarked}});
}
int statusPower(Buff b,int n,string_view name) {
    // Same signed units for scene fixtures and effects applied by skills.
    require(n!=0,"zero status magnitude");
    switch(b) {
    case Buff::Blind: return within(n,-10000,-1,name);
    case Buff::Bleed: case Buff::Blight: return within(n,1,1000,name);
    case Buff::Horror: return within(n,1,200,name);
    case Buff::Stun: case Buff::Mark: case Buff::Stealth: return within(n,1,1,name);
    case Buff::Recovery: return within(n,1,10000,name);
    case Buff::Speed: return within(n,-100,100,name);
    case Buff::Precision: return within(n,-10000,10000,name);
    case Buff::Count: break;
    default: return within(n,-10000,20000,name);
    }
    throw Err("unknown status");
}
#include "route_load.inc"
void loadGlobals(Book& b,const V& constants) {
#define PARAMETER(name) b.p.name=integer(constants,#name,-10000,40000);
#include "parameters.inc"
#undef PARAMETER
    auto& c=b.p;
    require(c.die>0 && c.die<=100 && c.cutoff>0 && c.cutoff<=10000 && c.hit_floor_bp+c.cutoff==10000,"initiative or cutoff");
    require(c.max_rounds>0 && c.max_rounds<=256 && c.stress_stop>0 && c.stress_stop<=200,"terminal thresholds");
    require(c.crit_scale>=10000 && c.crit_scale<=20000 && c.crit_dot_duration_bp>=10000 && c.crit_dot_duration_bp<=20000,"critical scale");
    require(c.heal_min_bp>=0 && c.heal_min_bp<=10000 && c.heal_max_bp>=10000,"heal multiplier interval");
    within(c.tick_self_on_cast,0,1,"holder turn buff timing");
    for(int p:{c.single_heal_crit_bp,c.group_heal_crit_bp,c.flee,c.kill_odds,c.casualty_odds,c.relief_odds,c.stress_odds,
               c.door_self_odds,c.door_companion_odds,c.door_self_odds_repeat,c.door_companion_odds_repeat})
        within(p,0,10000,"probability");
    for(int n:{c.door_spd,c.scar_spd}) within(n,-100,100,"speed adjustment");
    for(int n:{c.flee_stress,c.pass_stress,c.kill_relief,c.casualty_stress,c.crit_relief,c.friend_relief,
               c.crit_stress,c.friend_stress,c.crit_heal_relief,c.door_self,c.door_companion,c.door_self_repeat,c.door_companion_repeat})
        within(n,0,200,"stress");
    require(c.flee_bonus>=0 && c.bonus_per_miss>=0 && c.stall_threshold>=1 && c.stall_actions>=1,"attempt rules");
    require(c.stall_summon>c.stall_threshold && c.stall_first>=1 && c.stall_repeat>=1,"stall increments");
    within(c.stall_stress,1,200,"stall stress");
    within(c.stun_recovery_bp,1,10000,"stun resistance");
    within(c.stun_recovery_turns,2,2,"stun recovery duration");
    for(auto n:{c.stall_party,c.stall_enemies,c.stall_actions}) within(n,1,4,"stall count");
}
void loadExpedition(Book& b,const V& root,const V& sources) {
    if(!b.expedition.enabled) {
        require(!root.HasMember("expedition") && !root.HasMember("basis_schema"),"expedition schema downgrade");
        return;
    }
    auto& ex=b.expedition;
    const auto& ctx=get(root,"expedition");
    require(field(ctx,"source")=="shared/rules.json" && field(ctx,"sha256")==field(sources,"shared/rules.json")
         && field(ctx,"field")=="effectiveDifficultyStressDmgModifiers","unverified stress source");
    int i=0;
    for(const auto& n:rows(ctx,"difficulty_bp",7,7)) {
        require(n.IsInt() && (!i?n.GetInt()==0:n.GetInt()>=ex.stressByGap[i-1]),"invalid difficulty series");
        ex.stressByGap[i++]=within(n.GetInt(),0,30000,"difficulty");
    }
    ex.stressFloor=integer(ctx,"min_received_bp",0,10000);
    for(auto& row:rows(ctx,"exposures",1,512)) {
        Exposure e;
        e.key=readText(row,"id");
        for(const auto& prior:ex.exposure) require(e.key!=prior.key,"duplicate exposure");
        e.incoming=integer(row,"incoming_bp",-10000,30000);
        e.residual=integer(row,"extra_attack_bp",-10000,30000);
        e.fieldIndependent=flag(row,"replace_light_stress");
        e.evidence=readText(row,"evidence");
        auto pin=readText(row,"evidence_sha256");
        require(pin.size()==64 && pin.find_first_not_of("0123456789abcdef")==string::npos &&
            pin==field(sources,e.evidence.c_str()),"exposure evidence mismatch");
        require(!(e.incoming||e.residual||e.fieldIndependent) || field(row,"scope")=="conditional_observation",
                "unscoped stress adjustment");
        if(ex.exposure.empty())require(e.key=="neutral" && !e.incoming && !e.residual && !e.fieldIndependent
             && field(row,"scope")=="neutral","default exposure must be neutral");
        if(row.HasMember("entry_model")) {
            require(!ex.exposure.empty() && field(row,"entry_model")=="stronger_environment_or_door" &&
                    field(row,"repeat_window")=="round" && e.fieldIndependent && e.incoming>0 &&
                    b.p.door_stress>=0,"invalid conditional door exposure");
            e.doorEvidence=readText(row,"entry_reference");
            auto bound=readText(row,"entry_sha256");
            require(bound.size()==64 && bound.find_first_not_of("0123456789abcdef")==string::npos &&
                    bound==field(sources,e.doorEvidence.c_str()),"missing door evidence");
            e.observedDoor=true;
        } else require(!row.HasMember("repeat_window") && !row.HasMember("entry_reference") &&
                       !row.HasMember("entry_sha256"),"incomplete door model");
        if(!ex.exposure.empty()) {
            require(e.fieldIndependent && field(row,"scope")=="conditional_observation","unbound exposure");
            auto path=readText(row,"incoming_source");
            e.observedBarks=row.HasMember("observed_barks") && flag(row,"observed_barks");
            if(e.observedBarks) require(field(row,"bark_sha256")==field(sources,readText(row,"bark_source").c_str()) &&
                 field(row,"bark_sha256").size()==64,"missing conditional bark evidence");
            require(field(row,"incoming_sha256")==field(sources,path.c_str()) &&
                    field(row,"incoming_sha256").size()==64 && !readText(row,"incoming_id").empty(),"missing incoming source");
        }
        for(auto& g:rows(row,"enabled_gaps",1,7)) {
            require(g.IsInt(),"invalid supported gap");
            int bit=1<<within(g.GetInt(),0,6,"exposure level");
            require(bit>e.gapMask,"duplicate or unordered gap");
            e.gapMask|=bit;
        }
        require(!ex.exposure.empty() || e.gapMask==127,"incomplete neutral scope");
        ex.exposure.push_back(std::move(e));
    }
}
void loadLighting(Book& b,const V& root,const V& sources) {
    if(b.schema<5) {
        require(!root.HasMember("lighting") && field(root,"light")=="bright","unexpected dynamic light");
        b.lighting.bands[0].heroDodge=b.p.lit_def;
        return;
    }
    const auto& spec=get(root,"lighting");
    require(field(root,"light")=="dynamic" && field(spec,"mode")=="base" &&
            field(spec,"source")=="shared/rules.json" && field(spec,"field")=="darkness.range_table" &&
            field(spec,"sha256")==field(sources,"shared/rules.json"),"unverified lighting mode or source");
    integer(spec,"initial_bp",0,10000);
    int next=10000,i=0;
    for(const auto& v:rows(spec,"bands",5,5)) {
        auto& band=b.lighting.bands[i++];
        band.lower=integer(v,"lower_exclusive_bp",-1,9999);
        band.upper=integer(v,"upper_bp",0,10000);
        require(band.upper==next && band.lower<band.upper,"lighting band gap or overlap");
        next=band.lower;
        band.heroDodge=integer(v,"hero_dodge",0,10000);
        band.heroCrit=integer(v,"hero_crit",0,10000);
        band.monsterAccuracy=integer(v,"monster_accuracy",0,10000);
        band.monsterCrit=integer(v,"monster_crit",0,10000);
        band.monsterDamage=integer(v,"monster_damage",0,10000);
        band.stressDamage=integer(v,"stress_damage",0,10000);
        band.stressChance=integer(v,"stress_chance",0,10000);
    }
    require(next==-1 && b.lighting.bands[0].heroDodge==b.p.lit_def,"incomplete light coverage or mismatched bright value");
}
void loadEffects(Book& b,const V& root,const V& sources) {
    for(auto& v:rows(root,"effects")) {
        EffectRule e;
        e.origin=source(v,sources);
        e.key=readText(v,"id");
        e.op=known<Op>(field(v,"op"),{{"fraction",Op::Fraction},{"transfer",Op::Transfer},{"unmark",Op::Unmark},{"unguard",Op::Unguard},{"shield",Op::Shield},{"fire_lane",Op::FireLane},{"initiative",Op::Initiative},{"aim",Op::Aim},{"hurt",Op::Hurt},{"disorder",Op::Disorder},{"damage_modifier",Op::Modifier},{"heal",Op::Heal},{"cleanse_dot",Op::Cure},{"move",Op::Shift},{"shuffle",Op::Shuffle},{"status",Op::Apply},
            {"stress",Op::Stress},{"clear_corpses",Op::ClearCorpses},{"reveal",Op::Reveal},{"light",Op::Light},{"disease",Op::Disease},
            {"guard",Op::Guard},{"clear_guard",Op::ClearGuard},{"summon",Op::Summon},{"counter",Op::Counter},{"change_mode",Op::Mode},{"layers",Op::Layers},{"block",Op::Block},{"scatter",Op::Scatter},{"sacrifice",Op::Sacrifice},{"reward",Op::Reward},{"clean_mark_stun",Op::Restore}});
        e.when=known<Trigger>(field(v,"trigger"),{{"before_damage",Trigger::BeforeDamage},{"hit",Trigger::Hit},{"critical",Trigger::Critical},
            {"attempt",Trigger::Attempt},{"miss",Trigger::Miss}});
        e.resist=known<Resist>(field(v,"resist"),{{"none",Resist::None},{"move",Resist::Move},{"bleed",Resist::Bleed},{"blight",Resist::Blight},{"debuff",Resist::Debuff},{"stun",Resist::Stun}});
        e.tag=readText(v,"tag",true); e.status=readText(v,"status",true);
        if(v.HasMember("condition"))e.condition=readText(v,"condition");
        if(v.HasMember("spec")){auto& z=get(v,"spec");e.threshold=number(z,"threshold");e.subject=readText(z,"subject",true);
          if(z.HasMember("clear_at"))for(auto& a:rows(z,"clear_at",0,4))e.clearAt.push_back(a.GetInt());}
        e.inventory=v.HasMember("inventory")&&flag(v,"inventory");e.kill=v.HasMember("kill")&&flag(v,"kill");e.expend=v.HasMember("expend")&&flag(v,"expend");
        if(v.HasMember("exclude_rank"))e.excludeRank=number(v,"exclude_rank");
        if(e.op==Op::Transfer)e.buff=status(field(v,"buff"));
        if(field(v,"recipient")=="performer_group"){e.party=true;e.include=true;}
        else if(field(v,"recipient")=="target_group"&&e.op!=Op::ClearCorpses)e.opponents=true;
        else if(field(v,"recipient")=="target_enemy_random"||field(v,"recipient")=="target_enemy_rank")e.self=false;
        else if(e.op==Op::ClearCorpses) require(field(v,"recipient")=="target_group","corpse removal scope");
        else if(e.op==Op::Light) require(b.schema>=5 && field(v,"recipient")=="global","global light scope");
        else if(field(v,"recipient")=="performer_group_other")e.party=true;
        else e.self=known<bool>(field(v,"recipient"),{{"performer",true},{"target",false}});
        if(v.HasMember("party_shuffle"))e.partyShuffle=flag(v,"party_shuffle");
        e.queued=flag(v,"queued"); e.once=flag(v,"once"); e.afterDeath=flag(v,"after_death");
        if(v.HasMember("remove_after_battle")) {
            require(e.op==Op::Apply||e.op==Op::Counter,"cleanup scope");
            e.removeAfterBattle=flag(v,"remove_after_battle");
        }
        if(v.HasMember("battle_long")) {
            e.battleLong=flag(v,"battle_long");
            require(e.op==Op::Apply && e.removeAfterBattle && e.battleLong,"non-expiring buff scope");
        }
        if(v.HasMember("crit_bonus")) {
            require(e.op==Op::Modifier,"conditional critical");
            e.critBonus=integer(v,"crit_bonus",-10000,10000);
        }
        if(v.HasMember("cleanse_dot_before")) {
            require(e.op==Op::Apply && e.self,"pre-cleanse scope");
            e.cleanse=flag(v,"cleanse_dot_before");
        }
        e.amount=integer(v,"amount",-10000,20000);
        e.turns=integer(v,"turns",0,64);
        e.chance=integer(v,"chance",0,100000);
        if(e.op==Op::Summon){
            require(b.format>=19 && e.self && e.once && !e.afterDeath && !e.turns &&
                    !e.amount && e.chance==10000 && e.resist==Resist::None && (e.when==Trigger::Attempt||e.when==Trigger::Hit) &&
                    field(v,"buff").empty() && !flag(v,"can_loot") && (field(v,"placement")=="front"||field(v,"placement")=="rank") &&
                    field(v,"initiative")=="next_round" && (field(v,"space")=="whole_eligible_corpses" || field(v,"space")=="eligible_front_before_empty"),"summon policy");
            e.frontVacancy=field(v,"space")=="eligible_front_before_empty";
            e.summonCount=integer(v,"count",1,4);
            if(v.HasMember("corpse_action")){
                e.corpseAction=readText(v,"corpse_action");
                require((e.corpseAction=="convert"||e.corpseAction=="revive")&&e.summonCount==1,"corpse trigger shape");
            }
            e.summonKey=readText(v,"template");
            e.summonUid=readText(v,"template_uid");
            if(field(v,"placement")=="rank")e.spawnRank=integer(v,"rank",1,4);
            if(v.HasMember("pool"))for(auto& x:rows(v,"pool",1,1000)){
                int w=integer(x,"weight",1,1000000);e.poolWeight+=w;
                e.candidates.push_back({readText(x,"template"),readText(x,"template_uid"),w});
            }
        } else require(!v.HasMember("template_uid") && !v.HasMember("template"),"orphan summon fields");
        if(v.HasMember("multi_guard")){
            require(e.op==Op::Guard,"multi_guard requires guard");
            e.multiGuard=flag(v,"multi_guard");
        }
        const bool link=e.op==Op::Guard || e.op==Op::ClearGuard;
        if(link) {
            require(b.format>=13 && e.resist==Resist::None && !e.once && !e.queued && !e.afterDeath &&
                    e.when==Trigger::Attempt && field(v,"buff").empty() && e.chance==10000 &&
                    (field(v,"chance_source")=="explicit" || field(v,"chance_source")=="implicit_engineering"),
                    "guard action schema");
            if(e.op==Op::Guard) {
                require(!e.self && e.amount==1 && e.turns>0 && !v.HasMember("clear_guarded") &&
                        !v.HasMember("clear_guarding"),"bad guard direction");
                e.reverse=flag(v,"reverse");
            } else {
                e.clearGuarding=flag(v,"clear_guarding"); e.clearGuarded=flag(v,"clear_guarded");
                require(!e.amount && (e.clearGuarded || e.clearGuarding) && !v.HasMember("reverse"),"bad guard clear");
            }
        } else require(!v.HasMember("reverse") && !v.HasMember("clear_guarding") && !v.HasMember("clear_guarded"),
                       "unbound guard action");
        if(v.HasMember("precision"))e.precision=integer(v,"precision",-10000,10000);
        if(v.HasMember("cross"))e.cross=flag(v,"cross");
        if(v.HasMember("width"))e.width=integer(v,"width",1,4);
        if(v.HasMember("burn_only"))e.burnOnly=flag(v,"burn_only");
        if(e.op==Op::Reward){
            e.reward=readText(v,"reward");
            for(const auto& w:rows(v,"weights",1,65536)){
                require(w.IsInt() && w.GetInt()>=0 && w.GetInt()<=2147483647-e.totalWeight,"invalid reward weight");
                e.totalWeight+=w.GetInt(); e.weights.push_back(e.totalWeight);
            }
            require(e.totalWeight>0,"empty reward table");
        }
        if(e.op==Op::Layers){
            e.quest=flag(v,"journey");
            for(auto& l:rows(v,"layers",1,65536)){
                LayerDef x{readText(l,"key"),readText(l,"gate",true),integer(l,"weight",-1000000,1000000),integer(l,"mitigation",-10000,10000),integer(l,"below",-1,10000)};
                for(auto& k:rows(l,"clear",0,65536))x.clear.emplace_back(str(k));
                e.layers.push_back(std::move(x));
            }
        }
        if(e.op==Op::Counter){e.bonus=integer(v,"bonus",-10000,10000);require(e.self&&e.turns>0,"counter policy");}
        if(e.op==Op::Mode){e.mode=readText(v,"mode");require(e.self,"mode recipient");}
        if(v.HasMember("skill_scope")){
            require(e.op==Op::Apply && e.self && e.once && field(v,"buff")=="damage","skill scope");
            e.requiredSkill=readText(v,"skill_scope");
        }
        if(v.HasMember("condition"))e.condition=readText(v,"condition");
        if(v.HasMember("spec")){auto& z=get(v,"spec");e.threshold=number(z,"threshold");e.subject=readText(z,"subject",true);
          if(z.HasMember("clear_at"))for(auto& a:rows(z,"clear_at",0,4))e.clearAt.push_back(a.GetInt());}
        e.inventory=v.HasMember("inventory")&&flag(v,"inventory");e.kill=v.HasMember("kill")&&flag(v,"kill");e.expend=v.HasMember("expend")&&flag(v,"expend");
        if(v.HasMember("exclude_rank"))e.excludeRank=number(v,"exclude_rank");
        if(e.op==Op::Transfer)e.buff=status(field(v,"buff"));
        if(field(v,"recipient")=="performer_group"){e.party=true;e.include=true;}
        else if(field(v,"recipient")=="target_group"&&e.op!=Op::ClearCorpses)e.opponents=true;
        else if(field(v,"recipient")=="target_enemy_random"||field(v,"recipient")=="target_enemy_rank")e.self=false;
        else if(e.op==Op::ClearCorpses) require(e.afterDeath && e.resist==Resist::None && e.chance==10000,"corpse clear policy");
        if(e.op==Op::Light) require(e.chance==10000 && e.once && e.queued && !e.afterDeath && e.amount && e.amount<=10000 &&
                !e.turns && e.resist==Resist::None && field(v,"buff").empty() &&
                (e.when==Trigger::Attempt || e.when==Trigger::Hit),"invalid light change");
        if(e.op==Op::Stress) require(e.amount!=0 && e.amount>=-200 && e.amount<=200 && e.resist==Resist::None,"stress amount");
        if(e.op==Op::Apply) {
            // Do not accept this periodic state as a permanent stat, a secondary
            // modifier or an arbitrary injected spawn effect.
            if(field(v,"buff")=="horror") {
                require(b.format>=14 && !e.self && e.when==Trigger::Hit && !e.once && !e.afterDeath &&
                    !e.battleLong && !e.removeAfterBattle && !e.cleanse && e.resist==Resist::None &&
                    e.chance>0 && e.tag.empty() && e.status.empty() &&
                    !v.HasMember("secondary") && !v.HasMember("unresisted"),"unsupported periodic stress");
                e.buff=Buff::Horror;
            } else if(field(v,"buff")=="disease_resist") {
                // This alters resistance on later disease checks. The incoming
                // effect itself is resisted as a debuff, once for the whole group.
                require(b.format>=15 && b.expedition.illness.capacity && e.resist==Resist::Debuff &&
                        e.when==Trigger::Hit && !e.self && !e.once && !e.afterDeath && !e.battleLong &&
                        !e.removeAfterBattle && !e.cleanse && e.amount<0 && !v.HasMember("unresisted"),
                        "invalid timed resistance penalty");
                e.buff=Buff::DiseaseResist;
            } else e.buff=status(field(v,"buff"));
            require(e.turns>0,e.key+" missing duration");
            statusPower(e.buff,e.amount,e.key);
            if(e.battleLong) require(e.buff!=Buff::Stun && e.buff!=Buff::Stealth && e.buff!=Buff::Bleed &&
                    e.buff!=Buff::Blight && e.turns==1,"invalid battle duration");
            if(e.buff==Buff::Stun) require(e.turns==1 && e.resist==Resist::Stun && !e.self,"stun rule");
        }
        if(v.HasMember("unresisted")) {
            require(b.schema>=4 && e.op==Op::Apply && e.when==Trigger::Hit && !e.self && !e.battleLong &&
                    e.buff==Buff::Dodge && e.amount<0 && e.resist==Resist::Debuff && e.chance>=10000 &&
                    !v.HasMember("secondary"),"unverified status combination");
            for(auto& part:rows(v,"unresisted",1,1)) {
                auto kind=status(field(part,"buff"));
                require(kind==Buff::Mark && part.MemberCount()==2,"unverified guaranteed status");
                e.unresisted.push_back({kind,statusPower(kind,number(part,"amount"),e.key)});
            }
        }
        if(v.HasMember("secondary")) {
            auto stat=[](Buff k){return k!=Buff::Bleed && k!=Buff::Blight && k!=Buff::Stun && k!=Buff::Mark && k!=Buff::Stealth;};
            require(e.op==Op::Apply && stat(e.buff),"secondary non-stat effects");
            std::set<Buff> seen={e.buff};
            for(auto& part:rows(v,"secondary",1,7)) {
                auto k=status(field(part,"buff"));
                const bool gated=part.HasMember("requires_guarded");
                require(stat(k) && part.MemberCount()==(gated?3u:2u) && seen.insert(k).second,"invalid secondary buff");
                if(gated) {
                    require(b.format>=13 && flag(part,"requires_guarded") && k==Buff::Damage && !e.self &&
                            e.when==Trigger::Attempt && e.queued && !e.once && !e.afterDeath && e.chance==10000 &&
                            e.resist==Resist::None && !e.battleLong,"unsupported guard condition");
                    e.guardedEffect=true;
                }
                e.secondary.push_back({k,statusPower(k,number(part,"amount"),e.key),gated});
            }
        }
        if(e.op==Op::Apply && e.buff==Buff::DiseaseResist) {
            std::set<string> members;
            const size_t count=1+e.secondary.size();
            for(auto& name:rows(v,"buff_ids",count,count))
                require(members.emplace(str(name)).second,"repeated resistance member");
            for(const auto& part:e.secondary)
                require(!part.guarded && part.amount<0 && (part.buff==Buff::BleedResist ||
                        part.buff==Buff::BlightResist || part.buff==Buff::StunResist ||
                        part.buff==Buff::MoveResist || part.buff==Buff::DebuffResist),"invalid resistance group");
        }
        if(e.guardedEffect) {
            require(!v.HasMember("requires_skill") && !v.HasMember("clear_debuff_valid") &&
                    e.secondary.size()==2 && !v.HasMember("chance_source"),"invalid conditional stat group");
            auto ids=rows(v,"buff_ids",4,4);
            std::set<string> uids,names;
            size_t i=0;
            for(const auto& part:rows(v,"buff_sources",4,4)) {
                auto origin=source(part,sources);
                auto key=readText(part,"id");
                require(key==str(ids[static_cast<j::SizeType>(i++)]) && names.insert(key).second &&
                        uids.insert(origin.uid).second && origin.path=="shared/buffs/base.buffs.json","bad guarded stat source");
            }
        } else if(v.HasMember("requires_skill") || v.HasMember("clear_debuff_valid") ||
           (!link && v.HasMember("chance_source")) || v.HasMember("buff_sources")) {
            const bool scoped=v.HasMember("requires_skill");
            require(b.schema>=6 && e.op==Op::Apply && e.self && e.queued && !e.afterDeath &&
                    !e.cleanse && e.removeAfterBattle && e.chance==10000 && e.resist==Resist::None &&
                    e.unresisted.empty() && scoped!=v.HasMember("clear_debuff_valid"),"cast modifier policy");
            vector<string> members;
            if(scoped) {
                e.requiredSkill=readText(v,"requires_skill");
                require(e.when==Trigger::Hit && e.once && !e.battleLong && e.buff==Buff::Damage && e.amount>0 &&
                        e.secondary.size()<=1 && !v.HasMember("buff_id") && !v.HasMember("chance_source") &&
                        (e.secondary.empty() || (e.secondary[0].buff==Buff::Crit && e.secondary[0].amount>0)),
                        "unsupported skill condition");
                const auto count=e.secondary.size()+2;
                for(const auto& name:rows(v,"buff_ids",count,count)) members.emplace_back(str(name));
            } else {
                e.clearDebuffValid=flag(v,"clear_debuff_valid");
                require(!e.clearDebuffValid && !e.once && e.battleLong && e.when==Trigger::Attempt &&
                        !v.HasMember("buff_ids"),"invalid self cost");
                auto cost=[](Buff k,int power) {
                    return ((k==Buff::Dodge || k==Buff::Speed) && power<0) || (k==Buff::StressReceived && power>0);
                };
                require(cost(e.buff,e.amount),"invalid cost stat");
                for(auto part:e.secondary) require(cost(part.buff,part.amount),"invalid secondary cost");
                if(v.HasMember("buff_id")) {
                    require(!v.HasMember("chance_source") && e.secondary.empty(),"cost member");
                    members.push_back(readText(v,"buff_id"));
                } else if(v.HasMember("chance_source"))
                    require(field(v,"chance_source")=="inferred_attempt_cost","unknown probability basis");
            }
            if(members.empty()) require(!v.HasMember("buff_sources"),"unexpected member sources");
            else {
                std::set<string> ids,uids;
                size_t i=0;
                for(const auto& part:rows(v,"buff_sources",members.size(),members.size())) {
                    const auto record=source(part,sources);
                    const auto id=readText(part,"id");
                    require(record.path=="shared/buffs/base.buffs.json" && part.MemberCount()==5 &&
                            id==members[i++] && ids.insert(id).second && uids.insert(record.uid).second,
                            "invalid buff member provenance");
                }
            }
        }
        if(e.op==Op::Heal) within(e.amount,1,1000,e.key);
        if(e.op==Op::Disease) {
            require(b.expedition.illness.capacity && !e.self && !e.afterDeath && !e.once && !e.queued &&
                e.when==Trigger::Hit && !e.amount && !e.turns && e.resist==Resist::None && e.chance<=10000 &&
                flag(v,"crit_doesnt_apply_to_roll") && field(v,"buff").empty(),"invalid disease effect");
            auto id=readText(v,"disease");
            if(id!="any") e.disease=lookup(b.expedition.illness.entries,id);
        } else require(!v.HasMember("disease"),"ambiguous disease effect");
        if(e.op==Op::Shuffle) require(!e.self && (e.once || b.expedition.enabled) && e.when==Trigger::Hit && !e.amount && !e.turns &&
                e.resist==Resist::Move && field(v,"buff").empty(),"invalid single-target shuffle");
        if(e.op==Op::Shift) require(e.amount && e.amount>=-3 && e.amount<=3 && e.resist==Resist::Move,e.key+" movement");
        require(e.status.empty() || e.status=="tagged" || e.status=="stunned" || e.status=="burning" || e.status=="poisoned" || e.status=="bleeding",e.key+" status condition");
        require((e.op==Op::Modifier)==(e.when==Trigger::BeforeDamage),e.key+" trigger");
        if(e.op==Op::Modifier) require(e.chance==10000 && e.self && e.resist==Resist::None,e.key+" damage modifier");
        else require(e.tag.empty() && e.status.empty(),e.key+" unsupported condition");
        add(b.effects,std::move(e));
    }
}
void loadUnits(Book& b,const V& root,const V& sources) {
    if(root.HasMember("reaction_audit"))b.reactionAudit=flag(root,"reaction_audit");
    for(auto& v:rows(root,"units",2,2048)) {
        Definition d;
        d.origin=source(v,sources,true);
        if(v.HasMember("trap_base_bp")) d.trapBase=integer(v,"trap_base_bp",0,30000);
        if(v.HasMember("growth")) {
            const auto& g=get(v,"growth");
            d.weapons=integer(g,"weapons",1,20480); d.armours=integer(g,"armours",1,20480);
            d.maxResolve=integer(g,"count",1,65536)-1;
            auto& curves=get(g,"curves");
            require(curves.IsObject(),"expected growth curves");
            for(auto it=curves.MemberBegin();it!=curves.MemberEnd();++it){
                string key(it->name.GetString());
                auto found=std::find(std::begin(effectCodes),std::end(effectCodes),key);
                require(found!=std::end(effectCodes),"unknown growth stat");
                Buff stat=Buff(found-effectCodes);
                constexpr Buff allowed[]={Buff::Speed,Buff::Protection,Buff::Dodge,Buff::Crit,Buff::Precision,Buff::Damage,
                   Buff::StressReceived,Buff::DeathResist,Buff::BlightResist,Buff::BleedResist,Buff::DebuffResist,
                   Buff::MoveResist,Buff::StunResist,Buff::DiseaseResist,Buff::TrapResist};
                require(std::find(std::begin(allowed),std::end(allowed),stat)!=std::end(allowed),"unsupported growth");
                require(stat!=Buff::TrapResist || d.trapBase>=0,"missing trap origin");
                Definition::Growth c{stat,d.origin.uid+"/growth/"+key,{}};
                int limit=stat==Buff::Speed?100:10000;
                for(auto& n:rows(curves,key.c_str(),d.maxResolve+1,d.maxResolve+1)){
                    require(n.IsInt() && n.GetInt()>=-limit && n.GetInt()<=limit,"invalid growth offset");
                    c.values.push_back(n.GetInt());
                }
                d.growth.push_back(std::move(c));
            }
        }
        d.key=readText(v,"id"); d.label=readText(v,"label");
        d.hero=flag(v,"hero");
        if(v.HasMember("fixed_kit")) d.fixedKit=flag(v,"fixed_kit");
        if(v.HasMember("skill_slots")) d.skillSlots=integer(v,"skill_slots",0,2147483647); d.inert=flag(v,"inert");
        if(v.HasMember("stationary"))d.stationary=flag(v,"stationary");
        if(v.HasMember("base_actions")){
            require(!d.hero && !d.inert && !d.stationary,"invalid action owner");
            d.baseActions=integer(v,"base_actions",0,3);
        }
        if(v.HasMember("field_auras"))for(auto& mod:rows(v,"field_auras",1,v["field_auras"].Size())){
            auto stat=field(mod,"stat_type"), sub=field(mod,"stat_sub_type");
            if(stat=="combat_stat_multiply" && field(mod,"scope")=="living_other_enemy_buffs"){
                int value=int(get(mod,"amount").GetDouble()*10000);
                require((sub=="damage_low"||sub=="damage_high")&&(!d.peerDamage||d.peerDamage==value),"unpaired damage aura");
                d.peerDamage=value;
            }else{
                require(stat=="disable_combat_skill_attribute" && sub=="heal" && field(mod,"scope")=="living_hero_buff_instance_ids","aura scope");
                d.lockHealing=true;
            }
        }
        loadOriginClass(b,v,sources,d);
        if(v.HasMember("modes")){
            for(auto& m:rows(v,"modes",1,65536)){
                auto key=readText(m,"key");
                require(d.modes.emplace(key,Definition::Form{integer(m,"stress",0,200),readText(m,"end",true),readText(m,"afflict",true)}).second,"duplicate mode");
                if(flag(m,"default")){require(d.initial.empty(),"duplicate default");d.initial=key;}
            }
            require(!d.initial.empty(),"no default");
        }
        if(v.HasMember("aux"))for(auto& key:rows(v,"aux",0,65536))d.aux.emplace_back(str(key));
        if(v.HasMember("entry_fx"))for(auto& key:rows(v,"entry_fx",0,65536)){
            int id=lookup(b.effects,str(key));require(b.effects[id].self,"entry recipient"); d.entryFx.push_back(id);
        }
        if(v.HasMember("fallen_allies")){
          for(auto& k:rows(v,"fallen_allies",0,b.effects.size()))d.fallenAllies.push_back(lookup(b.effects,str(k)));
          for(auto& k:rows(v,"fallen_enemies",0,b.effects.size()))d.fallenEnemies.push_back(lookup(b.effects,str(k)));
          if(v.HasMember("alternate_door"))for(auto& z:rows(v,"alternate_door"))d.altDoor.emplace_back(persistentStat(field(z,"stat")),number(z,"amount"));
        }
        if(v.HasMember("living_aura")){
            Trinket t; t.origin=d.origin;t.effects=readModifiers(b,get(v,"living_aura"),sources);
            d.auraIndex=int(b.auras.size());b.auras.push_back(std::move(t));
        }
        if(v.HasMember("aura"))d.aura=integer(v,"aura",-10000,10000);
        if(v.HasMember("forced_trait")){
            d.forcedTrait=readText(v,"forced_trait",true);
            d.moveKey=readText(v,"movement_key");
            for(auto& k:rows(v,"exclude_tags",0,65536))d.exclude.emplace_back(str(k));
            for(auto& k:rows(v,"innate",0,65536))d.innate.emplace_back(str(k));
            for(auto& k:rows(v,"movement_fx",0,b.effects.size()))d.moveFx.push_back(lookup(b.effects,str(k)));
            for(auto& k:rows(v,"door_fx",0,b.effects.size()))d.doorFx.push_back(lookup(b.effects,str(k)));
            for(auto& k:rows(v,"injured",0,b.effects.size()))d.injured.emplace_back(integer(k,"chance",0,10000),lookup(b.effects,field(k,"effect")));
            if(v.HasMember("locks"))for(auto it=get(v,"locks").MemberBegin();it!=get(v,"locks").MemberEnd();++it)d.locks.emplace(it->name.GetString(),integer(get(v,"locks"),it->name.GetString(),-1000000,1000000));
            if(v.HasMember("stress_limit")){d.stressLimit=integer(v,"stress_limit",0,400);d.capChange=integer(v,"cap_change",-9000,10000);}
        }
        if(v.HasMember("on_attack"))for(auto& k:rows(v,"on_attack",0,65536)){
            int i=lookup(b.effects,str(k));auto& e=b.effects[i];
            require(e.self&&e.once&&e.op==Op::Apply&&e.removeAfterBattle,"passive must be scoped");
            require(std::find(d.onAttack.begin(),d.onAttack.end(),i)==d.onAttack.end(),"duplicate passive");
            d.onAttack.push_back(i);
        }
        d.randomEligible=v.HasMember("can_be_random_target")?flag(v,"can_be_random_target"):!d.inert;
        d.stallCounts=flag(v,"stall_counts"); d.stallAccelerates=flag(v,"stall_accelerates"); d.stallDisabled=flag(v,"stall_disabled");
        if(!d.hero) {
            const auto& modifier=get(v,"battle_modifier");
            require(source(modifier,sources).path==d.origin.path,"enemy battle modifier");
            constexpr auto countKey="does_count_as_monster_size_for_monster_brain";
            if(modifier.HasMember(countKey)) {
                require(b.format>=16,"unversioned monster width");
                d.countsForBrain=flag(modifier,countKey);
            } else require(!d.inert || b.format<16,"missing corpse brain flag");
            require(!d.inert || !d.stallCounts,"corpse counted toward stall");
        }
        for(auto& t:rows(v,"tags",0,32)) {
            require(!str(t).empty() && std::find(d.tags.begin(),d.tags.end(),str(t))==d.tags.end(),"missing/duplicate tag");
            d.tags.emplace_back(str(t));
        }
        auto& a=get(v,"attributes");
        d.maxHp=integer(a,"max_hp",1,10000); d.dodge=integer(a,"dodge",-10000,30000);
        d.prot=integer(a,"protection",0,8000); d.speed=integer(a,"speed",-100,100);
        d.low=integer(a,"low",0,1000); d.high=integer(a,"high",d.low,1000); d.crit=integer(a,"crit",0,10000);
        d.deathResist=integer(a,"death_resist",0,10000); d.blightResist=integer(a,"blight_resist",0,50000);
        d.bleedResist=integer(a,"bleed_resist",0,50000); d.debuffResist=integer(a,"debuff_resist",0,30000);
        d.moveResist=integer(a,"move_resist",0,50000);
        d.stunResist=integer(a,"stun_resist",0,50000);
        d.back=integer(a,"back",0,4); d.forward=integer(a,"forward",0,4);
        d.lifetime=integer(v,"lifetime",0,32);
        if(!d.hero && !d.inert && !d.stationary) {
            d.brain=source(get(v,"brain_ref"),sources);
            require((d.brain.path=="raid/ai/base.monster_brains.json"||d.brain.path.ends_with(".monster_brains.json")) && !readText(v,"brain").empty(),"monster policy source");
        }
        require(!d.inert || (d.lifetime>0 && !d.hero),d.key+" inert role");
        if(d.hero) {
            auto gear=rows(v,"equipment",2,2);
            d.weapon=readText(gear[0],"id"); d.armour=readText(gear[1],"id");
            d.weaponRef=source(gear[0],sources).uid; d.armourRef=source(gear[1],sources).uid;
            require(d.weaponRef!=d.armourRef,d.key+" repeated equipment reference");
            require(d.low>0,d.key+" weapon");
        }
        for(auto& t:rows(v,"crit_effects",0,8)) {
            int id=lookup(b.effects,str(t));
            require(b.effects[id].when==Trigger::Critical,d.key+" critical trigger");
            d.critical.push_back(id);
        }
        if(v.HasMember("spawn_effects") || v.HasMember("spawn_sources")) {
            require(!d.inert,"inert spawn effects");
            for(auto& src:rows(v,"spawn_sources",1,8))
                require(source(src,sources).path==d.origin.path,"entry source");
            for(auto& name:rows(v,"spawn_effects",1,8)) {
                int id=lookup(b.effects,str(name));
                const auto& e=b.effects[id];
                require(e.op==Op::Apply && e.buff==Buff::Stealth && e.chance==10000 && !e.self && !e.queued &&
                        e.resist==Resist::None && e.when==Trigger::Hit && e.secondary.empty(),"entry effect policy");
                d.spawn.push_back(id);
            }
        }
        add(b.units,std::move(d));
    }
    int i=0;
    for(auto& v:rows(root,"units")) {
        auto& d=b.units[i++];
        auto replacement=field(v,"replacement");
        if(!replacement.empty()) {
            d.replacement=lookup(b.units,replacement);
            require(!d.hero && !d.inert && b.units[d.replacement].inert &&
                    b.units[d.replacement].width==d.width,d.key+" replacement");
        }
    }
}
void loadSkills(Book& b,const V& root,const V& sources) {
    std::set<string> used={"move","pass","retreat"};
    std::unordered_map<string,string> originIdentities;
    std::set<string> local;
    for(auto& v:rows(root,"skills",1,65536)) {
        Ability a;
        a.origin=source(v,sources);
        if(v.HasMember("health_window")){auto& w=get(v,"health_window");a.minHp=w[0].GetInt();a.maxHp=w[1].GetInt();}
        if(v.HasMember("burn_bonus")){a.burnBonus=number(v,"burn_bonus");a.copyBurn=flag(v,"copy_burn");}
        a.key=readText(v,"id"); a.label=readText(v,"label");
        a.owner=lookup(b.units,field(v,"owner"));
        const auto& owner=b.units[a.owner];
        require(used.insert(a.key).second && !v.HasMember("slot"),"duplicate alias or obsolete skill slot");
        if(owner.hero){
            a.rangeTag=readText(v,"range_tag");
            require(a.rangeTag=="melee" || a.rangeTag=="ranged" || a.rangeTag=="none","invalid static type");
        }
        if(v.HasMember("ripostable"))a.ripostable=flag(v,"ripostable");
        if(v.HasMember("cross"))a.cross=flag(v,"cross");
        if(v.HasMember("attributes"))for(auto& z:rows(v,"attributes",0,1024))a.attributes.emplace_back(str(z));
        a.ref=readText(v,"ref"); a.native=readText(v,"native_id"); a.variant=readText(v,"variant",true);
        a.level=integer(v,"level",0,2147483647);
        require(readText(v,"owner_uid")==owner.origin.uid && a.origin.path==owner.origin.path,"skill owner origin");
        require(a.variant.size()<=64 && a.variant.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos,"skill variant");
        // Stable tuple. No index, display label, ordinal arithmetic, or file-content
        // version participates in the identity; the pack hash binds actual bytes.
        string context=owner.origin.uid+'\0'+a.native+'\0'+std::to_string(a.level);
        auto [it,added]=originIdentities.emplace(a.origin.uid,context);
        require(added || it->second==context,"conflicting source binding");
        require(local.insert(context+'\0'+a.variant).second,"duplicate local skill");
        string tuple=string("battle-skill/v2")+'\0'+a.origin.path+'\0'+a.origin.uid+'\0'+context+'\0'+a.variant;
        require(a.ref=="sk_"+sha(tuple) && b.byRef.emplace(a.ref,int(b.skills.size())).second,"invalid or duplicate skill ref");
        a.launch=integer(v,"launch",1,15); a.target=integer(v,"target",1,15);
        auto kind=field(v,"action");
        a.friendly=known<bool>(kind,{{"heal",true},{"assist",true},{"attack",false}});
        if(v.HasMember("self_only")) a.selfOnly=flag(v,"self_only");
        if(v.HasMember("allow_self")) a.allowSelf=flag(v,"allow_self");
        if(v.HasMember("ignore_stealth")) a.ignoreStealth=flag(v,"ignore_stealth");
        if(v.HasMember("ignore_protection")) a.ignoreProtection=flag(v,"ignore_protection");
        if(v.HasMember("ignore_guard")) {
            require(b.format>=13 && !a.friendly,"unversioned guard bypass");
            a.ignoreGuard=flag(v,"ignore_guard");
        }
        a.group=flag(v,"group");
        if(v.HasMember("random")) {
            a.random=flag(v,"random");
            require(a.random && owner.hero && !a.friendly && !a.group && kind=="attack","invalid random target");
        }
        if(v.HasMember("extra_count") || v.HasMember("extra_chance_bp")) {
            require(b.format>=18 && !owner.hero && !a.friendly && !a.group && !a.random,
                    "unsupported extra target shape");
            a.extraCount=integer(v,"extra_count",1,3);
            a.extraChance=integer(v,"extra_chance_bp",1,10000);
        }
        a.limit=integer(v,"limit",0,owner.hero?256:0);
        a.acc=integer(v,"acc",0,30000); a.damage=integer(v,"damage",-10000,30000);
        a.crit=integer(v,"crit",-10000,10000); a.canCrit=flag(v,"can_crit"); a.invalidatesStall=flag(v,"invalidates_stall");
        a.low=integer(v,"low",0,1000); a.high=integer(v,"high",a.low,1000); a.shift=integer(v,"shift",b.format>=15?-4:-3,b.format>=15?4:3);
        require(!a.friendly || ((owner.hero || b.format>=13) && !a.ignoreStealth && !a.ignoreProtection && !a.acc && !a.crit && !a.damage),"support attack flags");
        require(!a.selfOnly || (a.friendly && !a.group && a.allowSelf && a.target==15),"self only");
        require(a.friendly || a.allowSelf,"hostile self flag");
        if(v.HasMember("no_direct_damage")) {
            a.noDirectDamage=flag(v,"no_direct_damage");
            require(b.format>=14 && a.noDirectDamage && !a.friendly && !owner.hero && !a.low && !a.high &&
                    !a.damage && !a.crit && !a.canCrit,"invalid effect-only attack");
        }
        require(a.friendly ? (kind=="heal"?a.high>0:a.high==0) : owner.hero || a.low>0 || a.noDirectDamage,"missing range");
        bool unlinkSelf=false,unlinkTarget=false;
        for(auto& t:rows(v,"effects",0,get(v,"effects").Size())) {
            int id=lookup(b.effects,str(t));
            auto& e=b.effects[id];
            require(e.when!=Trigger::Critical,a.key+" unbound critical effect");
            if(e.op==Op::ClearGuard || e.op==Op::Guard) {
                require(a.friendly && !a.allowSelf && !a.group && !a.establishesGuard &&
                        kind=="assist" && !a.high,"guard target scope");
                if(e.op==Op::ClearGuard) {
                    require(e.clearGuarded && e.clearGuarding,"unsupported partial guard clear");
                    bool& flagSet=e.self?unlinkSelf:unlinkTarget;
                    require(!flagSet,"duplicate clearing action");
                    flagSet=true;
                } else {
                    require(unlinkSelf==unlinkTarget && !(e.multiGuard&&unlinkSelf) && e.cross==a.cross,"guard endpoints or side");
                    a.establishesGuard=true;
                }
            }
            if(e.op==Op::Apply && e.buff==Buff::DiseaseResist)
                require(!owner.hero && !a.friendly,"timed resistance target must be a hero");
            if(e.op==Op::Apply && e.buff==Buff::Horror)
                require(!owner.hero && !a.friendly && !a.canCrit,"unsupported periodic stress source");
            if(a.noDirectDamage) require(e.op!=Op::Modifier && !e.critBonus,"damage modifier without damage");
            if(e.guardedEffect) require(a.friendly && a.group && owner.hero,"guarded bonus scope");
            if(e.op==Op::Summon)require((!a.friendly||(!e.corpseAction.empty()&&a.selfOnly)) && !a.random &&
                std::none_of(a.effects.begin(),a.effects.end(),[&](int i){return b.effects[i].op==Op::Summon;}),"unsupported summon binding");
            if(e.op==Op::Light) for(int prior:a.effects)
                require(prior!=id,a.key+" duplicated once-only light effect");
            if(e.annotated()) {
                require(owner.hero && (e.clearDebuffValid || (!a.friendly && !a.group)),
                        "unsupported cast modifier owner or target");
                require(std::find(a.effects.begin(),a.effects.end(),id)==a.effects.end(),"repeated cast modifier");
            }
            require(e.op!=Op::Shuffle || (!a.friendly && !a.random && (a.group==!e.once||e.partyShuffle)),"shuffle target shape");
            require(e.op!=Op::Disease || (!owner.hero && !a.friendly),"unsupported disease recipient");
            require(!a.friendly || (e.op!=Op::Modifier && e.op!=Op::ClearCorpses && e.op!=Op::Reveal),"hostile support effect");
            a.conditionalCrit|=e.critBonus!=0;
            a.effects.push_back(id);
        }
        require(!a.noDirectDamage || !a.effects.empty(),"empty effect-only attack");
        if(v.HasMember("modes")){
            a.response=flag(v,"response");a.continues=flag(v,"continue_turn");a.turnLimit=integer(v,"per_turn",0,100000);
            a.refreshWave=flag(v,"refresh_wave");
            require(!a.continues||a.turnLimit>0||a.limit>0,"unbounded continuation");
            if(a.response){
                auto& d=b.units[a.owner];require(d.counter<0&&!a.friendly&&!a.group&&!a.continues,"bad counter");
                d.counter=int(b.skills.size());
            }
            auto& branches=get(v,"branches");require(branches.IsObject(),"branches");
            for(auto& m:rows(v,"modes",0,owner.modes.size())){
                string k(str(m));require(owner.modes.count(k)>0,"bad form");a.modes.push_back(k);
                if(branches.HasMember(k.c_str())){
                    auto& list=a.branches[k];
                    for(auto& x:rows(branches,k.c_str(),1,b.effects.size())){
                        int n=lookup(b.effects,str(x));auto& e=b.effects[n];
                        require(e.op!=Op::Mode||owner.modes.count(e.mode),"undefined mode");
                        list.push_back(n);
                    }
                    std::stable_sort(list.begin(),list.end(),[&](int x,int y){return b.effects[x].queued<b.effects[y].queued;});
                }
            }
            require(a.branches.size()==branches.MemberCount()&&(a.branches.empty()||a.branches.size()==a.modes.size()),"partial mode mapping");
        }
        require(kind!="assist" || !a.effects.empty() || !a.branches.empty() || (a.selfOnly&&a.shift),"empty support");
        require(!(unlinkSelf || unlinkTarget) || a.establishesGuard,"incomplete guard combination");
        const bool alliedStats=v.HasMember("support_stats");
        if(alliedStats) {
            const auto& columns=get(v,"support_stats");
            require(b.format>=18 && !owner.hero && kind=="assist" && !a.establishesGuard &&
                    columns.IsObject() && columns.MemberCount()==3 && !a.allowSelf && !a.selfOnly &&
                    integer(columns,"accuracy_bp",1,30000)>0 &&
                    integer(columns,"high",integer(columns,"low",1,1000),1000)>0,
                    "invalid allied attack columns");
        }
        if(a.friendly && !owner.hero && a.selfOnly){
            require(!a.canCrit&&!a.group&&((a.shift&&a.effects.empty())||
                (a.effects.size()==1&&!b.effects[a.effects[0]].corpseAction.empty())),"self action shape");
        }else if(a.friendly && !owner.hero) {
            require(!a.canCrit && !a.shift && !a.group,"unhandled monster assist");
            if(!a.establishesGuard) {
                require(b.format>=18 && !a.allowSelf && !a.selfOnly &&
                    ((kind=="heal" && a.effects.empty()) || (kind=="assist" && (alliedStats || !a.effects.empty()))),
                    "unsupported monster support");
                for(auto idx:a.effects) {
                    const auto& e=b.effects[idx];
                    require(e.op==Op::Apply && !e.self && (e.when==Trigger::Hit || e.when==Trigger::Attempt)
                        && e.chance==10000 && e.resist==Resist::None && e.amount>0 && !e.battleLong &&
                        !e.queued && !e.afterDeath && !e.once,"unsafe ally modifier");
                }
            }
        }
        std::stable_sort(a.effects.begin(),a.effects.end(),[&](int i,int j){ return b.effects[i].queued<b.effects[j].queued; });
        b.skills.push_back(std::move(a));
    }
    if(b.schema>=6) {
        // Select a stable localized caption even if the book is serialized in reverse.
        // A subset may omit the beneficiary. Its native name is still shown in that case.
        for(int i=0;i<int(b.skills.size());++i) {
            const auto& a=b.skills[i];
            auto& owner=b.units[a.owner];
            auto [it,added]=owner.localNames.emplace(a.native,i);
            if(!added) {
                const auto& prior=b.skills[it->second];
                if(std::tie(a.level,a.variant,a.ref)<std::tie(prior.level,prior.variant,prior.ref)) it->second=i;
            }
        }
    }
}
std::vector<int> loadKit(const Book& b,const V& member,int ownerIndex,bool inert) {
    vector<int> result;
    const auto& owner=b.units[ownerIndex];
    const auto maximum=owner.skillSlots<0?b.skills.size():size_t(owner.skillSlots);
    for(auto& item:rows(member,"kit",inert||owner.hero?0:1,inert?0:maximum)) {
        auto it=b.byRef.find(string(str(item)));
        if(it==b.byRef.end()) throw Err("unresolved reference: "+string(str(item)));
        auto id=it->second;
        require(!b.skills[id].response && b.skills[id].owner==ownerIndex && std::find(result.begin(),result.end(),id)==result.end(),
                "wrong skill owner or duplicate");
        result.push_back(id);
    }
    std::set<string> aux;
    for(auto& k:owner.aux)require(aux.insert(k).second && std::count_if(result.begin(),result.end(),
        [&](int i){return b.skills[i].native==k;})==1,"missing or repeated auxiliary");
    return result;
}
void loadPolicy(Book& b,Definition& d,const V& member) {
    auto policy=rows(member,"policy",d.defaultKit.size(),d.defaultKit.size());
    int i=0;
    for(auto& row:policy) {
        auto& a=b.skills[d.defaultKit[i++]];
        require(field(row,"ref")==a.ref && field(row,"native_id")==a.native && (!a.friendly || a.establishesGuard || b.format>=18),
                "wrong monster skill policy");
        if(row.HasMember("bonus"))for(auto& v:rows(row,"bonus",1,row["bonus"].Size())){
            require(flag(v,"is_round_finish") && flag(v,"is_post_turn") && a.selfOnly,"bonus phase");
            a.bonus.push_back({readText(v,"ally_base_class_id"),integer(v,"ally_count_min",1,4),integer(v,"ally_count_max",1,4),flag(v,"ignore_if_stun")});
        }
        if(row.HasMember("cooldown")) {
            require(b.format>=8,"unversioned skill cooldown");
            a.cooldown=integer(row,"cooldown",1,255);
            d.trackTurns=true;
        }
        const bool unweighted=row.HasMember("unweighted");
        if(unweighted) require(b.format>=18 && !a.friendly && flag(row,"unweighted"),
                              "invalid unweighted skill");
        for(auto& raw:rows(row,"weights",unweighted?0:1,get(row,"weights").Size())) {
            SkillWeight w{integer(raw,"amount",1,1000000000),integer(raw,"turn",0,256),integer(raw,"min_unstunned",0,4)};
            unsigned fields=3;
            if(raw.HasMember("absent_class")){w.absentClass=readText(raw,"absent_class");w.actorsMin=integer(raw,"actors_min",1,4);fields+=2;}
            if(raw.HasMember("unmarked_min")){w.unmarkedMin=integer(raw,"unmarked_min",1,4);++fields;}
            if(raw.HasMember("corpse_enabled")){w.corpseEnabled=flag(raw,"corpse_enabled");++fields;}
            const bool guards=raw.HasMember("guarded_monsters_min") || raw.HasMember("guarded_monsters_max");
            const bool width=raw.HasMember("monsters_size_min") || raw.HasMember("monsters_size_max");
            if(raw.HasMember("hp_below_bp")) {
                require(b.format>=18 && a.friendly && a.high>0 && !a.allowSelf,"invalid heal filter");
                w.hpBelow=integer(raw,"hp_below_bp",1,10000);
                ++fields;
            }
            if(guards) {
                require(b.format>=13 && a.establishesGuard && width,"unsupported ally guard condition");
                w.guardedMin=integer(raw,"guarded_monsters_min",0,4);
                w.guardedMax=integer(raw,"guarded_monsters_max",w.guardedMin,4);
                fields+=2;
            }
            if(width) {
                require(guards || (b.format>=15 && !a.friendly) || b.format>=18,"unsupported occupancy condition");
                w.spacesMin=integer(raw,"monsters_size_min",0,4);
                w.spacesMax=integer(raw,"monsters_size_max",w.spacesMin,4);
                fields+=2;
            }
            if(raw.HasMember("ally_base_class_id")) {
                require(b.format>=8,"unversioned ally condition");
                w.allyBase=readText(raw,"ally_base_class_id");
                require(std::any_of(b.units.begin(),b.units.end(),[&](const Definition& other){
                    return !other.hero && !other.inert && other.baseClass==w.allyBase;
                }),"unresolved living ally class");
                ++fields;
            }
            if(raw.HasMember("virtued_heroes_max")) {
                require(b.format>=14 && b.expedition.resolve.enabled,"unversioned virtue gate");
                w.maxVirtuous=integer(raw,"virtued_heroes_max",0,4);
                ++fields;
            }
            if(raw.HasMember("marked_heroes_min") || raw.HasMember("marked_heroes_max")) {
                require(b.schema>=4,"marked count schema");
                w.minMarked=integer(raw,"marked_heroes_min",0,4);
                w.maxMarked=integer(raw,"marked_heroes_max",w.minMarked,4);
                fields+=2;
            }
            if(raw.HasMember("requires_status") || raw.HasMember("condition_effect_uid")) {
                require(b.schema>=4 && !a.group && !a.random && !a.friendly,"target condition scope");
                const auto condition=readText(raw,"requires_status");
                const auto uid=readText(raw,"condition_effect_uid");
                // The reader must be owned by this skill. Inflicting a status
                // with the same name never satisfies this constraint.
                for(int id:a.effects) {
                    const auto& effect=b.effects[id];
                    if(effect.op!=Op::Modifier || effect.status!=condition) continue;
                    require(effect.tag.empty() && effect.origin.uid==uid && w.conditionEffect<0,"ambiguous status binding");
                    w.conditionEffect=id;
                }
                require(w.conditionEffect>=0,"unresolved skill status predicate");
                fields+=2;
            }
            require(raw.MemberCount()==fields,"unsupported skill weight fields");
            d.trackTurns|=w.turn>0;
            a.weights.push_back(w);
        }
        std::set<Preference> seen;
        for(auto& raw:rows(row,"targets",1,get(row,"targets").Size())) {
            TargetWeight t;
            t.kind=known<Preference>(field(raw,"kind"),{{"random",Preference::Random},{"marked",Preference::Marked},
                       {"stunned",Preference::Stunned},{"stress",Preference::Stress},{"resistance",Preference::Resistance},
                       {"health",Preference::Health},{"ally_class",Preference::Class}});
            t.amount=integer(raw,"amount",(t.kind==Preference::Stunned||t.kind==Preference::Marked)?-100000:1,100000);
            if(t.kind==Preference::Class)t.base=readText(raw,"base");
            const bool plainRandom=!a.friendly && t.kind==Preference::Random;
            if(plainRandom) require(raw.MemberCount()==2,"unrecognized random target filter");
            // A repeated unconditional random desire is additive. Retain both
            // source rows, so the general tie splitter gives each its weight once.
            require(t.amount!=0 && (seen.insert(t.kind).second || (b.format>=15 && plainRandom)),
                    "invalid or repeated target weight");
            if(t.kind==Preference::Health && !a.friendly){require(!flag(raw,"exclusive")&&!flag(raw,"greater"),"hostile HP comparator");}
            else if(t.kind==Preference::Health) {
                // The tied comparison contributes to one recipient. General
                // random desires remain independent and are never discarded.
                require(b.format>=18 && a.friendly && a.high>0 && flag(raw,"friendly") &&
                        raw.MemberCount()==5 && flag(raw,"exclusive") && !flag(raw,"greater"),
                        "unrecognized allied health filter");
            } else if(a.friendly) {
                require(t.kind==Preference::Random && flag(raw,"friendly") &&
                        (a.establishesGuard ? get(row,"targets").Size()==1 : b.format>=18),
                        "unsupported friendly preference");
                if(raw.HasMember("is_guarding") || raw.HasMember("is_guarded")) {
                    require(a.establishesGuard && !flag(raw,"is_guarding") && !flag(raw,"is_guarded") && raw.MemberCount()==5,
                        "unrecognized friendly filter");
                    // This brain has only one desire. An excluded target has zero weight.
                    a.unprotectedOnly=a.nonProtectorOnly=true;
                } else require(raw.MemberCount()==3,"unrecognized ally preference");
            } else require(!raw.HasMember("friendly") && !raw.HasMember("is_guarding") && !raw.HasMember("is_guarded"),
                    "ally filter on hostile selection");
            if(t.kind==Preference::Stress || t.kind==Preference::Resistance) {
                t.greater=flag(raw,"greater");
                t.allowStunned=flag(raw,"allow_stunned");
            }
            if(t.kind==Preference::Resistance) {
                t.allowDoor=flag(raw,"allow_door");
                t.allowLast=flag(raw,"allow_last");
                t.stat=known<Resist>(field(raw,"stat"),{{"bleed",Resist::Bleed},{"move",Resist::Move},
                       {"poison",Resist::Blight},{"stun",Resist::Stun},{"debuff",Resist::Debuff},{"disease",Resist::Disease}});
                require(t.stat!=Resist::Disease || b.expedition.illness.capacity,"disease targeting without resistance");
            }
            a.preferences.push_back(t);
        }
        if(a.friendly && !a.establishesGuard && a.high>0)
            require(seen.count(Preference::Health) && std::all_of(a.weights.begin(),a.weights.end(),
                [](const SkillWeight& w){return w.hpBelow>0;}),"missing allied heal condition");
        if(!seen.count(Preference::Random) && !seen.count(Preference::Health)) {
            // Without random fallback, every positive skill term must prove
            // that a selectable recipient of the same preference exists.
            require(seen.size()==1 && seen.count(Preference::Marked)==1,"missing random fallback");
            for(const auto& w:a.weights)
                require(w.conditionEffect>=0 && b.effects[w.conditionEffect].status=="tagged",
                        "unprotected marked-only preference");
        }
    }
}
#include "resolve_load.inc"
#include "encounter_load.inc"
void loadScenes(Book& b,const V& root) {
    int owner=0;
    for(auto& d:rows(root,"units")) {
        b.units[owner].defaultKit=loadKit(b,d,owner,b.units[owner].inert||b.units[owner].stationary);
        auto& def=b.units[owner];
        if(!def.hero && !def.inert && !def.stationary) {
            std::set<string> names;
            for(const auto& entry:rows(d,"native_actions",1,b.skills.size()))
                require(names.emplace(str(entry)).second,"duplicate monster action");
            for(auto k:def.defaultKit)
                require(names.erase(b.skills[k].native)==1,"wrong monster action");
            require(names.empty(),"missing monster action");
            loadPolicy(b,def,d);
        }
        ++owner;
    }
    // Kits must exist before resolving recursive template references.
    for(auto& e:b.effects) if(e.op==Op::Summon){
        Spawn d{};
        d.kind=lookup(b.units,e.summonKey);
        const auto& u=b.units[d.kind];
        require(u.origin.uid==e.summonUid && !u.hero && !u.inert && (!u.defaultKit.empty()||u.stationary) &&
                u.width*e.summonCount<=4 && u.spawn.empty(),"invalid summon template");
        d.hp=hpTicks(u.maxHp); d.kit=u.defaultKit;
        e.summonIndex=int(b.summons.size());
        b.summons.push_back(std::move(d));
        for(auto& option:e.candidates){
            Spawn s{};s.kind=lookup(b.units,option.key);
            auto& x=b.units[s.kind];
            require(x.origin.uid==option.uid && !x.hero && !x.inert && (!x.defaultKit.empty()||x.stationary) &&
                    x.width*e.summonCount<=4 && x.spawn.empty(),"invalid pool entry");
            s.hp=hpTicks(x.maxHp);s.kit=x.defaultKit;
            option.index=int(b.summons.size());b.summons.push_back(std::move(s));
        }
    }
    loadStall(b,root,get(root,"sources"));
    loadOffers(b,root,get(root,"sources"));
    std::set<string> composed;
    for(auto& v:rows(root,"scenes",1,65536)) {
        Scenario s;
        s.key=readText(v,"id");
        require(b.scene(s.key)<0,"duplicate scene");
        if(b.schema>=5) s.lightBP=integer(v,"light_bp",0,10000);
        else require(!v.HasMember("light_bp"),"scene light needs dynamic schema");
        if(b.expedition.enabled) {
            s.exposure=lookup(b.expedition.exposure,field(v,"exposure"));
            auto n=rows(v,"heroes",1,4).Size();
            int slot=0;
            for(const auto& g:rows(v,"effective_gaps",n,n)) {
                require(g.IsInt(),"missing effective gap");
                s.effectiveGaps[slot++]=within(g.GetInt(),0,6,"effective gap");
                require(b.expedition.exposure[s.exposure].gapMask & (1<<g.GetInt()),"gap outside calibration");
            }
        } else require(!v.HasMember("effective_gaps") && !v.HasMember("exposure"),"unversioned encounter context");
        for(bool hero:{true,false}) {
            for(auto& member:rows(v,hero?"heroes":"enemies",1,4)) {
                Spawn a;
                a.kind=lookup(b.units,field(member,"id"));
                auto& d=b.units[a.kind];
                require(d.hero==hero && !d.inert,d.key+" wrong side");
                a.hp=hpTicks(integer(member,"hp",hero?0:1,d.maxHp));
                const auto& r=b.expedition.resolve;
                a.stress=integer(member,"stress",0,hero?(r.enabled?r.heart:b.p.stress_stop)-1:0);
                loadInitialResolve(b,member,a,hero,get(root,"sources"));
                loadDiseaseState(b,member,a,hero);
                if(member.HasMember("quirks")) {
                    require(hero && b.format>=8,"invalid quirk owner");
                    for(auto& id:rows(member,"quirks",0,10)) {
                        int n=lookup(b.expedition.quirks,str(id));
                        require(std::find(a.quirks.begin(),a.quirks.end(),n)==a.quirks.end(),"duplicate quirk");
                        for(int other:a.quirks) require(!b.expedition.conflict(other,n),"incompatible quirks");
                        for(int k:a.diseases)if(k>=0)require(!b.expedition.illness.entries[k].blocks(b.expedition.quirks[n].key),"initial disease quirk conflict");
                        a.quirks.push_back(n);
                    }
                }
                a.kit=loadKit(b,member,a.kind,false);
                require(hero || a.kit==d.defaultKit,"incomplete or reordered enemy moveset");
                for(auto& fx:rows(member,"effects",0,4096)) {
                    require(fx.IsArray() && fx.Size()==3 && fx[1].IsInt() && fx[2].IsInt(),"invalid effect fixture");
                    auto kind=status(str(fx[0]));
                    require(kind!=Buff::Stun || fx[2].GetInt()==1,"initial stun duration");
                    a.effects.push_back({kind,statusPower(kind,fx[1].GetInt(),"power"),within(fx[2].GetInt(),1,64,"turns")});
                }
                (hero?s.heroes:s.enemies).push_back(std::move(a));
            }
        }
        int width=0;
        for(const auto& u:s.enemies) width+=b.units[u.kind].width;
        require(width<=4,"formation over capacity");
        loadMission(b,v,s,get(root,"sources"));
        if(s.encounterOrigin.uid.starts_with("formation/custom/"))
            require(composed.insert(s.encounterOrigin.uid).second,"duplicate formation identity");
        b.scenes.push_back(std::move(s));
    }
}
#include "../bind.inc"
Book decodeBook(const fs::path& path) {
    std::error_code err;
    auto n=fs::file_size(path,err);
    require(!err && n && n<=(32u<<20),"pack missing or too large");
    std::ifstream stream(path,std::ios::binary);
    string raw(n,'\0');
    require(bool(stream.read(raw.data(),std::streamsize(n))),"read failed");
    auto root=parse(raw,true);
    const int schema=integer(root,"schema",3,19);
    require(field(root,"mode")=="base","schema/mode");
    for(auto it=root.MemberBegin();it!=root.MemberEnd();++it)
        require(str(it->name).substr(0,9)!="requires_","uncompiled intermediate package");
    auto& sources=get(root,"sources");
    Book b;
    if(root.HasMember("modules")){
        std::set<string> ids;
        for(auto& x:rows(root,"modules",1,65536))
            require(ids.insert(readText(x,"id")).second && !readText(x,"version").empty() && readText(x,"sha256").size()==64,"invalid modules");
        b.modules=encode(get(root,"modules"));
    }
    b.data=sha(raw); b.format=schema; b.expedition.enabled=schema>=7;
    b.schema=b.expedition.enabled?integer(root,"basis_schema",3,6):schema;
    require(!root.HasMember("summon_ranks"),"uncompiled formation metadata");
    if(schema>=18) {
        const auto& t=get(root,"target_rules");
        require(t.IsObject() && t.MemberCount()==10 && field(t,"status_reader")=="per_ability" &&
            field(t,"random_skill")=="per_eligible" && field(t,"extra")=="single_roll_without_replacement" &&
            field(t,"roll")=="shared_hit" && field(t,"support")=="non_damaging_friendly" &&
            field(t,"healing")=="strict_fraction_lowest" && field(t,"tie")=="stable_first_health" &&
            field(t,"unweighted")=="no_implicit_weight" && !flag(t,"native_verified"),"unknown target rules");
        b.recipientScores=known<bool>(field(t,"scores"),{{"per_recipient_stress_scaled",true},{"legacy_split",false}});
    } else require(!root.HasMember("target_rules"),"unversioned target rules");
    if(schema>=17) {
        const auto& c=get(root,"context_rules");
        require(c.IsObject() && c.MemberCount()==5 && field(c,"hpbelow")== (schema>=19?"inclusive_fraction":"strict_fraction") &&
            field(c,"stress_above")=="strict_points" && field(c,"in_dungeon")=="pool" &&
            field(c,"firstroundonly")=="before_second_initiative" &&
            !flag(c,"native_verified"),"unknown passive context");
    } else require(!root.HasMember("context_rules"),"unversioned passive context");
    if(schema>=16) {
        const auto& ai=get(root,"brain_rules");
        require(ai.IsObject() && ai.MemberCount()==3 && field(ai,"width")=="declared_slots" &&
                !flag(ai,"zero_native_verified"),"invalid monster decision profile");
        b.conditionalSelection=b.format>=19 && field(ai,"zero_weight")=="sole_or_end_turn";
        require(b.conditionalSelection || field(ai,"zero_weight")=="missing_rule","unsupported zero-weight fallback");
        require(get(root,"expedition").HasMember("stall"),"missing physical rank data");
    } else require(!root.HasMember("brain_rules"),"unversioned monster decision profile");
    if(schema>=14) {
        const auto& h=get(root,"horror_rules");
        require(h.IsObject() && h.MemberCount()==5 && field(h,"clock")=="turn_open" &&
                field(h,"stacks")=="independent" && field(h,"status")=="candidate" &&
                !flag(h,"native_verified"),"unverified periodic stress policy");
        b.horrorDifficulty=known<bool>(field(h,"difficulty"),{{"source_monster",true},{"none",false}});
    } else require(!root.HasMember("horror_rules"),"unversioned periodic stress profile");
    if(schema>=13) {
        const auto& g=get(root,"guard_rules");
        require(field(g,"clock")=="protected_turn_end" && field(g,"status")=="candidate" &&
                !flag(g,"native_verified"),"guard timing not calibrated");
        b.partialGuard=known<bool>(field(g,"area"),{{"none",false},{"outside_targets",true}});
        b.stunBreaksGuard=known<bool>(field(g,"stun"),{{"suspend",false},{"end_outgoing",true}});
    } else require(!root.HasMember("guard_rules"),"unversioned guard profile");
    loadGlobals(b,get(root,"constants"));
    loadExpedition(b,root,sources);
    loadQuirks(b,root,sources);
    loadTown(b,root,sources);
    loadLighting(b,root,sources);
    loadDiseases(b,root,sources);
    loadEffects(b,root,sources);
    loadUnits(b,root,sources);
    loadGear(b,root,sources);
    loadTrinkets(b,root,sources);
    loadResistances(b,root,sources);
    loadSkills(b,root,sources);
    if(b.expedition.enabled) loadResolve(b,root,sources);
    loadScenes(b,root);
    if(schema>=17) for(const auto& q:b.expedition.quirks) for(const auto& m:q.effects)
        if(!m.district.empty()) require(std::any_of(b.expedition.stall.pools.begin(),b.expedition.stall.pools.end(),
            [&](const auto& p){return p.region==m.district;}),"unbound passive region");
    bind64(b);
#include "../profiles.inc"
    for(auto& pool:b.expedition.stall.pools)for(auto& row:pool.draws)for(auto& e:row.group)e.hp=hpTicks(b.units.at(e.kind).maxHp);
    return b;
}
}
const Book& book() { return *current; }
void initialize(const std::filesystem::path& explicitPath) {
    require(!current,"already initialized");
    wchar_t name[32768];
    DWORD n=GetModuleFileNameW(nullptr,name,32768);
    require(n>0 && n<32768,"module location");
    const auto root=fs::path(name).parent_path().parent_path();
    static const Book loaded=decodeBook(explicitPath.empty()?root/"data"/"active.json":explicitPath);
    current=&loaded;
}
}




