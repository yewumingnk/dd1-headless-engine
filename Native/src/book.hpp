#pragma once
#include <array>
#include <stdexcept>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace battle {
using std::string_view;
using std::string;
using u64=std::uint64_t;
using u32=std::uint32_t;
using Kind=int;
constexpr int HP_SCALE=10000, HP_LIMIT=50000*HP_SCALE;
inline int hpTicks(long long points){
    if(points<0 || points>2147483647/HP_SCALE)throw std::range_error("hp_amount");
    return int(points*HP_SCALE);
}
inline int hpCapacity(int basePoints,int bp){
    auto raw=1LL*basePoints*(10000LL+bp);
    if(raw>HP_LIMIT || raw< -2147483647LL) throw std::range_error("hp_capacity");
    return int(raw);
}
inline int hpPanel(int v){return v/HP_SCALE+(v%HP_SCALE!=0);}
inline int hpEvent(int ticks,int bp){
    return int((1LL*ticks*bp+5000LL*HP_SCALE)/(10000LL*HP_SCALE));
}
using Skill=int;
using Scene=int;
inline constexpr Skill Move=-1, Pass=-2, Retreat=-3, Invalid=-4;
enum class Buff { Bleed, Blight, Blind, Protection, Speed, Healing, PoisonChance, Mark, Stun, Recovery,
    Precision, Dodge, Crit, CritReceived, BleedChance, BleedResist, BlightResist, StunResist, DebuffResist, MoveResist, Damage, DamageMarked, DamageBleeding, DamageBlighted, DamageStunned, StressReceived, StressHealing, DamageReceived, HealingReceived, Stealth, CritReceivedMarked,
    MaxHp, DodgeScale, DiseaseResist, DeathResist, ResolveBonus, TrapResist, Horror, ReliefReceived, StunChance, DebuffChance, MoveChance, Pierce, Untaggable, BurnHit, Burn, Hot, Decay, GuardBlock, LaunchAny, TargetAny, See, FirePower, Wildfire, PoisonDuration, GuardLength, HotLength, Wild, Reflect, ShuffleTick, Count };
enum class Op { Modifier, Heal, Cure, Shift, Apply, Stress, ClearCorpses, Reveal, Shuffle, Light, Disease, Guard, ClearGuard, Summon, Counter, Mode, Layers, Block, Scatter, Reward, Sacrifice, Restore, Fraction, Transfer, Unmark, Unguard, Shield, FireLane, Initiative, Aim, Hurt, Disorder };
enum class Resist { None, Blight, Bleed, Debuff, Move, Stun, Disease };
enum class Trigger { BeforeDamage, Hit, Critical, Attempt, Miss };
struct Parameters {
#define PARAMETER(name) int name=0;
#include "parameters.inc"
#undef PARAMETER
};
struct Source {
    string uid, path;
    int line=0;
};
struct LayerDef {string key,gate;int weight,mitigation,below;std::vector<string> clear;};
struct EffectRule {
    bool multiGuard=false;
    struct Step {int chance; std::vector<string> finish,advance;};
    string dotId,signal;
    bool oppositeGroup=false;
    std::vector<Step> steps;
    bool spawnLoot=false;
    string fn;
    struct Template{int kind,weight,limit,rank,immediate;};std::vector<Template> wave;
    bool inventory=false, include=false, opponents=false, kill=false, expend=false;
    int threshold=0,excludeRank=0;
    string condition,subject;
    std::vector<int> clearAt;
    string corpseAction;
    bool partyShuffle=false;
    std::vector<LayerDef> layers;
    bool quest=false,cross=false,burnOnly=false;
    int width=0,precision=0;
    string reward;
    std::vector<int> weights; int totalWeight=0;
    Source origin;
    string key,tag,status,requiredSkill,mode;
    bool party=false;
    int bonus=0;
    int disease=-1;
    string summonKey,summonUid;
    bool frontVacancy=false;
    int summonCount=0,summonIndex=-1,spawnRank=1;
    struct Candidate {string key,uid; int weight,index=-1;};
    std::vector<Candidate> candidates;
    int poolWeight=0;
    bool clearDebuffValid=true;
    bool annotated() const { return !requiredSkill.empty() || !clearDebuffValid; }
    Op op{};
    Trigger when{};
    Resist resist{};
    Buff buff{};
    bool reverse=false,clearGuarding=false,clearGuarded=false;
    bool guardedEffect=false;
    struct Part { Buff buff; int amount; bool guarded=false; };
    std::vector<Part> secondary,unresisted;
    int amount=0,turns=0,chance=0,critBonus=0;
    bool self=false,queued=false,once=false,afterDeath=false,removeAfterBattle=false,cleanse=false,battleLong=false;
};
// One template per source UID. Party-specific selections never mutate a shared definition.
struct Equipment {
    Source origin;
    string key;
    int owner=-1,slot=-1,level=-1;
    int acc=0,low=0,high=0,crit=0,speed=0,maxHp=0,dodge=0,protection=0;
};
struct Definition {
    EffectRule changeWave;
    bool special=false,configuredSpawn=false,unmissable=false;std::vector<int> spawnEffects,onHeroKill;
    std::vector<std::pair<int,int>> deathChoices;
    bool priorHp=false,priorCooldowns=false;
    bool freeOnDoor=false,freeOnDeath=false,carryCurrent=false;
    string link,pool,deathBase;
    int phase=-1,full=-1,empty=-1,drain=0,carry=0,deathAmount=0;
    struct Shape{int kind,weight,mask;}; std::vector<Shape> forms;
    struct Hook{string type,skill,ally,last;bool start,end;int min,max,space,lo,hi,heroesMin,heroesMax,hp;int minRound=0;bool below=true;string accessory;string dot;int dotMin=0,dotMax=0,minLife=0,maxLife=10000;bool post=false,heroes=false,monsters=false;};
    std::vector<Hook> triggers;
    int baseActions=1;
    int peerDamage=0;
    bool stationary=false,lockHealing=false;
    std::vector<int> entryFx,fallenAllies,fallenEnemies;
    std::vector<std::pair<Buff,int>> altDoor;
    std::vector<string> aux;
    int auraIndex=-1;
    std::vector<string> exclude,innate;
    std::vector<int> doorFx,moveFx;
    std::vector<std::pair<int,int>> injured;
    std::unordered_map<string,int> locks;
    string forcedTrait,moveKey;
    int stressLimit=-1,capChange=0,aura=0;
    int trapBase=-1;
    int trinketSlots=2, maxResolve=6, weapons=5, armours=5;
    struct Growth { Buff stat; string field; std::vector<int> values; };
    std::vector<Growth> growth;
    Source origin;
    string key,label,weapon,armour,weaponRef,armourRef;
    string baseClass;
    int width=1;
    std::vector<string> tags;
    std::vector<int> critical,spawn;
    int maxHp=0,dodge=0,prot=0,speed=0,low=0,high=0,crit=0,deathResist=0,blightResist=0,bleedResist=0,debuffResist=0,moveResist=0,back=0,forward=0;
    int replacement=-1,lifetime=0,stunResist=0,diseaseResist=-1;
    bool summonRank=false;
    bool countsForBrain=true; // Independent from collision and free summon slots.
    int skillSlots=-1, counter=-1;
    struct Form {int stress=0;string end,afflict;};
    std::unordered_map<string,Form> modes;
    string initial;
    std::vector<int> onAttack;
    bool fixedKit=false;
    std::vector<Skill> defaultKit;
    // Presentation only. Runtime matching uses owner, native name and the holder instance.
    std::unordered_map<string,Skill> localNames;
    bool hero=false,inert=false,randomEligible=true;
    bool stallCounts=false,stallAccelerates=false,stallDisabled=false;
    Source brain;
    bool trackTurns=false;
};
struct SkillWeight {
    long long amount=0;int turn=0,minUnstunned=0;
    int minHealth=0,maxHealth=10000,lastTurn=2147483647,heldRounds=0,minStress=0,stressed=0,cleanMin=0,cleanMax=4;
    int from=0,growth=0,actorsMax=4,heroesMin=0,healthyMin=0,controlsMin=0,controlsMax=4;bool first=false;
    int minMarked=0,maxMarked=4,maxVirtuous=4,hpBelow=0;
    int guardedMin=0,guardedMax=4,spacesMin=0,spacesMax=4;
    string allyBase,absentClass;
    int actorsMin=0,unmarkedMin=0;
    bool corpseEnabled=true;
    int requireGuard=-1,freeMin=0,selfDots=0,selfLimit=10000,allyLow=0,allyHigh=10000;bool allDots=false;
    string hpClass;
    int conditionEffect=-1;  // resolved by source UID against this ability's effects
};
enum class Preference { Trinket, GuardState, Infection, ActorDot, Lane, EmptyCaptor, Random, Marked, Stunned, Stress, Resistance, Health, Class };
struct TargetWeight {
    string base;
    Preference kind{};
    long long amount=0;
    bool greater=false,allowDoor=true,allowLast=true,allowStunned=true;
    Resist stat{};
    int ranks=15;
};
struct Ability {
    std::vector<int> rankScale;
    int initialDelay=0;
    std::vector<string> damageRecipients;
    bool chooseTarget=false;
    int minHp=0,maxHp=10000,burnBonus=0;bool copyBurn=false;
    struct Bonus {string base;int low,high;bool ignoreStun;};
    std::vector<Bonus> bonus;
    std::vector<string> attributes;
    bool sure=false,capture=false,lane=false;
    bool ripostable=true,cross=false;
    Source origin;
    string key,label,ref,native,variant,rangeTag;
    std::vector<string> modes;
    std::unordered_map<string,std::vector<int>> branches;
    bool response=false,continues=false,refreshWave=false;
    int turnLimit=0;
    int owner=0,level=0,launch=0,target=0;
    bool friendly=false,group=false,random=false,selfOnly=false,allowSelf=true;
    bool ignoreStealth=false,ignoreProtection=false,conditionalCrit=false;
    bool ignoreGuard=false,establishesGuard=false,unprotectedOnly=false,nonProtectorOnly=false;
    int acc=0,damage=0,crit=0;
    bool canCrit=false,invalidatesStall=false,noDirectDamage=false;
    int low=0,high=0,shift=0,limit=0,cooldown=0;
    int extraCount=0,extraChance=0;
    std::vector<int> effects;
    std::vector<SkillWeight> weights;
    std::vector<TargetWeight> preferences;
};
struct StartEffect { Buff kind; int amount,turns; };
struct Spawn {
    int kind,hp,stress;
    std::array<int,2> loadout{-1,-1};
    std::array<string,2> gearUids{};
    int initialTrait=-1,resolveBonus=0,resolveLevel=-1;
    bool scar=false,heartInjury=false,heartRecovery=false;
    std::array<int,3> diseases{-1,-1,-1};
    std::vector<string> exclusions;
    std::vector<int> quirks;
    u32 townMask=0;
    struct Item { int kind=-1; string uid; int slot=-1,spent=0,uses=-1; };
    std::vector<Item> trinkets;
    std::vector<Skill> kit;
    std::vector<StartEffect> effects;
};
// Units are hundredths of one light point. Integer boundaries use (lower,upper].
struct LightBand {
    int lower=-1,upper=10000;
    int heroDodge=0,heroCrit=0,monsterAccuracy=0,monsterCrit=0,monsterDamage=0,stressDamage=0;
    int stressChance=0; // Source field retained separately; its triggering event remains unresolved.
};
struct Lighting {
    std::array<LightBand,5> bands{};
    int bandFor(int value) const {
        for(int i=0;i<4;++i) if(value>bands[i].lower) return i;
        return 4;
    }
};
// Schema 7 adds encounter context without changing how older source packs are interpreted.
// Multipliers are signed basis-point offsets, never a lookup by a skill or a hero name.
struct Exposure {
    string key, evidence;
    int residual=0, incoming=0;
    bool fieldIndependent=false,observedBarks=false,observedDoor=false;
    string doorEvidence;
    int gapMask=0;
};
using Modifiers=std::array<int,int(Buff::Count)>;
enum class Act { None, Bark, Shift, Ignore, RandomCast, SelfAttack, Mark, AllyAttack, Soothe,
                 SootheParty, Inspire, InspireParty, Recover, Consume };
enum class Reaction { Move, Heal, Buff, Item, Retreat, SelfHit, SelfMiss, AllyHit, AllyMiss,
                      AttackHit, AttackMiss, AfterMove, BlockEffect, Count };
struct ActOut {
    Act op{};
    int weight=0,value=0,effect=-1,line=0;
    std::vector<string> classes;
    bool eligible(string_view id) const {
        if(classes.empty()) return true;
        for(const auto& x:classes) if(id==x) return true;
        return false;
    }
};
struct Reflex {
    int chance=0,effect=-1,line=0;
};
struct Trait {
    bool exclusive=false,indirectRelief=false;
    string key,label;
    Source origin;
    bool virtue=false;
    int weight=0,index=0;
    Modifiers adjust{};
    std::vector<ActOut> turn;
    std::array<Reflex,int(Reaction::Count)> reactions{};
};
struct ResolveRules {
    bool enabled=false,noRollIfAbsorbed=false;
    int threshold=0,heart=0,afterHeart=0,afterLoss=0,relief=0,deactivate=0,feedback=-1,deathCap=0;
    int base=0,minimum=0,maximum=0,barkPerGap=0;
    std::array<int,7> difficulty{};
    std::array<int,4> history{};
    Modifiers recovery{};
    std::vector<Trait> traits;
};
struct Disease {
    int slots=1;
    string key,label;
    Source origin;
    int index=0,weight=0;
    bool replaceable=false;
    std::vector<string> incompatible;
    struct Modifier { Buff stat; int amount,above; string refs; };
    std::vector<string> pending;
    bool blocks(const string& id) const {
        for(auto& key:incompatible)if(key==id)return true;
        return false;
    }
    std::vector<Modifier> effects;
};
struct DiseaseRules {
    bool requireUnique=false;
    int threshold(int resist) const { return base-resist; }
    std::vector<Disease> entries;
    int capacity=0,base=0;
};
struct Formation {
    Source origin;
    int lower=0,upper=0,spaces=0;
    std::vector<Spawn> group;
    std::vector<string> unknown;
};
struct Reinforcements {
    string key,path,region;
    int total=0,difficulty=0;
    std::vector<Formation> draws;
};
struct StallRules {
    bool enabled=false,extraForTwo=false;
    int reset=0,extraWhen=0,extraRounds=0;
    std::vector<Reinforcements> pools;
};
struct Quirk {
    int inHall=0, backing=0;
    bool negative=false;int missStress=0;
    int missConvert=0;
    string key;
    Source origin;
    struct Modifier {
        Buff stat;
        int amount,aboveBP=-1,belowBP=-1;
        int hpBelow=-1,stressAbove=-1;
        bool firstOnly=false, later=false, atDoor=false, inverse=false;
        int atRank=-1,hpAbove=-1;
        string refs;
        string pair;
        bool dynamic() const {return (!gate.empty()&&stat!=Buff::MaxHp)||hpBelow>=0 || hpAbove>=0 || stressAbove>=0 || atRank>=0 || atDoor;}
        string gate,subject;
        int need=0;
        string district;
        bool active(int bp) const {
            return (aboveBP<0 || bp>aboveBP) && (belowBP<0 || (bp>=0 && bp<belowBP));
        }
    };
    std::vector<Modifier> effects;
    std::vector<int> excludes;
};
struct Trinket {
    string pair; int charges=-1;bool protect=false;
    std::unordered_map<string,std::vector<int>> hooks;
    std::vector<int> injured,killed,attacked;
    string key;
    Source origin;
    int limit=0;
    std::vector<int> classes;
    std::vector<Quirk::Modifier> effects;
};
// One indivisible source option may set several base modifiers at once.
struct TownEffect {
    string key;
    std::vector<string> ids;
    std::vector<Quirk::Modifier> effects;
};
struct Expedition {
    std::vector<TownEffect> town;
    std::vector<Quirk> quirks;
    std::vector<Trinket> trinkets;
    bool conflict(int a,int b) const {
        for(int n:quirks[a].excludes) if(n==b) return true;
        for(int n:quirks[b].excludes) if(n==a) return true;
        return false;
    }
    DiseaseRules illness;
    StallRules stall;
    ResolveRules resolve;
    bool enabled=false;
    std::array<int,7> stressByGap{};
    int stressFloor=0;
    std::vector<Exposure> exposure;
};
// The map's region level indexes an offer row. It is distinct from quest difficulty,
// which is bound by the selected encounter pool and cannot change between rooms.
struct QuestOffer {
    string key,district,type,pointer;
    int regionLevel=-1,length=0,weight=0;
};
struct Scenario {
    bool canRetreat=true;int leaveCost=0;
    string key;
    int lightBP=-1;
    int exposure=0,region=-1;
    bool sensitivity=false,requiresEntry=false,stallEnabled=true,usesOffer=false;
    Source encounterOrigin;
    string encounter,quest,questId,groupName;
    int length=0;
    std::array<int,4> effectiveGaps{};
    std::vector<Spawn> heroes,enemies;
};
struct Book {
    bool keepTimed=true,retainOnTransit=true;
    string modules;
    std::vector<Trinket> auras;
    bool reactionAudit=false;
    string data;
    int schema=0,format=0;
    bool partialGuard=false,stunBreaksGuard=false;
    bool horrorDifficulty=false;
    bool recipientScores=false;
    bool conditionalSelection=false;
    Parameters p;
    Lighting lighting;
    Expedition expedition;
    std::vector<Definition> units;
    std::vector<Equipment> gear;
    std::unordered_map<string,int> gearByRef;
    std::vector<EffectRule> effects;
    std::vector<Spawn> summons;
    std::vector<Ability> skills;
    std::unordered_map<string,Skill> byRef;
    std::vector<QuestOffer> offers;
    std::vector<Scenario> scenes;
    Scene scene(string_view key) const {
        for(size_t i=0;i<scenes.size();++i) if(scenes[i].key==key) return int(i);
        return -1;
    }
};
// The process publishes exactly one const table before creating any battle or worker.
// Handles are compact indices within this table. Files use stable IDs and source UIDs.
const Book& book();
inline constexpr string_view extra[]={"move","pass","retreat"};
inline constexpr string_view extraNames[]={"移动","跳过","撤退"};
inline string_view key(Skill k) { return k>=0?string_view(book().skills[k].key):extra[-1-k]; }
inline string_view skillName(Skill k) { return k>=0?string_view(book().skills[k].label):extraNames[-1-k]; }
inline constexpr string_view commonRefs[]={"core.move","core.pass","core.retreat"};
inline string_view abilityRef(Skill k) { return k>=0?string_view(book().skills[k].ref):commonRefs[-1-k]; }
inline const Parameters& params() { return book().p; }
}


