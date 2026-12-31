#pragma once
#include <optional>

#include <algorithm>
#include <memory>
#include <map>
#include <set>
#include <tuple>
#include <deque>
#include <iomanip>
#include <istream>
#include <ostream>
#include <stdexcept>
#include "book.hpp"
#include "turns.hpp"
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

// The simulation itself uses no UE, I/O, JSON, wall clock, OS RNG or global mutable state.
namespace battle {
constexpr int version=2;
constexpr char kernel[]="combat-1.9.0-pre12-field1";
constexpr char generator[]="SplitMix64/domain-v1/rejection32";
enum class Status { Running, Won, Lost, Retreated, Missing, Interrupted };
enum class Reason { None, StressLimit, Stall, Effects, RoundLimit, NoEnemyAction, InvalidOrder, PolicyException, RejectedAction, ZeroAtDoor, DamageRange, UnknownRegion, MissingFormation, FullFormation, ZeroWeight, DiseaseReplacement, ReliefOrder, ReliefRound, ReliefScope };
enum class Stream { Initiative, Target, Hit, Crit, Damage, Effects, Heal, Death, Stress, Retreat, Resolve, Trait, ActOut, Reflex, Reinforcement, Disease, Opening, Count };
enum class Surprise { None, Heroes, Monsters };
inline constexpr string_view surprises[]={"none","heroes","monsters"};
enum class Type { Battle, Round, Turn, Use, Hit, Miss, Crit, Damage, Heal, Dot, Cure, Resist, Move, Death, Door,
                  Stress, Status, Retreat, End, Error, Corpse, Expire, NoHeal, Skip, Light, Resolve, Recover, Heart, ActOut, Refuse, Feedback, Illness, Immune, StallWarning, Reinforce, Displace, HpLoss, ResolveSkipped, Surprise, Guard, GuardEnd, Intercept, Form, Counter, Passive, Conversion, SourceMod };
enum class GuardEnd { Cleared, Expired, Death, Transition, Stunned };
inline constexpr string_view guardReasons[]={"cleared","expired","death","battle_end","stun"};
enum class Cause { Normal, Kill, Crit, FriendCrit, Door, AllyDeath, Pass, Retreat, CritHeal, SelfHeal, Saved, Enter, Leave, Bleed, Blight, Stall, Ability, Resolve, Heart, Bark, Trait, Absorbed, Horror };
inline constexpr string_view outcomes[]={"running","won","lost","retreated","missing_rule","interrupted"};
inline constexpr string_view reasons[]={"","压力达到 100，折磨与美德尚未接入","拖延判定达到警戒线，增援尚未接入","状态槽已满","超过 128 回合保护线","未找到合法怪物动作","行动队列异常","策略调用出错","策略返回非法或过期动作","死门零伤命中，死亡检定规则未证实","伤害倍率超出可验证数值范围",
    "增援需要任务地区与难度，原始场景未提供","抽中编队有未接入的成员或占位规则","增援位置不足，无法完整入场","怪物可用技能权重全为零，后续行为待核","疾病满槽存在多个可替换项，选择规则待证","减压来源叠加顺序待证","接受减压取整待证","该来源是否受接受减压影响待证"};
static_assert(sizeof(reasons)/sizeof(reasons[0])==int(Reason::ReliefScope)+1);
inline constexpr string_view buffNames[]={"流血","中毒","命中降低","防护提升","速度提升","治疗提升","中毒概率提升","标记","眩晕","眩晕恢复抗性",
    "命中提升","闪避","暴击率","受暴击率","流血概率","流血抗性","中毒抗性","眩晕抗性","减益抗性","位移抗性","伤害","对标记伤害","对流血伤害","对中毒伤害","对眩晕伤害","所受压力","压力恢复","所受伤害","受疗","潜行","被标记时受暴击率",
    "生命上限","闪避倍率","疾病抗性","死亡抗性","美德概率","陷阱抗性","恐惧","接受减压","眩晕概率","减益概率","位移概率","无视防护","免疫标记","命中附加燃烧","燃烧","持续治疗","燃烧衰减","禁止守护","任意出手位","任意目标位","无视潜行","燃烧增强","蔓延","中毒时长","守护时长","持续治疗时长","随机目标","反射","周期换位"};
static_assert(sizeof(buffNames)/sizeof(buffNames[0])==int(Buff::Count));
inline constexpr string_view streams[]={"initiative","target","hit","critical","damage","effects","heal","death","stress","retreat","resolve","trait","act_out","reaction","reinforcement","disease","opening"};
static_assert(std::size(streams)==int(Stream::Count));
// Millionths match native log precision. The simulator draws at basis-point resolution.
inline bool hitTest(int rawPPM,int rollPPM) {
    return rollPPM<rawPPM || rollPPM>=params().cutoff*100;
}

using Draws = std::array<unsigned long long,int(Stream::Count)>;
struct Dice {
    Draws draws{};
    std::array<u64,int(Stream::Count)> value{};
    static u64 next(u64& v) noexcept;
    explicit Dice(u32 seed=0) noexcept;
    int pick(Stream stream, int span) noexcept;
    bool odds(Stream stream,int bp) noexcept;
};
// Formation-order recipients at selection time. A zero primary target denotes a pool for one post-submission random pick.
using Recipients=std::array<int,4>;
struct Action {
    int v, id, seq, actor;
    Skill skill;
    int target;
    int iid;
    Recipients targets{};
    int remaining=0;
    bool operator==(const Action&) const = default;
};
struct Choices {
    std::vector<Action> actions;
    int count=0;
    auto begin() const { return actions.begin(); }
    auto end() const { return actions.begin()+count; }
};
enum class Pace { Holder, Round, Tile, Room, Week, Encounter, Quest };
struct Effect {
    Buff kind{};
    int iid=0, source=0, amount=0, turns=0;
    bool removeAfterBattle=false,tickNow=false;
    const EffectRule* rule=nullptr; // Book storage is immutable for the process lifetime.
    const EffectRule* origin=nullptr; // Provenance does not change trigger semantics.
    bool requiresGuarded=false;
    Pace pace=Pace::Holder;
    int gate=0; // 1 melee 2 ranged 3 large target 4 front 5 rear
    std::string fieldSource,subject;
    bool fromSkill=false;
};
struct Unit {
    struct Timed {const EffectRule* def;int index,source;};
    std::vector<Timed> timed;
    bool carries(const string& key)const{return std::any_of(timed.begin(),timed.end(),[&](auto& x){return x.def->dotId==key;});}
    bool lootEligible=true;
    struct Layer {const LayerDef* def;int iid,turns;bool quest;};
    std::vector<Layer> layers;
    int previousSeat=0,heldRounds=0;
    int poolCap=0,initiative64=0,prisoner=0,controlled=0,master=0,marks=0,spent64=0;
    int extra=0, doorRound=-1;
    int blocks=0,scatter=0,scatterId=0;
    struct Drop{string table; int index,roll;};
    std::vector<Drop> rewards;
    int lockValue(const string& key)const{
        auto i=def().locks.find(key);int v=i==def().locks.end()?0:i->second;
        for(auto& l:layers)if(l.def->gate==key)v+=l.def->weight;
        return v;
    }
    int id=0;
    Kind kind=0;
    const std::vector<Skill>* kit=nullptr;
    // Allocation is local to one battle session. Gear, skill and action
    // instances share a monotonic allocator, independent of definition order.
    int ordinal=0,performed=0,formerKind=-1;
    string mode;
    int counterTurns=0,counterSerial=0,holderTurns=0,actions=0;
    const EffectRule* counterRule=nullptr;
    std::vector<int> turnUses;
    std::array<int,2> gear{};
    std::array<const Equipment*,2> loadout{};
    std::array<string_view,2> gearUids{};
    void bindGear(const Spawn& member) {
        for(int i=0;i<2;++i)gearUids[i]=member.gearUids[i];
        for(int i=0;i<2;++i) if(member.loadout[i]>=0) loadout[i]=&book().gear[member.loadout[i]];
    }
    const string& equipmentRef(int i) const {
        return loadout[i]?loadout[i]->origin.uid:(i?def().armourRef:def().weaponRef);
    }
    const string& equipmentKey(int i) const {
        return loadout[i]?loadout[i]->key:(i?def().armour:def().weapon);
    }
    int equipmentLevel(int i) const { return loadout[i]?loadout[i]->level:0; }
    int baseSpeed() const { return loadout[0]?loadout[0]->speed+loadout[1]->speed:def().speed; }
    int baseHp() const { return loadout[1]?loadout[1]->maxHp:def().maxHp; }
    int baseDodge() const { return loadout[1]?loadout[1]->dodge:def().dodge; }
    int baseProt() const { return loadout[1]?loadout[1]->protection:def().prot; }
    int baseLow() const { return loadout[0]?loadout[0]->low:def().low; }
    int baseHigh() const { return loadout[0]?loadout[0]->high:def().high; }
    int baseCrit() const { return loadout[0]?loadout[0]->crit:def().crit; }
    int baseAcc() const { return loadout[0]?loadout[0]->acc:0; }
    std::vector<int> equipped;
    std::vector<int> uses;
    // Exclusive boundary on this actor's completed actions. Loses no turns during stun.
    struct PriorForm{int kind=-1,hp=0,performed=0;std::vector<int> ready;};
    PriorForm priorForm;
    std::vector<int> readyAfter;
    std::shared_ptr<const std::vector<int>> travelQuirks;
    const std::vector<int>* quirks=nullptr;
    u32 townMask=0;
    struct Worn {
        const Trinket* item=nullptr;
        std::string uid{};
        int iid=0,slot=-1,spent=0,uses=-1;
    };
    std::vector<Worn> trinkets,bag;
    std::vector<string> supplies;
    const Trait* behavior()const;
    std::array<int,int(Buff::Count)> permanent{};
    void bindPassives(const Spawn&,int lightBP);
    int activeRegion=-1, passiveLight=-1;
    struct Part { string source; Buff stat; int value; bool active; string condition="always", instance="", origin="",refs=""; };
    struct Ledger {
        struct Step { string source,instance,condition,operation; int amount,before,after; bool active; string refs=""; };
        std::vector<Step> steps;
        int base=0,lo=-2147483647,hi=2147483647;
        string unit="fixed", rounding="none", origin;
    };
    int evaluate(Buff,Ledger* log=nullptr,int field=0) const;
    const char* predicate(const Quirk::Modifier&) const;
    bool applies(const Quirk::Modifier&) const;
    int protection() const;
    void explain(std::vector<Part>&) const;
    bool firstRound=true,openingModifiers=false,dynamicModifiers=false;
    void syncPassives(int lightBP);
    bool hasPassives() const { return quirks || !trinkets.empty() || townMask; }
    std::array<int,3> common{};
    int rank=0,hp=0,stress=0;
    // Only the protected unit owns the clock. The other endpoint stores its partner id.
    std::vector<int> wards;
    int guardedBy=0,guarding=0,guardTurns=0,guardIid=0;
    const EffectRule* guardRule=nullptr;
    bool scar=false,heartInjury=false,heartRecovery=false;
    int resolveBonus=0,resolveLevel=-1,effectiveGap=0;
    const Trait* trait=nullptr;
    std::array<const Disease*,3> disease{};
    const std::vector<string>* exclusions=nullptr;
    int diseaseCount=0;
    int clearForExclusive() {
        int first=disease[0]->index;
        while(diseaseCount)disease[--diseaseCount]=nullptr;
        return first;
    }
    int lifetime=0, size=0;
    // Retain storage on expiry. Only the first 'size' entries are active.
    // Policies always receive their own compact list, without stale entries.
    std::vector<Effect> effects;
    bool alive() const { return rank>0; }
    bool hero() const { return def().hero; }
    bool door() const { return hero() && alive() && hp==0; }
    const Definition& def() const { return book().units[kind]; }
    int passive(Buff b) const;
    int sum(Buff b,std::vector<Part>* audit=nullptr) const;
    int width() const { return def().width; }
    bool intersects(int mask) const {
        return rank>0 && (mask & (((1<<width())-1)<<(rank-1)))!=0;
    }
    int maxHp() const;
    int defense(int field) const;
    int survival() const;
    int speed() const;
    int abilityId(Skill sk) const {
        if(sk>=Retreat && sk<0) return common[-1-sk];
        if(kit) for(size_t i=0;i<kit->size();++i) if((*kit)[i]==sk) return equipped[i];
        return 0;
    }
};
struct Provenance { int parent=0, holder=0, requested=0, instance=0; Draws draws{}; };
struct Event {
    Type type;
    int n, source, target, before, after, detail, value;
    Cause cause;
    Skill ability;
    int iid;
    Recipients targets{};
    const EffectRule* rule=nullptr;
    int extraCandidates=-1,extraRoll=-1;
    Provenance trace{};
    struct Roll {int raw=0,limit=0,chance=0,roll=-1,crit=0;bool permitted=false;};
    Roll audit{};
    int effectRoll=-1; // Only returned by the audit adapter, never in public events.
};
#include "flow.hpp"
struct SkillCheck {
    int event,source;
    Skill ability;
    int iid;
    const EffectRule* rule;
    Buff stat;
    int amount;
    bool matched;
};
struct ModifierCheck {
    int source,target,effect,base,bonus,damage;
    bool matched;
    int event=0,protection=0,attacker=0;
    bool critical=false;
};
// Indexed by the public damage event, kept out of observations and replay state.
struct ReliefCheck {
    int source,target,before,after,base,done,received;
    Cause why;
    string effect,result;
};
struct StressCheck {
    int event, source, target, before, after, base;
    Cause cause;
    int gap, difficulty, adjustment, field, incoming, individual, condition, applied;
};
// Primary and secondary stats share one gate. Audit only, never serialized as observation.
struct StatusCheck {
    int event, source, target;
    const EffectRule* effect;
    int bonus, resistance, chance, roll;
    bool applied;
};
struct IllnessCheck {
    int event,actor,target,rule,chance,roll,resistance,test,weight,draw,selected,replaced;
};
struct StallCheck {
    int event,battle,round,heroes,enemies,actions,before,after,warning,threshold,region,total,draw,line,joined;
    bool accelerated;
};
struct TraitCheck {
    // Unobserved weights and draws never enter a policy snapshot or public event.
    int event,actor,trait,step,line,total,roll,weight,modifier;
};
struct StrikeCheck {
    int event,source,target,sourceRank,targetRank;
    int base,scaleBP,protectionBP,damage;
    bool critical;
};
struct EnemyChoice {
    int event=0,actor=0,turn=0,skillCount=0,targetCount=0;long long targetRoll=0,skillRoll=0;
    Skill skipped=Invalid;
    int skippedInstance=0;
    int guardedCount=-1,monsterSpaces=-1,virtuousCount=-1;
    int occupiedSpaces=-1;
    bool zeroWeight=false,soleLegal=false;
    std::vector<int> instances;
    std::vector<Recipients> anchors;
    int selected=-1,recipient=-1;
    std::vector<Skill> skills;
    std::vector<long long> skillWeights;
    std::array<int,4> targets{};std::array<long long,4> targetWeights{};
};
struct Ledger {
    int door=0,leave=0,afflicted=0,recovered=0,last=0,actions=0;
};
struct Timeline {
    string uid,label;
    bool fixture=false,pending=false,closed=false,home=false;
    int serial=0,steps=0,back=0,doors=0,rooms=0,weeks=0,ends=0,rounds=0;
    std::array<Ledger,4> members{};
    bool expeditionScope=false;
};
struct Observation {
    Timeline clock;
    int id=0,seq=0,battle=1,round=0,actor=0,marchEvents=0;
    Status status=Status::Running;
    Reason reason=Reason::None;
    Scene scene{};
    const QuestOffer* offer=nullptr;
    Surprise surprise=Surprise::None;
    int lightBP=-1,lightBand=0;
    std::optional<Lighting> localLighting;
    std::array<Unit,8> units{};
};
struct Internal : RoundQueue {
    Dice rng;
    int lastInstance=0,nextEnemy=101;

    struct Patch {int rank,power,left,source;};
    std::vector<Patch> lanes;
    int attempts=0,misses=0,serial=0,eventCount=0,stall=0,idle=0,doorEntries=0;
    int stallBreaks=0;
    bool accelerated=false;
    std::array<std::vector<unsigned char>,4> history{};
    Internal(){for(auto& row:history)row.resize(book().expedition.resolve.traits.size());}
    std::array<bool,4> lastAct{};
    bool lastForced=false;
    int blocked=0;
    Recipients awaiting{};
    int awaitingCount=0;
};
// A checked, session-owned party may override the default team of a source encounter.
// Persistent ids are opaque. Index i always means local actor i+1, even after a move.
struct Admission {
    std::array<std::vector<Effect>,4> carried;
    std::array<int,4> roadMax{};
    string timeline;
    bool fixture=false;
    const QuestOffer* offer=nullptr;
    std::vector<Spawn> heroes;
    std::array<int,4> ranks{};
    std::array<string,4> uids{};
    int lightBP=-1;
    Surprise surprise=Surprise::None;
};
// The campaign owns this clock. Absence differs from confirmation that every effect ended.
struct TownTransition {
    std::array<u32,4> remaining{};
    bool supplied=false;
};
struct Auditor;
class Battle {
public:
    Flow reactions;
    // A checkpoint is consumed only at the exact same boundary reconstructed
    // by replaying the command prefix. No external callback may submit actions.
    void (*onBoundary)(Battle&)=nullptr;
    void writeBoundary(std::ostream&) const;
    void readBoundary(std::istream&);
    void nextWave();
    struct Reply {int holder,attacker,initial,parent;};
    std::deque<Reply> replies;
    explicit Battle(const Admission& road);
    explicit Battle(Scene scene,u32 seed,int instance=1,bool trace=false,const Admission* party=nullptr,Observation* arrival=nullptr,std::vector<Listener> listeners={});
    const Admission* admission() const { return admitted; }
    int heroDeath(int id) const { return id>=1 && id<=4?deathEvents[id-1]:0; }
    int scoped(const Unit&,Buff,const Ability*,const Unit*,std::vector<Unit::Ledger::Step>* log=nullptr) const;
    const Observation& observe() const { return state; }
    const std::vector<Event>& events() const { return journal; }
    const std::vector<EnemyChoice>& selections() const { return decisions; }
    const std::vector<ModifierCheck>& modifiers() const { return checks; }
    const std::vector<StrikeCheck>& strikes() const { return impacts; }
    const std::vector<ReliefCheck>& reliefChecks() const { return reliefLog; }
    const std::vector<StressCheck>& stressChecks() const { return stressLog; }
    const std::vector<StatusCheck>& statusChecks() const { return statusLog; }
    const std::vector<IllnessCheck>& illnessChecks() const { return illnessLog; }
    const std::vector<StallCheck>& stallChecks() const { return stallLog; }
    const std::vector<TraitCheck>& traitChecks() const { return traitLog; }
    const std::vector<SkillCheck>& skillChecks() const { return skillLog; }
    Choices legal() const;
    // Failure is a no-op, including all random streams and the last event journal.
    bool submit(const Action& a);
    // Keep the single authoritative menu local. An in-process policy can only
    // return an action, never a replacement menu or the authorization result.
    template<class Choose>
    Reason chooseAndSubmit(Choose&& choose) {
        const auto choices=legal();
        if(!choices.count) return Reason::InvalidOrder;
        Action action{};
        try { action=choose(choices); }
        catch(...) { return Reason::PolicyException; }
        return accept(action,choices)?Reason::None:Reason::RejectedAction;
    }
    bool next(int v,int instance,int seq,Scene destination=-1,int lightBP=-1,Observation* arrival=nullptr,Surprise surprise=Surprise::None,const TownTransition& town={},int battleTile=0);
    bool march(int instance,int code);

    struct Travel {string op, key, src;int turns=0,gate=0,stat=-1;bool combat=false;} travel;
    int marchSeed=-1, marchLight=-1;
    bool marching=false, backing=false, outsideHall=false;
    void clockEvent(string_view op,int serial,int instance,int code,string_view origin,Pace pace,Observation& arrival,bool first);
    void tick(Unit&,Pace);
    void cleanup(Unit&);
    void clearFrame();
    bool ended() const { return state.status!=Status::Running; }
private:
    friend struct Auditor;
    friend struct Conformance46;
    void transform(Unit&,int,int,bool);
    void wave64(const EffectRule&,Unit&);
    void sync64(Unit&);
    void advanceTimed(Unit&);
    void shuffleOne(Unit&);
    void hooks64(int,const string& last="");
    void special64(const EffectRule&,Unit&,Unit&);
    int pickedSkill=-1;int choice64=0,resume64=0;bool resolving64=false;
    struct Transit {
        int scene;
        std::vector<Spawn> group;
        std::vector<Unit> prior;
    };
    std::vector<Transit> suspended;
    string damage64;
    public:std::vector<string> facts64;
    std::vector<const Spawn*> incoming;
    size_t waveCursor=0;
    int waveVacancies=0,waveModifier=-1;
    void applyWaveModifier(Unit&);
    void replenish(bool empty);
    private:
    // Same lifetime contract as Book. The caller retains the immutable entry until the session closes.
    const EffectRule* applying=nullptr;
    const Admission* admitted=nullptr;
    std::array<int,4> deathEvents{};
    Observation state;
    Internal hidden;
    std::vector<Event> journal;
    std::vector<ModifierCheck> checks;
    std::vector<StrikeCheck> impacts;
    std::vector<ReliefCheck> reliefLog;
    const Ability* activeAbility=nullptr;
    std::vector<StressCheck> stressLog;
    std::vector<SkillCheck> skillLog;
    std::vector<TraitCheck> traitLog;
    std::vector<IllnessCheck> illnessLog;
    std::vector<StatusCheck> statusLog;
    std::vector<StallCheck> stallLog;
    std::vector<EnemyChoice> decisions;
    int triggerParent=0, triggerHolder=0, requested=0, triggerIid=0;
    Skill active=Invalid;
    bool recording;
    void spawn(Unit& slot,const Spawn& entry,int id,int rank);

    bool accept(const Action& a,const Choices& choices);
    const LightBand& environment() const { return (state.localLighting?*state.localLighting:book().lighting).bands[state.lightBand]; }
    void start(Observation* arrival);
    void openingOrder();
    void checkStall();
    void suspendEnemies();
    bool makeSpace(int slots,int source,bool front);
    void joinEnemy(const Spawn& entry,int source,int line,const EffectRule* rule,int seat=0);
    void bonusActions();
    void callReinforcements(StallCheck& step);
    void infect(Unit& actor,Unit& target,const EffectRule& e);
    void beginRound();
    void advance();
    void finish(Status status,Reason reason=Reason::None);
    void emit(Type type,int source=0,int target=0,int before=0,int after=0,int detail=0,int value=0,Cause cause=Cause::Normal);
    Unit* unit(int id);
    int count(bool hero,bool includeCorpse=false) const;
    int occupied(bool hero) const;
    void decideEnd();
    void rank(Unit& who,int targetRank);
    void release65(Unit&);
    void linked65(Unit&);
    void remove(Unit& who);
    void stress(Unit& who,int delta,int source,Cause why,const EffectRule* relief=nullptr,bool fixedReset=false);
    void scheduleCheck(Unit& actor);
    void flushStress();
    void resolveStress(Unit& actor);
    void changeTrait(Unit& actor,const Trait* next);
    void heartAttack(Unit& actor);
    void loseHero(Unit& actor,int source);
    bool turnReaction(Unit& actor);
    bool react(Unit& who,Reaction when,Unit& subject);
    void bark(Unit& who,int effect,Unit* only=nullptr);
    void comment(Unit& actor,Unit& subject,bool hit);
    bool refused(Unit& actor,const Action& move);
    int blockKind(Skill k) const;
    bool blocked(Skill k,int target) const;
    void suffer(Unit& target,int amount,int source,bool crit,bool dot,Cause cause);
    void cure(Unit& target,int source);
    bool heal(Unit& target,Unit& actor,int base,bool allowCrit,Cause why,bool group=false);
    void apply(Unit& target,int source,Buff kind,int power,int turns,bool removeAfterBattle=false,bool criticalSelf=false,const EffectRule* rule=nullptr,const EffectRule* origin=nullptr,bool requiresGuarded=false);
    void releaseGuard(Unit& ward,GuardEnd why);
    void detachGuards(Unit& member,GuardEnd why,bool outgoing=true,bool incoming=true);
    void establishGuard(Unit& guardian,Unit& ward,const EffectRule& rule);
    Unit* guardTarget(Unit& attacker,const Ability& skill,Unit& chosen,const Recipients& selection);
    void pulse(Unit& actor,bool field);
    void upkeep(Unit& actor);
    bool skipStunned(Unit& actor);
    void expire(Unit& actor,int existed);
    void forceForm(Unit& actor,bool terminal);
    void retaliate(Unit& holder,Unit& attacker,int initial,int parent);
    bool reacting=false,continuing=false,closing=false;
    void critEffects(Unit& actor,Unit& target);
    void gearEvent(const string& event,Unit& actor,Unit& target,bool hit=true,bool crit=false,bool killed=false);
    void trigger(const EffectRule& effect,Unit& actor,Unit& target,bool crit,bool victimDied);
    bool matches(const EffectRule& effect,const Unit& target) const;
    void use(Unit& actor,const Action& action);
    void execute(Unit& actor,const Action& action);
    void strike(Unit& actor,const Ability& skill,Unit& target,bool crit,int skillDamage);
    int selectEnemy(const Unit& actor,const Choices& list);
    void targets(const Unit& actor,Choices& list) const;
};
struct Auditor {
    static const Internal& data(const Battle& b) { return b.hidden; }
};
Action baseline(const Choices& choices);
}




