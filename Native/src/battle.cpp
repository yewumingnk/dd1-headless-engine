#include "battle.hpp"
#include <algorithm>
#include <numeric>
#include <sstream>
#include <cassert>
#include <cstdlib>
#include <stdexcept>
#include "selection.hpp"

namespace battle {
using std::min;
using std::max;
using std::clamp;
using Stream::Initiative,Stream::Hit,Stream::Target,Stream::Crit,Stream::Damage,Stream::Effects,Stream::Death,Stream::Stress,Stream::Heal;
namespace {
constexpr int targetExcluded=-2; // An action index is always nonnegative.
constexpr int noPositiveWeight=-3;
int nearest(int base,int bp) { return int((std::int64_t(base)*bp+5000)/10000); }
int up(int base,int bp) { return int((std::int64_t(base)*bp+9999)/10000); }
int resistance(const Unit&,Resist);
bool dotKind(Buff b) { return b==Buff::Bleed || b==Buff::Blight || b==Buff::Burn; }
bool atTurnOpen(Buff b) { return dotKind(b) || b==Buff::Horror; }
}
u64 Dice::next(u64& v) noexcept {
    u64 z=(v+=0x9e3779b97f4a7c15ULL);
    z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;
    z=(z^(z>>27))*0x94d049bb133111ebULL;
    return z^(z>>31);
}
Dice::Dice(u32 seed) noexcept {
    u64 r=seed;
    for(auto& s:value) s=next(r);
}
int Dice::pick(Stream stream,int span) noexcept {
    assert(span>0);
    if(span==1) return 0;
    u32 n=static_cast<u32>(span);
    u32 r,cut=(0u-n)%n;
    do { ++draws[int(stream)]; r=u32(next(value[int(stream)])>>32); } while(r<cut);
    return int(r%n);
}
bool Dice::odds(Stream stream,int bp) noexcept {
    return bp>=10000 || (bp>0 && pick(stream,10000)<bp);
}
const Trait* Unit::behavior()const{
    if(trait)return trait;
    auto& ex=book().expedition;
    auto lookup=[&](const string& key)->const Trait*{
        for(auto& t:ex.resolve.traits)if(t.key.starts_with("behavior/")&&t.key.substr(9)==key)return &t;
        return nullptr;
    };
    for(int j=0;j<diseaseCount;++j)if(auto t=lookup(disease[j]->key))return t;
    if(quirks)for(int j:*quirks)if(auto t=lookup(ex.quirks[j].key))return t;
    return nullptr;
}
void Unit::bindPassives(const Spawn& d,int lightBP) {
    townMask=d.townMask;
    if(!d.quirks.empty()) quirks=&d.quirks;
    trinkets.resize(d.trinkets.size());
    for(size_t i=0;i<trinkets.size();++i) if(d.trinkets[i].kind>=0) {
        trinkets[i].item=&book().expedition.trinkets[d.trinkets[i].kind];
        trinkets[i].spent=d.trinkets[i].spent;trinkets[i].uses=d.trinkets[i].uses;
        trinkets[i].uid=d.trinkets[i].uid;trinkets[i].slot=d.trinkets[i].slot;
    }
    if(hasPassives()) syncPassives(lightBP);
}
namespace {
bool aboveStress(int stress,int thresholdBP) { return stress*100>thresholdBP; }
template<class Fn> void eachPassive(const Unit& u,Fn fn) {
    const auto& ex=book().expedition;
    if(u.quirks) for(int i:*u.quirks) fn(ex.quirks[i]);
    for(const auto& slot:u.trinkets) if(slot.item) fn(*slot.item);
    if(u.townMask) for(size_t i=0;i<ex.town.size();++i)
        if(u.townMask&(u32(1)<<i)) fn(ex.town[i]);
}
}
const char* Unit::predicate(const Quirk::Modifier& m) const {
    if(!m.pair.empty()){
        int count=0;for(auto& slot:trinkets)if(slot.item&&slot.item->pair==m.pair)++count;
        if(count<2)return "set incomplete";
    }
    if(m.inverse && (m.gate.empty()||m.gate=="is_vampire"||m.gate=="has_quirk"||m.gate=="is_stealthed"||m.gate=="in_mode"||m.gate=="is_actor_status"||m.gate=="no_trinkets")){auto positive=m;positive.inverse=false;return predicate(positive)?nullptr:"inverse";}
    if(!m.gate.empty()){
        bool ok=false;
        if(m.gate=="negative_quirk_above"){
            int n=0;if(quirks)for(int k:*quirks)n+=book().expedition.quirks[k].negative;ok=n>m.need;
        }else if(m.gate=="has_item_id")ok=std::find(supplies.begin(),supplies.end(),m.subject)!=supplies.end();
        else if(m.gate=="in_mode")ok=mode==m.subject;
        else if(m.gate=="no_trinkets")ok=std::none_of(trinkets.begin(),trinkets.end(),[](auto& t){return t.item;});
        else if(m.gate=="is_guarding")ok=guarding;
        else if(m.gate=="is_stealthed")ok=sum(Buff::Stealth)>0;
        else if(m.gate=="is_vampire"||m.gate=="has_quirk"){
            for(int i=0;i<diseaseCount;++i)if(m.gate=="has_quirk"?disease[i]->key==m.subject:disease[i]->key.starts_with("disease_vampire_"))ok=true;
        }else if(m.gate=="is_actor_status")ok=sum(m.subject=="tagged"?Buff::Mark:m.subject=="burning"?Buff::Burn:Buff::Bleed)>0;
        else return "requires_context";
        if(!ok)return "condition";
    }
    if(m.firstOnly && firstRound==m.later)return "round";
    if(m.atRank>=0 && m.atRank!=rank)return "rank";
    if(m.atDoor && !door())return "door";
    if(m.hpAbove>=0 && 10000LL*hp<=1LL*m.hpAbove*maxHp())return "hp";
    if(!m.active(passiveLight))return "light";
    if(!m.district.empty() && (activeRegion<0 || book().expedition.stall.pools[activeRegion].region!=m.district))return "district";
    if(m.stressAbove>=0 && !aboveStress(stress,m.stressAbove))return "stress";
    if(m.hpBelow>=0){
        auto delta=10000LL*hp-1LL*m.hpBelow*maxHp();
        if(book().format>=19?delta>0:delta>=0)return "hp";
    }
    return nullptr;
}
bool Unit::applies(const Quirk::Modifier& m) const {return !predicate(m);}
void Unit::syncPassives(int lightBP) {
    passiveLight=lightBP;
    permanent.fill(0);
    dynamicModifiers=openingModifiers=false;
    eachPassive(*this,[&](const auto& rule){
        for(const auto& m:rule.effects) {
            openingModifiers|=m.firstOnly;
            if constexpr(requires{rule.limit;})if(m.gate=="quest_uses_remaining_above"&&m.stat==Buff::MaxHp){
                for(auto& slot:trinkets)if(slot.item==&rule&&(slot.uses>m.need)!=m.inverse)permanent[int(m.stat)]+=m.amount;
                continue;
            }
            if(m.dynamic()) { dynamicModifiers=true; continue; }
            if(applies(m)) permanent[int(m.stat)]+=m.amount;
        }
    });
}
int Unit::passive(Buff b) const {
    int v=permanent[int(b)];
    if(dynamicModifiers && b!=Buff::MaxHp) eachPassive(*this,[&](const auto& rule){
        for(const auto& m:rule.effects)if(m.stat==b&&m.dynamic()){
            if constexpr(requires{rule.limit;})if(m.gate=="quest_uses_remaining_above"){
                for(auto& t:trinkets)if(t.item==&rule&&(t.uses>m.need)!=m.inverse)v+=m.amount;
                continue;
            }
            if(applies(m))v+=m.amount;
        }
    });
    return v;
}
int Unit::sum(Buff b,std::vector<Part>* audit) const {
    int v=passive(b);
    if(audit) eachPassive(*this,[&](const auto& rule){
        for(const auto& m:rule.effects) if(m.stat==b)
            {
                auto reason=predicate(m);
                if constexpr(requires{rule.limit;})if(m.gate=="quest_uses_remaining_above")
                    for(auto& t:trinkets)if(t.item==&rule)reason=((t.uses>m.need)!=m.inverse)?nullptr:"charges";
                string cond=reason?reason:"matched";
                if(m.aboveBP>=0)cond+=" light>"+std::to_string(m.aboveBP);
                if(m.belowBP>=0)cond+=" light<"+std::to_string(m.belowBP);
                if(m.stressAbove>=0)cond+=" stress>"+std::to_string(m.stressAbove);
                if(m.hpBelow>=0)cond+=" hp<="+std::to_string(m.hpBelow);
                if(!m.gate.empty())cond+=" "+m.gate+" "+m.subject;
                if(m.firstOnly)cond+=(m.later?" later":" first");
                if(m.atRank>=0)cond+=" rank="+std::to_string(m.atRank);
                if(m.atDoor)cond+=" at_door";
                if(m.hpAbove>=0)cond+=" hp>"+std::to_string(m.hpAbove);
                if(!m.district.empty())cond+=" "+m.district;
                Part part{rule.key,b,m.amount,!reason,cond};part.refs=m.refs;
                if constexpr(requires{rule.origin;})part.origin=rule.origin.uid;
                if constexpr(requires{rule.limit;})for(auto& slot:trinkets)if(slot.item==&rule)part.instance=slot.uid;
                audit->push_back(part);
            }
    });
    auto add=[&](const string& origin,int amount,bool active,string condition="always",int iid=0){
        if(active) v+=amount;
        if(audit && amount) audit->push_back({origin,b,amount,active,condition,iid?std::to_string(iid):origin});
    };
    if(door())for(auto [k,n]:def().altDoor)if(b==k)add(def().origin.uid,n,true,"at_door");
    if(trait) add(trait->key,trait->adjust[int(b)],true);
    if(b==Buff::MaxHp&&def().stressLimit>=0)add(def().origin.uid,def().capChange,stress>def().stressLimit,"stress_above");
    if(b==Buff::DamageReceived)for(auto& x:layers)if(x.def->mitigation)
        add(x.def->key,x.def->mitigation,x.def->below<0||1LL*hp*10000<1LL*maxHp()*x.def->below,"hpbelow",x.iid);
    if(heartRecovery) add("heartRecovery",book().expedition.resolve.recovery[int(b)],true);
    for(int i=0;i<diseaseCount;++i) for(const auto& m:disease[i]->effects)
        if(m.stat==b){
            const auto& d=*disease[i];
            add(d.key,m.amount,m.above<0 || aboveStress(stress,m.above*100),
                m.above<0?"always":"stress>"+std::to_string(m.above));
            if(audit && m.amount){audit->back().origin=d.origin.uid;audit->back().refs=m.refs;}
        }
    for(int i=0;i<size;++i) {
        const auto& e=effects[i];
        if(e.kind==b && e.origin){
            auto& m=*e.origin;
            if(m.condition=="hpbelow" && 10000LL*hp>1LL*m.threshold*maxHp())continue;
            if(m.condition=="has_buff" && !counterTurns)continue;
            if(m.condition=="is_stealthed" && !sum(Buff::Stealth))continue;
            if(m.condition=="in_rank" && rank!=1+m.threshold)continue;
            if(m.condition=="is_actor_status" && !sum(Buff::Burn))continue;
            if(m.condition=="actorStatus"||m.condition=="riposte")continue;
            if(std::find(m.clearAt.begin(),m.clearAt.end(),rank)!=m.clearAt.end())continue;
        }
        if(e.kind==b && (!e.gate || (e.gate==6 && firstRound) || (e.gate==7 && counterTurns>0))) add(!e.fieldSource.empty()?e.fieldSource:e.origin?e.origin->key:def().key,e.amount,
            (!e.requiresGuarded || guardedBy) && (!e.rule || e.rule->requiredSkill.empty()),e.requiresGuarded?"guarded":e.rule && !e.rule->requiredSkill.empty()?"skill_only":"active_layer",e.iid);
    }
    return v;
}
void Unit::explain(std::vector<Part>& out) const {
    for(int i=0;i<int(Buff::Count);++i) sum(Buff(i),&out);
}
#include "valuation.inc"
// A road transaction uses the authoritative roster projection, never a scene.
Battle::Battle(const Admission& a):admitted(&a),recording(true){
    state.scene=-1;
    state.clock.uid=a.timeline;
    state.clock.pending=true;
    for(size_t i=0;i<a.heroes.size();++i){
        auto& u=state.units[i]; const auto& h=a.heroes[i];
        u.id=u.rank=int(i)+1; u.kind=h.kind; u.hp=h.hp; u.stress=h.stress;
        if(h.initialTrait>=0) u.trait=&book().expedition.resolve.traits[h.initialTrait];
        u.effects=a.carried[i]; u.size=int(u.effects.size());
    }
}
Battle::Battle(Scene scene,u32 seed,int instance,bool trace,const Admission* party,Observation* arrival,std::vector<Listener> listeners):admitted(party),recording(trace) {
    const auto& roster=party?party->heroes:book().scenes[scene].heroes;
    for(auto& spawn:roster){
        auto& d=book().units[spawn.kind];
        if(d.counter>=0||!d.onAttack.empty()||!d.modes.empty()){
            listeners.push_back({"cast46",int(Type::Use),-461,46,Scope::Event,true});
            listeners.push_back({"hit46",int(Type::Hit),-462,47,Scope::Target});
            listeners.push_back({"miss46",int(Type::Miss),-463,48,Scope::Target});
            break;
        }
    }
    if(!listeners.empty())reactions.bind(std::move(listeners));
    if(instance<1 || scene<0 || scene>=int(book().scenes.size())) throw std::invalid_argument("bad scenario or instance");
    if(!party && book().scenes[scene].requiresEntry) throw std::invalid_argument("party required");
    state.id=instance;
    state.scene=scene;
    state.offer=party?party->offer:nullptr;
    const auto& context=book().scenes[scene];
    if(context.usesOffer!=(state.offer!=nullptr) ||
       (state.offer && (context.region<0 || book().expedition.stall.pools[context.region].region!=state.offer->district)))
        throw std::invalid_argument("unbound mission");
    state.surprise=party?party->surprise:Surprise::None;
    state.lightBP=party?party->lightBP:book().scenes[scene].lightBP;
    if(state.lightBP>=0) state.lightBand=book().lighting.bandFor(state.lightBP);
    hidden.rng=Dice(seed);
    int i=0;
    const auto& team=party?party->heroes:book().scenes[scene].heroes;
    if(team.empty() || team.size()>4) throw std::invalid_argument("bad team size");
    for(auto& member:team) {
        spawn(state.units[i],member,i+1,party?party->ranks[i]:i+1);
        ++i;
    }
    if(party) for(int j=0;j<i;++j) for(auto& layer:party->carried[j]){
        auto& u=state.units[j];
        if(u.size!=0 && u.effects[u.size-1].iid>=layer.iid) throw std::invalid_argument("layer_order");
        u.effects.push_back(layer); ++u.size;
        hidden.serial=max(hidden.serial,layer.iid);
    }
    if(party && !party->timeline.empty()) {
        state.clock.uid=party->timeline;
        state.clock.pending=true;
        state.clock.fixture=party->fixture;
        state.clock.label="首次战前";
        if(arrival) *arrival=state;
    } else start(arrival);
}
void Battle::applyWaveModifier(Unit& u){
    if(waveModifier<0||!u.alive()||u.def().inert)return;
    struct Mod{int index;bool hero;Buff stat;int value;};
    static const Mod mods[]={
        #include "../modifiers.inc"
    };
    for(auto& m:mods)if(m.index==waveModifier&&u.hero()==m.hero){
        apply(u,0,m.stat,m.value,-1,true);
        facts64.push_back("wave_modifier:"+std::to_string(u.id)+":"+std::to_string(int(m.stat))+":"+std::to_string(m.value));
    }
}
void Battle::spawn(Unit& u,const Spawn& d,int id,int position) {
    u=Unit{};
    u.kind=d.kind; u.lifetime=u.def().lifetime; u.hp=d.hp; u.rank=position; u.id=id; u.stress=d.stress; u.kit=&d.kit; u.ordinal=position;
    u.resolveBonus=d.resolveBonus;u.mode=u.def().initial;u.turnUses.resize(d.kit.size());
    if(u.hero()) {
        const auto& scene=book().scenes[state.scene];
        u.activeRegion=scene.region;
        u.bindGear(d);
        u.resolveLevel=d.resolveLevel;
        u.effectiveGap=d.resolveLevel<0?scene.effectiveGaps[id-1]:
            max(0,book().expedition.stall.pools[scene.region].difficulty-d.resolveLevel);
        u.scar=d.scar;
        u.heartInjury=d.heartInjury;
        u.heartRecovery=d.heartRecovery;
    }
    u.bindPassives(d,state.lightBP);
    if(!d.exclusions.empty()) u.exclusions=&d.exclusions;
    for(int i:d.diseases) if(i>=0) u.disease[u.diseaseCount++]=&book().expedition.illness.entries[i];
    if(d.initialTrait>=0) u.trait=&book().expedition.resolve.traits[d.initialTrait];
    if(u.diseaseCount&&u.hasPassives())u.syncPassives(state.lightBP);
    if(u.diseaseCount || u.heartRecovery || u.trait || u.hasPassives()) u.hp=min(u.hp,u.maxHp());
    for(int index:u.def().spawnEffects)trigger(book().effects.at(index),u,u,false,false);
    if(u.def().counter>=0 && u.def().special&&!u.def().configuredSpawn){
        static const EffectRule response=[](){EffectRule e;e.key="spawn_counter";e.turns=-1;e.chance=10000;return e;}();
        u.counterRule=&response;u.counterTurns=999;u.counterSerial=++hidden.serial;
    }
    auto companion=[&](Unit& x){
        apply(x,u.id,Buff::Protection,5000,-1,true);apply(x,u.id,Buff::StunResist,2500,-1,true);
        apply(x,u.id,Buff::BleedResist,5000,-1,true);apply(x,u.id,Buff::BlightResist,5000,-1,true);
    };
    if(u.def().baseClass=="drowned_anchor")companion(u);
    if(u.def().baseClass=="drowned_anchored")for(auto& x:state.units)if(x.alive()&&x.def().baseClass=="drowned_captain")companion(x);
    if(u.def().baseClass=="brigand_cannon")apply(u,u.id,Buff::DamageReceived,-2500,-1,true);
    if(u.hero()) for(int& x:u.gear) x=++hidden.lastInstance;
    for(auto& slot:u.trinkets) if(slot.item) slot.iid=++hidden.lastInstance;
    u.equipped.resize(d.kit.size()); u.uses.assign(d.kit.size(),0); u.readyAfter.assign(d.kit.size(),0);for(size_t j=0;j<d.kit.size();++j)u.readyAfter[j]=book().skills[d.kit[j]].initialDelay;
    for(size_t i=0;i<d.kit.size();++i) u.equipped[i]=++hidden.lastInstance;
    if(u.hero()) for(int& x:u.common) x=++hidden.lastInstance;
    if(!u.hero())applyWaveModifier(u);
    for(auto& e:d.effects) apply(u,0,e.kind,e.amount,e.turns);
    for(int i:u.def().spawn) {
        const auto& e=book().effects[i];
        apply(u,u.id,e.buff,e.amount,e.turns,false,false,nullptr,&e);
    }
}
#include "guard.inc"
#include "../mechanics.inc"
void Battle::start(Observation* arrival) {
    // New enemy fixtures are applied while entering the next encounter. The previous
    // terminal status must not suppress them, or overwrite a failure during spawning.
    choice64=resume64=0;damage64.clear();facts64.clear();
    for(auto& h:state.units)if(h.id&&h.hero())h.controlled=h.master=h.prisoner=0;
    state.round=0;
    state.status=Status::Running;
    state.reason=Reason::None;
    hidden.head=hidden.tail=hidden.attempts=hidden.misses=hidden.stall=hidden.idle=0;
    hidden.stallBreaks=0; hidden.accelerated=false;
    hidden.lastAct.fill(false); hidden.lastForced=false; hidden.awaitingCount=hidden.blocked=0;
    hidden.clear();
    if(state.battle>1) for(auto& u:state.units)
        if(u.guardedBy) releaseGuard(u,GuardEnd::Transition);
    for(auto& u:state.units) if(u.id && u.hero()) {
        std::fill(u.uses.begin(),u.uses.end(),0);
        hidden.lanes.clear();u.extra=0;u.doorRound=-1;u.timed.clear();u.holderTurns=u.actions=u.counterTurns=0;u.counterRule=nullptr;u.mode=u.def().initial;
        std::fill(u.turnUses.begin(),u.turnUses.end(),0);
        u.firstRound=true;
        if(state.battle>1 && u.hasPassives()) {
            u.activeRegion=book().scenes[state.scene].region;
            u.syncPassives(state.lightBP);
        }
        if(state.battle>1) {
            if(state.clock.uid.empty()) cleanup(u);
        }
    }
    int i=0,front=1;
    std::vector<Spawn> previousGroup;std::vector<Unit> prior;
    for(auto it=suspended.begin();it!=suspended.end();++it)if(it->scene==state.scene){
        previousGroup=std::move(it->group);prior=std::move(it->prior);suspended.erase(it);break;
    }
    for(auto& entry:previousGroup.empty()?book().scenes[state.scene].enemies:previousGroup) {
        auto& foe=state.units[4+i];
        spawn(foe,entry,hidden.nextEnemy++,front);
        if(!previousGroup.empty()){
            foe.kit=&foe.def().defaultKit;
            const auto& old=prior.at(i);
            foe.lootEligible=old.lootEligible;foe.lifetime=old.lifetime;foe.marks=old.marks;
            if(book().keepTimed)for(int j=0;j<old.size;++j){
                auto e=old.effects[j];
                if(e.turns<=0||e.requiresGuarded)continue;
                if(e.source>4){
                    auto src=std::find_if(prior.begin(),prior.end(),[&](auto& q){return q.id==e.source;});
                    e.source=src==prior.end()?0:foe.id-i+int(src-prior.begin());
                }
                e.iid=++hidden.serial;foe.effects.push_back(e);++foe.size;
            }
            facts64.push_back("resume:"+foe.def().key+":"+std::to_string(foe.hp));
        }
        if(ended()) return;
        foe.ordinal=i+1;
        front+=foe.width();
        ++i;
    }
    for(int j=i;j<4;++j) if(state.units[4+j].id) state.units[4+j]=Unit{};
    for(auto& u:state.units)if(u.alive()&&!u.def().pool.empty()){
        for(auto& x:state.units)if(x.alive()&&x.def().pool==u.def().pool)u.poolCap+=hpTicks(x.def().maxHp);
        u.hp=u.poolCap;
    }
    if(waveModifier>=0)for(auto& h:state.units)if(h.id&&h.hero())applyWaveModifier(h);
    if(!incoming.empty())facts64.push_back("wave_region:"+book().expedition.stall.pools[book().scenes[state.scene].region].region);
    emit(Type::Battle,0,0,state.battle-1,state.battle,0,state.lightBP);
    for(auto& h:state.units)if(h.alive()&&h.hero())for(int id:h.def().entryFx)
        if(h.alive()&&!ended())trigger(book().effects[id],h,h,false,false);
    // Preserve the exact boundary before initiative or automatic opening actions.
    if(arrival) *arrival=state;
    if(state.surprise!=Surprise::None) openingOrder();
    advance();
}
// The campaign supplies the encounter outcome. This does not draw a surprise chance.
// The opening substream only resolves the displacement of the surviving heroes.
void Battle::openingOrder() {
    emit(Type::Surprise,0,0,0,int(state.surprise));
    if(state.surprise!=Surprise::Heroes) return;
    std::array<Unit*,4> before{};
    int n=0;
    for(auto& u:state.units) if(u.alive() && u.hero()) {
        before[u.rank-1]=&u;
        ++n;
    }
    if(n<2) return;
    // Data-limited model: choose one non-identity permutation, with no reroll.
    constexpr int orders[]{1,1,2,6,24};
    int at=1+hidden.rng.pick(Stream::Opening,orders[n]-1);
    int index[]{0,1,2,3};
    while(at-->0) std::next_permutation(index,index+n);
    for(int i=0;i<n;++i) before[index[i]]->rank=i+1;
    for(int i=0;i<n;++i) if(before[i]->rank!=i+1)
        emit(Type::Move,before[i]->id,before[i]->id,i+1,before[i]->rank);
}
void Battle::emit(Type t,int source,int target,int before,int after,int detail,int value,Cause cause) {
    ++hidden.eventCount;
    reactions.push({hidden.eventCount,triggerParent,int(t),triggerHolder?triggerHolder:source,source,
                    triggerHolder?requested:target,t==Type::Intercept?after:target,triggerIid,0,0,0,0,0,hidden.rng.draws});
    if(t==Type::Use && !recording)triggerParent=hidden.eventCount;
    reactions.drain();
    if(!state.clock.uid.empty()) {
        if(t==Type::Round) ++state.clock.rounds;
        if(t==Type::Turn && source>=1 && source<=4) ++state.clock.members[source-1].actions;
        if(target>=1 && target<=4) {
            auto& l=state.clock.members[target-1];
            if(t==Type::Door && cause==Cause::Enter) {++l.door;l.last=hidden.eventCount;}
            if(t==Type::Door && cause==Cause::Leave) {++l.leave;l.last=hidden.eventCount;}
            if((t==Type::Resolve || t==Type::Recover) && !book().expedition.resolve.traits[detail].virtue) {
                if(t==Type::Resolve) ++l.afflicted; else ++l.recovered;
                l.last=hidden.eventCount;
            }
        }
    }
    if(t==Type::Death && target>=1 && target<=4) deathEvents[target-1]=hidden.eventCount;
    if(recording) {
        const int iid=t==Type::Use?(reacting?triggerIid:unit(source)->abilityId(detail)):0;
        journal.push_back({t,hidden.eventCount,source,target,before,after,detail,value,cause,active,iid});
        if(book().reactionAudit && applying)journal.back().rule=applying;
        journal.back().trace={triggerParent,triggerHolder?triggerHolder:source,triggerHolder?requested:target,triggerIid,hidden.rng.draws};
        if(t==Type::Use) triggerParent=hidden.eventCount;
    }
}
Unit* Battle::unit(int id) {
    for(auto& u:state.units) if(u.id==id && id) return &u;
    return nullptr;
}
int Battle::count(bool hero,bool includeCorpse) const {
    int n=0;
    for(auto& u:state.units) n+=u.alive() && u.hero()==hero && (includeCorpse||!u.def().inert);
    return n;
}
void Battle::finish(Status status,Reason reason) {
    if(ended()) return;
    if(!closing && reason==Reason::None){
        closing=true;
        for(auto& h:state.units) if(h.id && h.hero()){
            if(h.alive())forceForm(h,true);
            h.blocks=h.scatter=0;
            std::erase_if(h.layers,[](auto& l){return !l.quest;});
            h.counterTurns=0;h.counterRule=nullptr;
            if(!h.def().onAttack.empty()){
                int keep=0;
                for(int j=0;j<h.size;++j){
                    auto e=h.effects[j];
                    if(e.origin && std::find(h.def().onAttack.begin(),h.def().onAttack.end(),int(e.origin-book().effects.data()))!=h.def().onAttack.end())
                        emit(Type::Expire,h.id,h.id,e.turns,0,int(e.kind),e.amount);
                    else h.effects[keep++]=e;
                }
                h.size=keep;
            }
        }
        closing=false;
        if(ended())return;
    }
    for(auto& u:state.units)if(u.id){u.controlled=u.master=u.prisoner=0;}
    state.status=status; state.reason=reason; state.actor=0;
    emit(reason==Reason::None?Type::End:Type::Error,0,0,0,int(status),int(reason));
}
void Battle::replenish(bool empty){
    if(waveCursor>=incoming.size() || !count(true))return;
    if(empty){
        for(auto& u:state.units)if(u.alive()&&!u.hero()&&u.def().inert){
            emit(Type::Displace,0,u.id,u.rank,0,u.kind);remove(u);
        }
    }
    while(waveCursor<incoming.size()&&(empty||waveVacancies>0)){
        auto& item=*incoming[waveCursor];
        int n=occupied(false);
        if(n+book().units[item.kind].width>4)break;
        joinEnemy(item,0,0,nullptr);
        auto* added=unit(hidden.nextEnemy-1);
        added->lootEligible=true;
        facts64.back()="join:"+std::to_string(added->id)+":"+added->def().key+":eligible";
        facts64.push_back("refill:"+std::to_string(added->id)+":"+std::to_string(n)+":"+std::to_string(added->width()));
        ++waveCursor;if(waveVacancies>0)--waveVacancies;
    }
}
void Battle::decideEnd() {
    for(auto& u:state.units)if(u.alive()&&u.controlled&&(!unit(u.master)||!unit(u.master)->alive()||unit(u.master)->def().inert)){
        facts64.push_back("released_control:"+std::to_string(u.id));u.controlled=u.master=0;
    }
    bool party=false,opposition=false;
    for(const auto& u:state.units) if(u.alive() && !u.def().inert) {
        if(u.hero()) party=true; else if(!u.def().stationary)opposition=true;
        if(party && opposition) return;
    }
    if(party && waveCursor<incoming.size()){
        replenish(true);
        for(auto& u:state.units)if(u.alive()&&!u.hero()&&!u.def().inert&&!u.def().stationary)return;
    }
    finish(party?Status::Won:Status::Lost);
}
int Battle::occupied(bool hero) const {
    int n=0;
    for(const auto& u:state.units) if(u.alive() && u.hero()==hero) n+=u.width();
    return n;
}
void Battle::rank(Unit& who,int to) {
    if(!who.alive()) return;
    const int old=who.rank,width=who.width();
    to=clamp(to,1,occupied(who.hero())-width+1);
    if(old==to) return;
    if(std::any_of(state.units.begin(),state.units.end(),[&](auto& u){return u.alive()&&u.prisoner==who.id;}))return;
    // Move whole neighbours. A rear cell never becomes a second recipient,
    // and crossing either edge of a wide unit cannot split its footprint.
    int next=old;
    for(auto& u:state.units) {
        if(!u.alive() || &u==&who || u.hero()!=who.hero()) continue;
        if(u.rank>old && u.rank<to+width) { next+=u.width(); u.rank-=width; }
        else if(u.rank<old && u.rank+u.width()>to) { next-=u.width(); u.rank+=width; }
    }
    who.rank=next;
    emit(Type::Move,who.id,who.id,old,next);
}
void Battle::release65(Unit& u){
    if(u.prisoner){facts64.push_back("released_capture:"+std::to_string(u.prisoner));u.prisoner=0;}
}
void Battle::linked65(Unit& leader){
    for(auto& x:state.units)if(&x!=&leader&&x.alive()&&x.hero()==leader.hero()&&!x.def().link.empty()&&x.def().link==leader.def().baseClass){
        facts64.push_back("linked_exit:"+std::to_string(leader.id)+":"+std::to_string(x.id)+":"+x.def().key);
        emit(Type::Expire,leader.id,x.id,x.rank,0,-1);remove(x);linked65(x);
    }
}
void Battle::remove(Unit& who) {
    release65(who);
    if(who.guarding || who.guardedBy) detachGuards(who,GuardEnd::Death);
    for(auto& u:state.units)
        if(u.hero()==who.hero() && u.rank>who.rank) u.rank-=who.width();
    who.rank=0; who.size=0; who.lifetime=0; who.hp=0;
}
// Static predicates, shared by live queries and the private inspector.
int Battle::scoped(const Unit& owner,Buff stat,const Ability* skill,const Unit* target,std::vector<Unit::Ledger::Step>* log) const {
    int v=owner.evaluate(stat);
    for(int i=0;i<owner.size;++i){
        auto& e=owner.effects[i]; if(!e.gate || e.gate==6 || e.gate==7 || e.kind!=stat)continue;
        bool ok=e.gate==9?skill&&skill->response:e.gate==10?skill&&skill->native==e.subject:e.gate==8?(target && std::find(target->def().tags.begin(),target->def().tags.end(),e.subject)!=target->def().tags.end()):e.gate==1?skill&&skill->rangeTag=="melee":e.gate==2?skill&&skill->rangeTag=="ranged":
            e.gate==3?target&&target->width()>1:e.gate==4?owner.rank==1:owner.rank>1;
        if(log)log->push_back({e.fieldSource,std::to_string(e.iid),"travel","add",e.amount,v,v+(ok?e.amount:0),ok,e.fieldSource});
        if(ok)v+=e.amount;
    }
    for(int i=0;i<owner.size;++i){
        auto& e=owner.effects[i];if(e.kind!=stat||!e.origin)continue;
        auto& r=*e.origin;
        if((r.condition=="riposte"&&skill&&skill->response) ||
           (r.condition=="actorStatus"&&target&&target->sum(r.subject=="burning"?Buff::Burn:Buff::Mark)))v+=e.amount;
    }
    if(!owner.hasPassives() && book().auras.empty())return v;
    auto collect=[&](const auto& q,const string& iid){
        for(auto& m:q.effects)if(m.stat==stat && !m.gate.empty()){
            auto member=[&](const Unit& x){
                if(!x.id || !x.alive() || x.hero() || x.def().inert)return false;
                auto& tags=x.def().tags;
                return std::find(tags.begin(),tags.end(),m.subject)!=tags.end();
            };
            bool matched=false; int count=-1;
            if(!m.pair.empty() && std::count_if(owner.trinkets.begin(),owner.trinkets.end(),[&](auto& t){return t.item&&t.item->pair==m.pair;})<2)continue;
            if(m.gate=="riposte")matched=skill&&skill->response;
            else if(m.gate=="target_is_burning")matched=target&&target->sum(Buff::Burn);
            else if(m.gate=="any_is_burning")matched=std::any_of(state.units.begin(),state.units.end(),[](auto& t){return t.alive()&&t.sum(Buff::Burn);});
            else if(m.gate=="actor_base_class")matched=target&&target->def().baseClass==m.subject;
            else if(m.gate=="target_in_rank")matched=target&&target->rank==m.need+1;
            else if(m.gate=="attacking_monster_type")matched=target&&member(*target);
            else if(m.gate=="monster_type_count_min" || (m.need&&m.gate=="monsterType")){
                count=0;
                if(!marching)for(auto& x:state.units)if(member(x))++count;
                matched=count>=m.need;
            }else if(m.gate=="monsterType")matched=target && member(*target);
            else if(m.gate=="monsterSize")matched=target && std::to_string(target->width())==m.subject;
            else if(m.gate=="actorStatus")matched=target && ((m.subject=="stunned" && target->sum(Buff::Stun)) || (m.subject=="bleeding" && target->sum(Buff::Bleed)) || (m.subject=="tagged" && target->sum(Buff::Mark)) || (m.subject=="poisoned" && target->sum(Buff::Blight)));
            else if(m.gate=="skill")matched=skill && skill->native==m.subject;
            else if(m.gate=="meleeonly"||m.gate=="rangedonly")matched=skill && !skill->friendly && skill->rangeTag==m.subject;
            else continue;
            int prior=v;
            if(m.inverse)matched=!matched;
            if(matched)v+=m.amount;
            if(log)log->push_back({q.origin.uid,iid,m.gate+" "+m.subject+
                (m.need?" count="+std::to_string(count)+" min="+std::to_string(m.need):""),"add",m.amount,prior,v,matched,m.refs});
        }
    };
    if(owner.hero()&&!book().auras.empty())for(auto& a:state.units)if(a.alive()&&a.def().auraIndex>=0){
        auto& q=book().auras[a.def().auraIndex];collect(q,std::to_string(a.id));
        for(auto& m:q.effects)if(m.stat==stat&&m.gate.empty()&&owner.applies(m)){
            if(log)log->push_back({q.origin.uid,std::to_string(a.id),"living aura","add",m.amount,v,v+m.amount,true,m.refs});
            v+=m.amount;
        }
    }
    if(owner.quirks)for(int i:*owner.quirks)collect(book().expedition.quirks[i],std::to_string(owner.id));
    for(auto& slot:owner.trinkets)if(slot.item)collect(*slot.item,string(slot.uid));
    return v;
}
void Battle::stress(Unit& who,int delta,int source,Cause why,const EffectRule* relief,bool fixedReset) {
    if(!who.hero() || !who.alive() || ended()) return;
    if(delta>0 && why==Cause::Ability && source && unit(source)){
        auto& owner=*unit(source);
        int factor=10000;
        for(auto& item:owner.trinkets)if(item.item)for(auto& mod:item.item->effects)
            if((mod.gate=="outgoing" && activeAbility && mod.subject==activeAbility->native)||
               (mod.gate=="mode_stress" && !activeAbility && &owner==&who && !owner.mode.empty() && owner.mode!=owner.def().initial)){
                int prior=nearest(delta,max(0,factor));factor+=mod.amount;
                emit(Type::SourceMod,source,who.id,prior,nearest(delta,max(0,factor)),item.iid,mod.amount);
            }
        if(factor!=10000)delta=nearest(delta,max(0,factor));
    }
    int old=who.stress;
    if(delta<0 && !fixedReset && why!=Cause::Heart){
        const int base=-delta;
        const int received=who.evaluate(Buff::ReliefReceived);
        const int done=relief?unit(source)->evaluate(Buff::StressHealing):0;
        auto note=[&](const char* result,int after){
            if(recording)reliefLog.push_back({source,who.id,old,after,base,done,received,why,
                relief?relief->origin.uid:"",result});
        };
        if(state.clock.expeditionScope && received && old && !relief && !(who.trait && who.trait->indirectRelief)){
            // Scope 17: preserve base non-skill relief until evidence extends the recipient modifier.
            note("provisional_base_indirect",max(0,old+delta));
        }else if(received && old){
            // Direct healstress only. Add both endpoints before rounding each effect.
            // No evidence for unrelated triggers or a non-positive multiplier.
            if(!relief && !(who.trait && who.trait->indirectRelief)){note("unverified_scope",old);finish(Status::Missing,Reason::ReliefScope);return;}
            const int factor=10000+received+done;
            if(factor<=0){note("unverified_stack",old);finish(Status::Missing,Reason::ReliefOrder);return;}
            delta=-nearest(base,factor);
            const bool fractional=std::int64_t(base)*factor%10000!=0;
            note(!relief?"package_indirect":done?"combined":fractional?"rounded":"exact",max(0,old+delta));
        }else{
            if(relief)delta=-nearest(base,max(0,10000+done));
            note(old?(done?"legacy_outgoing":"base"):"already_zero",max(0,old+delta));
        }
    }
    const auto& ex=book().expedition;
    const auto* exposure=(!marching && ex.enabled)?&ex.exposure[book().scenes[state.scene].exposure]:nullptr;
    const int condition=who.door()&&who.def().altDoor.empty()?params().door_stress:who.scar?params().scar_stress:0;
    int individual=delta>0?scoped(who,Buff::StressReceived,why==Cause::Ability?activeAbility:nullptr,nullptr):0;
    int weather=(marching?(state.localLighting?*state.localLighting:book().lighting).bands[book().lighting.bandFor(marchLight)]:environment()).stressDamage, incoming=0, gap=0, difficulty=0, adjustment=0, minimum=0;
    if(marching)minimum=ex.stressFloor;
    if(exposure && delta>0) {
        const auto& model=*exposure;
        incoming=model.incoming;
        if(model.fieldIndependent) weather=0;
        minimum=ex.stressFloor;
        // Monster attacks and criticals have paired observations. A separate opt-in
        // hypothesis for barks is limited to the two observed farm conditions.
        const Unit* from=source?unit(source):nullptr;
        if((from && !from->hero() && (why==Cause::Ability || why==Cause::Crit || why==Cause::FriendCrit)) ||
            // Periodic stress is validated as monster-origin only. Its source may
            // already have left the formation, or the old slot may have a new id.
            (why==Cause::Horror && book().horrorDifficulty) ||
            (why==Cause::Bark && model.observedBarks)) {
            gap=who.effectiveGap;
            difficulty=ex.stressByGap[gap];
            adjustment=model.residual;
        }
    }
    // Only during the door-entry pressure event. Two matched Miller trials
    // distinguish this candidate from both additive and split rounding.
    // Attack pressure on a hero already at Death's Door is a separate case.
    const bool entry=exposure && why==Cause::Door && who.door() && exposure->observedDoor;
    const int shared=entry?max(incoming,condition):incoming+condition;
    if(delta>0 && who.quirks && (marching?outsideHall:state.scene>=0 && book().scenes[state.scene].encounter=="hall")){
        for(auto index:*who.quirks){
            const auto& q=ex.quirks[index];
            individual+=q.inHall+(backing?q.backing:0);
        }
    }
    const int scale=max(minimum,10000+weather+individual+shared);
    // Multiply first. Rounding the incoming or outgoing terms separately changes observed values.
    const int change=delta>0?int((std::int64_t(delta)*(10000+difficulty+adjustment)*scale+50000000)/100000000):delta;
    who.stress=max(0,old+change);
    if(ex.resolve.enabled) who.stress=min(who.stress,who.trait?ex.resolve.heart:ex.resolve.threshold);
    const bool report=old!=who.stress || why==Cause::Horror;
    if(report) emit(Type::Stress,source,who.id,old,who.stress,0,0,why);
    if(recording && ex.enabled && delta>0)
        stressLog.push_back({report?hidden.eventCount:0,source,who.id,old,who.stress,delta,why,
                             gap,difficulty,adjustment,weather,incoming,individual,condition,scale});
    if(ex.resolve.enabled) {
        if(who.def().stressLimit>=0)who.hp=min(who.hp,who.maxHp());
        if(who.stress>=(who.trait?ex.resolve.heart:ex.resolve.threshold) ||
           (who.trait && !who.trait->virtue && who.stress<=ex.resolve.deactivate)) scheduleCheck(who);
        return;
    }
    if(who.stress>=params().stress_stop) finish(Status::Missing,Reason::StressLimit);
}
void Battle::suffer(Unit& target,int amount,int source,bool crit,bool dot,Cause why) {
    if(amount>0&&target.blocks>0&&why!=Cause::Heart&&why!=Cause::Trait){
        --target.blocks;amount=0;why=Cause::Absorbed;
    }
    int old=target.hp;
    const int lost=why==Cause::Heart?amount:hpTicks(amount);
    target.hp=max(0,old-lost);
    if(!target.hero() && lost>0 && source>0 && source<=4)damage64=target.def().baseClass;
    if(!target.def().pool.empty())sync64(target);
    const bool directLoss=why==Cause::Trait || why==Cause::Heart;
    emit(dot?Type::Dot:directLoss?Type::HpLoss:Type::Damage,source,target.id,old,target.hp,(directLoss||(!dot && source==0))?lost:amount,0,why);
    if(target.hp>0) return;
    // A prevented strike is still a hit. Its on-hit effects are resolved by use().
    // An intrinsically zero attack is a different, unconfirmed case.
    if(!dot && !amount && target.hero() && !old) {
        if(why==Cause::Absorbed) return;
        finish(Status::Missing,Reason::ZeroAtDoor);
        return;
    }
    if(target.hero()) {
        if(old>0) {
            bool repeat=target.scar;
            const auto& expedition=book().expedition;
            if(!marching && expedition.enabled && expedition.exposure[book().scenes[state.scene].exposure].observedDoor) {
                // Re-entry in a later round incurred full pressure in three
                // observations. The within-round rule remains a hypothesis.
                const int bit=1<<(target.id-1);
                repeat=(hidden.doorEntries & bit)!=0;
                hidden.doorEntries|=bit;
            }
            if(book().expedition.resolve.enabled) {
                // Entry replaces the prior recovery modifiers before self stress.
                target.heartRecovery=false;
                target.scar=false;
            }
            emit(Type::Door,source,target.id,0,1,0,0,Cause::Enter);
            if(target.def().altDoor.empty()||target.doorRound!=state.round){
                target.doorRound=state.round;
                for(int k:target.def().doorFx){
                    auto& e=book().effects[k];if(!e.party)trigger(e,target,target,false,false);
                    else for(auto& ally:state.units)if(ally.hero()&&ally.alive()&&ally.id!=target.id)trigger(e,target,ally,false,false);
                }
            }
            if(hidden.rng.odds(Stress,repeat?params().door_self_odds_repeat:params().door_self_odds))
                stress(target,repeat?params().door_self_repeat:params().door_self,source,Cause::Door);
            for(auto& f:state.units)
                if(!ended() && f.hero() && f.alive() && f.id!=target.id && hidden.rng.odds(Stress,repeat?params().door_companion_odds_repeat:params().door_companion_odds))
                    stress(f,repeat?params().door_companion_repeat:params().door_companion,target.id,Cause::Door);
            return;
        }
        if(hidden.rng.odds(Death,target.survival())) {
            emit(Type::Door,source,target.id,1,1,target.survival(),0,Cause::Saved);
            return;
        }
        loseHero(target,source);
        return;
    }
    if(target.def().baseClass=="drowned_anchored")for(auto& captain:state.units)if(captain.alive()&&captain.def().baseClass=="drowned_captain"){
        int kept=0;for(int i=0;i<captain.size;++i)if(captain.effects[i].source!=target.id)captain.effects[kept++]=captain.effects[i];
        captain.size=kept;
    }
    if(target.def().baseClass=="brigand_barrel")for(auto& sap:state.units)if(sap.alive()&&sap.def().baseClass=="brigand_sapper")sap.marks=0;
    if(!target.def().deathChoices.empty()){
        int total=0;for(auto [k,w]:target.def().deathChoices)total+=w;
        int draw=hidden.rng.pick(Effects,total);
        for(auto [k,w]:target.def().deathChoices)if((draw-=w)<0){transform(target,k,0,true);return;}
    }
    if(!target.def().onHeroKill.empty()&&source>0&&source<=4)
        for(int index:target.def().onHeroKill)trigger(book().effects.at(index),target,*unit(source),false,false);
    if(target.def().phase>=0){
       for(auto& h:target.def().triggers)if(h.type=="death"){
           int k=target.def().localNames.at(h.skill);
           auto previous=active;active=k;
           use(target,{version,state.id,state.seq,target.id,k,target.id,target.abilityId(k)});
           active=previous;return;
       }
       transform(target,target.def().phase,target.hp,true);return;
    }
    if(target.prisoner && target.def().empty>=0 && (target.def().freeOnDeath||target.def().baseClass=="cauldron_full")){
       transform(target,target.def().empty,0,true);return;
    }
    if(target.alive()&&!target.def().inert)
        facts64.push_back(string(target.lootEligible?"loot:":"excluded:")+target.def().key+":"+std::to_string(target.id));
    if(target.def().deathAmount){
        const auto& killed=target.def();emit(Type::Death,source,target.id,target.rank,0,0);linked65(target);remove(target);
        for(auto& link:state.units)if(link.alive()&&link.def().baseClass==killed.deathBase)
            suffer(link,killed.deathAmount,source,false,false,Cause::Ability);
        return;
    }
    if(!target.alive())return;
    bool wasCorpse=target.def().inert;
    if(!wasCorpse && target.lootEligible && waveCursor<incoming.size())++waveVacancies;
    if(!wasCorpse&&target.def().special){
        facts64.push_back("death:"+target.def().key+":"+std::to_string(target.id)+":"+std::to_string(source));
        if(target.def().baseClass=="nest")facts64.push_back("nest_destroyed");
        if(target.def().baseClass=="crow")facts64.push_back("trinket_recovery_check");
    }
    emit(Type::Death,source,target.id,target.rank,0,wasCorpse?1:0);
    if(!wasCorpse)linked65(target);
    if(!wasCorpse && !dot && !crit && target.def().replacement>=0 && count(false)>1) {
        if(target.guarding || target.guardedBy) detachGuards(target,GuardEnd::Death);
        target.formerKind=target.kind;
        target.kind=target.def().replacement;
        target.kit=nullptr;
        target.size=0;
        target.lifetime=target.def().lifetime;
        target.hp=hpTicks(target.def().maxHp);
        emit(Type::Corpse,source,target.id,0,target.hp);
    } else remove(target);
    if(!wasCorpse && !dot && source && hidden.rng.odds(Stress,params().kill_odds)) {
        if(auto* killer=unit(source)) stress(*killer,-params().kill_relief,source,Cause::Kill);
    }
}
void Battle::apply(Unit& target,int source,Buff kind,int power,int turns,bool removeAfterBattle,bool criticalSelf,const EffectRule* rule,const EffectRule* origin,bool requiresGuarded) {
    if(ended() && !state.clock.closed) return;
    if(kind==Buff::Mark && target.sum(Buff::Untaggable)>0)return;
    if(kind==Buff::Stun && target.sum(kind)) return; // a pending turn can only be skipped once
    // Only holder-turn effects applied as part of a cast pay this turn.
    // This covers choosing oneself as an ally, but not spawn or recovery.
    const bool ownAction=active>=0 && source==target.id && turns>0 &&
                         !atTurnOpen(kind) && kind!=Buff::Stun && kind!=Buff::Recovery;
    Effect next{kind,++hidden.serial,source,power,turns,removeAfterBattle,ownAction && params().tick_self_on_cast,rule,origin,requiresGuarded};
    if(origin&&active>=0){
        const auto& ids=book().skills.at(active).effects;
        next.fromSkill=std::any_of(ids.begin(),ids.end(),[&](int id){return &book().effects[id]==origin;});
    }
    if(target.effects.size()==size_t(target.size)) target.effects.push_back(next);
    else target.effects[target.size]=next;
    ++target.size;
    emit(Type::Status,source,target.id,0,turns,int(kind),power);
    if(recording) journal.back().rule=rule?rule:origin;
    // Private cohort attribution only. The public event schema is unchanged.
    if(recording && criticalSelf) journal.back().iid=next.iid;
    if(recording && kind==Buff::Horror) {
        journal.back().iid=next.iid;
        journal.back().rule=origin;
    }
    if(kind==Buff::Stun && target.guarding && book().stunBreaksGuard)
        detachGuards(target,GuardEnd::Stunned,true,false);
}
void Battle::cure(Unit& target,int source) {
    const int old=target.size;
    int keep=0;
    for(int i=0;i<old;++i)
        if(!dotKind(target.effects[i].kind)) target.effects[keep++]=target.effects[i];
    target.size=keep;
    emit(Type::Cure,source,target.id,old-keep,0);
}
bool Battle::heal(Unit& target,Unit& actor,int base,bool allowCrit,Cause why,bool group) {
    const bool onDoor=target.door();
    const bool rolled=allowCrit && hidden.rng.odds(Heal,group?params().group_heal_crit_bp:params().single_heal_crit_bp);
    // Direct hero skills only. June 2018 notes cap the SUM of outgoing and
    // incoming bonuses. Pre-critical ceiling is a candidate from probe 43153.
    const int scale=clamp(10000+actor.sum(Buff::Healing)+target.sum(Buff::HealingReceived),
                          params().heal_min_bp,params().heal_max_bp);
    const int ordinary=up(base,scale);
    // Keep our random-stream schedule. A zero heal cannot give critical
    // relief or a critical duration to another effect on the same target.
    const bool crit=rolled && ordinary>0;
    int amount=ordinary*(crit?2:1);
    int old=target.hp;
    target.hp=int(min<long long>(target.maxHp(),old+1LL*hpTicks(amount)));
    if(!target.def().pool.empty())sync64(target);
    emit(Type::Heal,actor.id,target.id,old,target.hp,amount,crit,why);
    if(recording&&book().reactionAudit)journal.back().audit={base,scale,ordinary,-1,group?params().group_heal_crit_bp:params().single_heal_crit_bp,allowCrit};
    if(onDoor && target.hp>0) {
        if(target.heartInjury) {
            target.heartRecovery=true;
            target.heartInjury=false;
        } else target.scar=target.def().altDoor.empty();
        emit(Type::Door,actor.id,target.id,1,0,target.heartRecovery?1:0,0,Cause::Leave);
    }
    if(crit) stress(target,-params().crit_heal_relief,actor.id,Cause::CritHeal);
    return crit;
}
void Battle::shuffleOne(Unit& dest){
        // Draw another insertion point in entity order. Every one-cell
        // formation retains its previous roll domain and ordering.
        const int seats=count(dest.hero(),true);
        if(seats>1) {
            int pick=hidden.rng.pick(Effects,seats-1),front=1;
            for(int pos=1;pos<=4 && pick>=0;++pos) {
                for(const auto& u:state.units) if(u.rank==pos && u.hero()==dest.hero() && &u!=&dest) {
                    if(front!=dest.rank && pick--==0) break;
                    front+=u.width();
                }
            }
            rank(dest,front);
        }
 }
void Battle::advanceTimed(Unit& host){
    auto prior=std::move(host.timed);host.timed.clear();
    for(auto dot:prior){
        if(!host.alive()||ended())break;
        const auto& step=dot.def->steps.at(dot.index);
        bool done=hidden.rng.odds(Effects,step.chance);
        facts64.push_back(string(done?"complete:":"advance:")+dot.def->dotId+":"+std::to_string(dot.index));
        for(auto& name:done?step.finish:step.advance){
            auto& all=book().effects;
            auto it=std::find_if(all.begin(),all.end(),[&](auto& e){return e.key==name;});
            if(it==all.end())throw std::logic_error("missing timed effect "+name);
            Unit* source=unit(dot.source);if(!source)source=&host;
            if(it->oppositeGroup){
                for(auto& v:state.units)if(v.alive()&&v.hero()!=host.hero())trigger(*it,*source,v,false,false);
            }else if(host.alive())trigger(*it,*source,host,false,false);
        }
        if(!done&&host.alive()){++dot.index;host.timed.push_back(dot);}
    }
}
void Battle::pulse(Unit& actor,bool field) {
    if(!field&&actor.sum(Buff::ShuffleTick))shuffleOne(actor);
    // Only a lethal hallway crossing combines the types for door resolution.
    // Keep existing per-type diagnostics for nonlethal crossings and battle ticks.
    if(field){
        int bleed=0,blight=0;
        for(int i=0;i<actor.size;++i){
            auto& layer=actor.effects[i];
            if(layer.kind==Buff::Bleed) bleed+=layer.amount;
            if(layer.kind==Buff::Blight) blight+=layer.amount;
        }
        if(bleed && blight && 1LL*(bleed+blight)*HP_SCALE>=actor.hp){
            for(int i=0;i<actor.size;++i) if(dotKind(actor.effects[i].kind)) --actor.effects[i].turns;
            suffer(actor,bleed+blight,0,false,true,Cause::Normal);
            return;
        }
    }
    for(auto kind:{Buff::Bleed,Buff::Blight,Buff::Burn}) {
        int source=0,amount=0;
        for(int i=0;i<actor.size;++i) {
            auto& e=actor.effects[i];
            if(e.kind==kind) { source=e.source; amount+=e.amount; --e.turns;
                if(kind==Buff::Burn&&actor.sum(Buff::Decay))e.amount=max(1,up(e.amount,10000-actor.sum(Buff::Decay)));
            }
        }
        if(amount) suffer(actor,amount,source,false,true,kind==Buff::Bleed?Cause::Bleed:kind==Buff::Burn?Cause::Normal:Cause::Blight);
        if(!actor.alive() || (!field && ended())) return;
    }
}
void Battle::upkeep(Unit& actor) {
    if(!actor.hero())for(auto& f:hidden.lanes)if(f.left && actor.intersects(1<<(f.rank-1)))
        apply(actor,f.source,Buff::Burn,f.power,3);
    pulse(actor,false);
    if(actor.alive()&&!ended()&&actor.sum(Buff::Hot)>0)heal(actor,actor,actor.sum(Buff::Hot),false,Cause::Normal);
    if(!actor.alive() || ended()) return;
    // Independent layers tick once on their holder. Do not create a damage
    // packet, use the Death's Door damage roll, or reuse the bleed cure path.
    // Threshold checks run after upkeep with the existing stress queue.
    if(actor.hero() && book().format>=14) for(int i=0;i<actor.size;++i) {
        auto& layer=actor.effects[i];
        if(layer.kind!=Buff::Horror) continue;
        assert(layer.turns>0 && layer.origin);
        --layer.turns;
        stress(actor,layer.amount,layer.source,Cause::Horror);
        if(recording) {
            auto& e=journal.back();
            e.rule=layer.origin; e.iid=layer.iid; e.detail=layer.turns; e.value=layer.amount;
        }
        if(ended() || !actor.alive()) return;
    }
    expire(actor,-1);
}
bool Battle::skipStunned(Unit& actor) {
    if(!actor.sum(Buff::Stun)) return false;
    // DOT upkeep already ran. In the captured turn, recovery appears with
    // duration 2, falls to 1 as the skip ends, and expires after a normal turn.
    emit(Type::Skip,actor.id,actor.id,actor.rank,actor.rank,1);
    int kept=0,layers=1;
    for(int i=0;i<actor.size;++i) {
        auto e=actor.effects[i];
        if(e.kind==Buff::Stun) {
            emit(Type::Expire,e.source,actor.id,1,0,int(e.kind));
            continue;
        }
        if(e.kind==Buff::Recovery) ++layers;
        actor.effects[kept++]=e;
    }
    actor.size=kept;
    // The second observed skip created two fresh instances; the prior one expired.
    for(int i=0;i<layers;++i) apply(actor,actor.id,Buff::Recovery,params().stun_recovery_bp,params().stun_recovery_turns);
    expire(actor,hidden.serial);
    return true;
}
void Battle::expire(Unit& actor,int existed) {
    std::erase_if(actor.layers,[&](auto& x){return !x.quest && existed>=x.iid && --x.turns<=0;});
    if(actor.counterTurns>0 && actor.counterSerial<=existed && !--actor.counterTurns){
        actor.counterRule=nullptr;emit(Type::Counter,actor.id,actor.id,1,0);
    }
    if(actor.guardedBy && actor.guardIid<=existed) {
        if(actor.guardTurns==1) releaseGuard(actor,GuardEnd::Expired);
        else --actor.guardTurns;
    }
    int n=0;
    for(int i=0;i<actor.size;++i) {
        auto e=actor.effects[i];
        if(e.pace!=Pace::Holder || e.turns==-1) { actor.effects[n++]=e; continue; }
        if(!atTurnOpen(e.kind) && existed>=0 && (e.iid<=existed || e.tickNow)) {
            --e.turns;
            e.tickNow=false;
        }
        if(e.turns>0) actor.effects[n++]=e;
        else {
            emit(Type::Expire,e.source,actor.id,1,0,int(e.kind),e.amount);
            if(recording) {
                journal.back().rule=book().reactionAudit||e.kind==Buff::Horror?e.origin:e.rule;
                if(e.kind==Buff::Horror) journal.back().iid=e.iid;
            }
        }
    }
    actor.size=n;
}
void Battle::critEffects(Unit& actor,Unit& target) {
    if(actor.hero()) {
        stress(actor,-params().crit_relief,actor.id,Cause::Crit);
        for(auto& u:state.units) if(u.hero() && u.alive() && u.id!=actor.id && hidden.rng.odds(Stress,params().relief_odds))
            stress(u,-params().friend_relief,actor.id,Cause::FriendCrit);
        if(ended()) return;
        for(int index:actor.def().critical) trigger(book().effects[index],actor,target,true,!target.alive());
    } else {
        stress(target,params().crit_stress,actor.id,Cause::Crit);
        for(auto& u:state.units) if(!ended() && u.hero() && u.alive() && u.id!=target.id && hidden.rng.odds(Stress,params().stress_odds))
            stress(u,params().friend_stress,actor.id,Cause::FriendCrit);
    }
}
bool Battle::matches(const EffectRule& e,const Unit& target) const {
    if(e.width&&e.width!=target.width())return false;
    const auto& tags=target.def().tags;
    if(!e.tag.empty() && std::find(tags.begin(),tags.end(),e.tag)==tags.end()) return false;
    if(e.status=="infected")return std::any_of(std::begin(target.disease),std::begin(target.disease)+target.diseaseCount,[](auto* d){return d->key.starts_with("disease_vampire_");});
    if(e.status=="burning")return target.sum(Buff::Burn)!=0;
    if(e.status=="tagged") return target.sum(Buff::Mark)!=0;
    if(e.status=="bleeding") return target.sum(Buff::Bleed)!=0;
    if(e.status=="poisoned") return target.sum(Buff::Blight)!=0;
    if(e.status=="stunned") return target.sum(Buff::Stun)!=0;
    return true;
}
void Battle::gearEvent(const string& name,Unit& actor,Unit& target,bool hit,bool crit,bool killed){
    for(auto& slot:actor.trinkets)if(slot.item){
        auto& item=*slot.item;auto hook=item.hooks.find(name);if(hook==item.hooks.end())continue;
        bool used=false;
        for(int id:hook->second){
            auto& e=book().effects[id];
            if((e.when==Trigger::Hit&&!hit)||(e.when==Trigger::Miss&&hit))continue;
            if(e.inventory)continue;
            if(e.expend){if(item.charges>=0&&slot.spent>=item.charges)continue;used=true;}
            if(e.party||e.opponents){
                for(auto& t:state.units)if(t.alive()&&!t.def().inert&&t.hero()!=e.opponents&&(e.include||t.id!=actor.id))
                    trigger(e,actor,t,crit,false);
            }else trigger(e,actor,target,crit,killed);
        }
        if(used&&!std::any_of(actor.trinkets.begin(),actor.trinkets.end(),[&](auto& z){return &z!=&slot&&z.item&&z.item->protect;}))++slot.spent;
    }
}
void Battle::trigger(const EffectRule& e,Unit& actor,Unit& t,bool crit,bool victimDied) {
    struct Attribution {const EffectRule*& now;const EffectRule* old;~Attribution(){now=old;}} attr{applying,applying};
    applying=&e;
    if(ended()) return;
    if(e.kill&&!victimDied)return;
    if(e.excludeRank && t.rank!=e.excludeRank)return;
    if(e.op==Op::Light) {
        // A field effect belongs to the cast. It is not a status on a living
        // recipient. It remains eligible on a killing hit or a resisted stun.
        const int old=state.lightBP;
        state.lightBP=clamp(old+e.amount,0,10000);
        state.lightBand=book().lighting.bandFor(state.lightBP);
        for(auto& u:state.units) if(u.id && u.hasPassives()) u.syncPassives(state.lightBP);
        emit(Type::Light,actor.id,0,old,state.lightBP,e.amount,int(&e-book().effects.data()),Cause::Ability);
        return;
    }
    if(e.op==Op::ClearCorpses) {
        // Removal applies to the target side, including a corpse just created by this hit.
        for(auto& u:state.units) if(u.alive() && u.hero()!=actor.hero() && u.def().inert) {
            emit(Type::Death,actor.id,u.id,u.rank,0,1);
            remove(u);
        }
        return;
    }
    Unit& dest=e.self?actor:t;
    if(ended() || !dest.alive() || (!e.self && victimDied && !e.afterDeath)) return;
    if(e.op==Op::Cure && e.self && e.once && actor.id==t.id && !dest.sum(Buff::Bleed) && !dest.sum(Buff::Blight)) return;
    // Independent on-hit statuses bypass only the primary part's resistance.
    // Trigger, death and recipient checks above are shared. No extra random draw.
    if(!e.wave.empty()){wave64(e,actor);return;}
    if(e.op==Op::Summon){
        if(!e.corpseAction.empty()){
            Unit* body=nullptr;
            for(auto& u:state.units)if(u.alive()&&!u.hero()&&u.def().inert&&u.formerKind>=0&&(!body||u.rank<body->rank))body=&u;
            if(!body)return;
            int seat=body->rank;
            Spawn s{};
            if(e.corpseAction=="revive"){
                s.kind=body->formerKind;
                s.kit=book().units[s.kind].defaultKit;s.hp=hpTicks(book().units[s.kind].maxHp);
            }else s=book().summons.at(e.summonIndex);
            if(occupied(false)-body->width()+book().units[s.kind].width>4)return;
            emit(Type::Expire,actor.id,body->id,body->rank,0,-1);
            remove(*body);joinEnemy(s,actor.id,0,&e,seat);return;
        }
        int idx=e.summonIndex;
        if(e.poolWeight){
            int ticket=hidden.rng.pick(Effects,e.poolWeight);
            for(auto& x:e.candidates)if((ticket-=x.weight)<0){idx=x.index;break;}
        }
        const auto& entry=book().summons.at(idx);
        if(e.spawnRank>1){
            bool valid=e.spawnRank==occupied(false)+1;
            for(auto& u:state.units)if(u.alive()&&!u.hero()&&u.rank==e.spawnRank)valid=true;
            if(!valid || occupied(false)+book().units[entry.kind].width*e.summonCount>4){
                emit(Type::Reinforce,actor.id,0,0,0,entry.kind,0,Cause::Ability);
                if(recording)journal.back().rule=&e;
                return;
            }
        }
        if(!makeSpace(book().units[entry.kind].width*e.summonCount,actor.id,e.frontVacancy)){
            emit(Type::Reinforce,actor.id,0,0,0,entry.kind,0,Cause::Ability);
            if(recording)journal.back().rule=&e;
            return;
        }
        for(int i=0;i<e.summonCount;++i)joinEnemy(entry,actor.id,0,&e);
        return;
    }
    if(e.op==Op::Disease) { infect(actor,dest,e); return; }
    for(const auto& part:e.unresisted) apply(dest,actor.id,part.buff,part.amount,e.turns,e.removeAfterBattle,false,nullptr,&e);
    int chance=e.chance;
    if(e.resist!=Resist::None && crit) chance+=params().effect_bonus;
    if(e.resist==Resist::Blight) chance+=actor.sum(Buff::PoisonChance);
    if(e.resist==Resist::Stun) chance+=actor.sum(Buff::StunChance);
    if(e.resist==Resist::Move) chance+=actor.sum(Buff::MoveChance);
    if(e.resist==Resist::Debuff) chance+=actor.sum(Buff::DebuffChance);
    if(e.resist==Resist::Bleed) chance+=actor.sum(Buff::BleedChance);
    const int resist=resistance(dest,e.resist);
    chance-=resist;
    const bool periodic=e.op==Op::Apply && e.buff==Buff::Horror;
    // Exactly the odds() draw domain. Certain effects never advance the stream.
    const int roll=chance>0 && chance<10000?hidden.rng.pick(Effects,10000):-1;
    const bool applied=chance>=10000 || (roll>=0 && roll<chance);
    if(recording && book().format>=15 && e.op==Op::Apply &&
            (e.resist==Resist::Debuff || e.resist==Resist::Bleed)) {
        statusLog.push_back({hidden.eventCount+1,actor.id,dest.id,&e,
                             chance+resist-e.chance,resist,chance,roll,applied});
    }
    if(!applied) {
        int detail=(e.op==Op::Shift || e.op==Op::Shuffle)?-1:e.op==Op::Stress?-2:e.op==Op::Apply?int(e.buff):-3;
        emit(Type::Resist,actor.id,dest.id,0,0,detail,e.amount);
        if(periodic && recording) { journal.back().rule=&e; journal.back().effectRoll=roll; }
        return;
    }
    if(!e.fn.empty()){special64(e,actor,dest);return;}
    switch(e.op) {
    case Op::Fraction:heal(dest,actor,max(1,hpEvent(dest.maxHp(),e.amount)),false,Cause::Normal);break;
    case Op::Transfer:case Op::Unmark:{
        if(&actor==&dest&&e.op==Op::Transfer)break;
        int n=0;
        for(int i=0;i<dest.size;++i){auto x=dest.effects[i];
            if(x.kind!=(e.op==Op::Transfer?e.buff:Buff::Mark))dest.effects[n++]=x;
            else if(e.op==Op::Transfer)apply(actor,x.source,x.kind,x.amount,x.turns,x.removeAfterBattle,false,x.rule,x.origin);
        }dest.size=n;break;}
    case Op::Unguard:detachGuards(dest,GuardEnd::Cleared,false,true);break;
    case Op::FireLane:hidden.lanes.push_back({dest.rank,e.amount,e.turns,actor.id});break;
    case Op::Initiative:dest.extra=1;break;
    case Op::Hurt:suffer(dest,e.amount,actor.id,false,false,Cause::Ability);break;
    case Op::Aim:break;
    case Op::Disorder:rank(dest,1+hidden.rng.pick(Effects,4));break;
    case Op::Reward:
        {
            int pick=hidden.rng.pick(Effects,e.totalWeight);
            dest.rewards.push_back({e.reward,int(std::upper_bound(e.weights.begin(),e.weights.end(),pick)-e.weights.begin()),pick});
        }
        emit(Type::Passive,actor.id,dest.id,0,1);
        if(recording)journal.back().rule=&e;
        break;
    case Op::Sacrifice:
        emit(Type::Death,dest.id,dest.id,dest.rank,0,0);remove(dest);break;
    case Op::Shield:case Op::Block:
        emit(Type::Passive,actor.id,dest.id,dest.blocks,dest.blocks+e.amount);
        if(recording)journal.back().rule=&e;
        dest.blocks+=e.amount;break;
    case Op::Layers:{
        const int before=int(dest.layers.size());
        for(auto& x:e.layers){
            if(!x.clear.empty())std::erase_if(dest.layers,[&](auto& z){return std::find(x.clear.begin(),x.clear.end(),z.def->key)!=x.clear.end();});
            if(x.weight||x.mitigation)dest.layers.push_back({&x,++hidden.serial,e.turns,e.quest});
        }
        emit(Type::Passive,actor.id,dest.id,before,int(dest.layers.size()));
        if(recording)journal.back().rule=&e;
        break;
    }
    case Op::Scatter:
        dest.scatter=e.turns;dest.scatterId=++hidden.serial;
        emit(Type::Passive,actor.id,dest.id,0,e.turns);
        if(recording)journal.back().rule=&e;
        break;
    case Op::Restore:{
        int keep=0;
        for(int i=0;i<dest.size;++i){
            auto x=dest.effects[i];
            if(x.kind==Buff::Stun||x.kind==Buff::Mark)emit(Type::Expire,actor.id,dest.id,x.turns,0,int(x.kind),x.amount);
            else dest.effects[keep++]=x;
        }
        dest.size=keep;break;
    }
    case Op::Mode:{
        int before=dest.mode!=dest.def().initial;dest.mode=e.mode;
        emit(Type::Form,actor.id,dest.id,before,dest.mode!=dest.def().initial);
        if(recording)journal.back().rule=&e;
        break;
    }
    case Op::Counter:{
        if(dest.def().counter<0 && dest.def().configuredSpawn)break;
        if(dest.def().counter<0)throw std::logic_error("missing counter definition");
        int old=dest.counterTurns;dest.counterTurns=e.turns;dest.counterRule=&e;dest.counterSerial=++hidden.serial;
        emit(Type::Counter,actor.id,dest.id,old,e.turns,e.amount,e.bonus);
        if(recording)journal.back().rule=&e;
        break;
    }
    case Op::Heal: heal(dest,actor,e.amount,true,e.self?Cause::SelfHeal:Cause::Normal); break;
    case Op::Cure: if(!e.burnOnly)cure(dest,actor.id); break;
    case Op::ClearGuard: detachGuards(dest,GuardEnd::Cleared,e.clearGuarding,e.clearGuarded); break;
    case Op::Guard:
        if(dest.sum(Buff::GuardBlock)||actor.sum(Buff::GuardBlock))break;
        if(e.reverse) establishGuard(dest,actor,e);
        else establishGuard(actor,dest,e);
        break;
    case Op::Reveal: {
        int keep=0;
        for(int i=0;i<dest.size;++i) {
            auto item=dest.effects[i];
            if(item.kind==Buff::Stealth) emit(Type::Expire,actor.id,dest.id,item.turns,0,int(item.kind),1);
            else dest.effects[keep++]=item;
        }
        dest.size=keep;
        break;
    }
    case Op::Shuffle: {
        if(e.partyShuffle){
            std::vector<Unit*> order;
            for(auto& u:state.units)if(u.alive()&&u.hero()==dest.hero())order.push_back(&u);
            for(int i=int(order.size());i>1;--i)std::swap(order[i-1],order[hidden.rng.pick(Effects,i)]);
            int seat=1;
            for(auto* u:order){int prior=u->rank;u->rank=seat;seat+=u->width();
                emit(Type::Move,actor.id,u->id,prior,u->rank);}
            break;
        }
        shuffleOne(dest);
        break;
    }
    case Op::Shift: rank(dest,dest.rank+e.amount); break;
    case Op::Stress: {
        stress(dest,e.amount,actor.id,Cause::Ability,e.amount<0?&e:nullptr);
        break;
    }
    case Op::Apply: {
        if(e.cleanse) cure(dest,actor.id);
        int turns=e.battleLong?-1:crit && dotKind(e.buff)?up(e.turns,params().crit_dot_duration_bp):e.turns;
        // Keep the diagnostic cohort's critical-only attribution separate from timing.
        const bool criticalSelf=e.when==Trigger::Critical && e.self && !e.battleLong;
        const auto* rule=e.annotated()?&e:nullptr;
        int amount=e.amount;
        if(e.buff==Buff::Burn)amount=max(1,up(amount,10000+scoped(actor,Buff::FirePower,activeAbility,&dest)));
        if(e.buff==Buff::Blight)turns=max(1,up(turns,10000+actor.sum(Buff::PoisonDuration)));
        if(e.buff==Buff::Hot)turns=max(1,up(turns,10000+dest.sum(Buff::HotLength)));
        bool low=e.condition=="hpbelow";
        apply(dest,actor.id,e.buff,amount,low?-1:turns,low||e.removeAfterBattle,criticalSelf,rule,&e);
        if(e.buff==Buff::Burn&&actor.sum(Buff::Wildfire)>0&&activeAbility&&!activeAbility->group)
            for(auto& adj:state.units)if(adj.alive()&&adj.hero()==dest.hero()&&(&adj!=&dest)&&(adj.rank+adj.width()==dest.rank||adj.rank==dest.rank+dest.width()))
                apply(adj,actor.id,Buff::Burn,amount,turns,false,false,nullptr,&e);
        if(periodic && recording) journal.back().effectRoll=roll;
        for(auto& part:e.secondary)
            apply(dest,actor.id,part.buff,part.amount,turns,e.removeAfterBattle,criticalSelf,part.guarded?&e:rule,&e,part.guarded);
        break;
    }
    case Op::Summon: case Op::Disease: case Op::Light: case Op::ClearCorpses: case Op::Modifier: break; // Handled before individual effects.
    }
}
void Battle::strike(Unit& a,const Ability& s,Unit& t,bool crit,int skillDamage) {
    int low=a.hero()?a.baseLow():s.low, high=a.hero()?a.baseHigh():s.high;
    int base=crit?high:low+hidden.rng.pick(Damage,high-low+1);
    int bonus=scoped(a,Buff::Damage,&s,&t);
    if(a.hero())for(auto& other:state.units)if(other.alive()&&other.def().aura){
        bonus+=other.def().aura;emit(Type::SourceMod,other.id,a.id,0,1,other.id,other.def().aura);
    }
    if(!a.hero()){
        bonus+=environment().monsterDamage;
        for(auto& u:state.units)if(u.alive()&&!u.hero()&&!u.def().inert&&u.id!=a.id&&u.def().peerDamage){
            bonus+=u.def().peerDamage;emit(Type::SourceMod,u.id,a.id,0,1,u.id,u.def().peerDamage);
        }
    }
    if(skillDamage || a.size || a.trait || a.heartRecovery || a.diseaseCount || a.hasPassives()) {
        bonus+=skillDamage;
        if(t.sum(Buff::Mark)) bonus+=a.sum(Buff::DamageMarked);
        if(t.sum(Buff::Bleed)) bonus+=a.sum(Buff::DamageBleeding);
        if(t.sum(Buff::Blight)) bonus+=a.sum(Buff::DamageBlighted);
        if(t.sum(Buff::Stun)) bonus+=a.sum(Buff::DamageStunned);
    }
    const auto startChecks=checks.size();
    for(int i:s.effects) {
        auto& e=book().effects[i];
        if(e.when!=Trigger::BeforeDamage) continue;
        bool matched=matches(e,t);
        if(matched) bonus+=e.amount;
        if(recording) checks.push_back({a.id,t.id,i,base,matched?e.amount:0,0,matched});
    }
    // A fixed 8 attack after one +75% charge hit for 21 with a +50% ability.
    // Apply each charge once in the attacker pool. The older 4x guard must not
    // silently discard multiple scoped stacks. Keep old packs byte-compatible.
    std::int64_t factor=(std::int64_t(10000+s.damage)*max(0,10000+bonus)+5000)/10000;
    if(!skillDamage) factor=min<std::int64_t>(factor,40000);
    if(t.size||t.hasPassives()||!t.layers.empty()) factor=(factor*max(0,10000+scoped(t,Buff::DamageReceived,&s,&a))+5000)/10000;
    if(!skillDamage) factor=min<std::int64_t>(factor,40000);
    // Reader bounds: base <= 1000, unmitigated fraction <= 10000, crit <= 20000.
    // Extremely large synthetic stacks must not overflow the damage numerator.
    if(factor>46000000) { finish(Status::Missing,Reason::DamageRange); return; }
    if(!s.rankScale.empty())factor=(factor*(10000+s.rankScale.at(t.rank-1))+5000)/10000;
    const int scale=int(factor);
    int prot=s.ignoreProtection?0:max(0,t.protection()-scoped(a,Buff::Pierce,&s,&t));
    std::int64_t numerator=std::int64_t(base)*scale*(10000-prot)*(crit?params().crit_scale:10000);
    // Farm pairs anchor ordinary, fixed 1-2 monster hits against positive PROT.
    // Floor once after protection. Higher bases and stacked scales are estimates.
    // Unprotected, piercing, critical, hero and periodic paths retain their rules.
    constexpr std::int64_t divisor=1000000000000LL;
    const bool mitigated=!a.hero() && !crit && prot>0;
    const int amount=(!factor&&!t.layers.empty())?0:mitigated?int(numerator/divisor):
        max(1,int((numerator+((!crit&&a.hero())?divisor-1:divisor/2))/divisor));
    if(recording) impacts.push_back({hidden.eventCount+1,a.id,t.id,a.rank,t.rank,base,scale,prot,amount,crit});
    for(size_t i=startChecks;i<checks.size();++i) {
        auto& c=checks[i];
        c.damage=amount; c.event=hidden.eventCount+1; c.protection=prot;
        c.attacker=scale; c.critical=crit;
    }
    const bool prevented=(!factor&&!t.layers.empty()) || mitigated && t.door() && !amount && std::int64_t(base)*scale>=10000 &&
        book().expedition.resolve.noRollIfAbsorbed;
    int reflect=t.sum(Buff::Reflect),start=t.hp;
    suffer(t,amount,a.id,crit,false,prevented?Cause::Absorbed:Cause::Normal);
    if(!s.damageRecipients.empty()&&start>t.hp)for(auto& v:state.units)
        if(v.alive()&&v.hero()==a.hero()&&std::find(s.damageRecipients.begin(),s.damageRecipients.end(),v.def().baseClass)!=s.damageRecipients.end())
            heal(v,a,(start-t.hp)/hpTicks(1),false,Cause::Normal);
    if(reflect>0&&a.alive()&&start>t.hp&&!ended())suffer(a,max(1,hpEvent(start-t.hp,reflect)),t.id,false,false,Cause::Normal);
}
#include "resolve.inc"
#include "encounter.inc"
void Battle::nextWave(){
    if(ended()||reacting||!replies.empty()||!reactions.pending.empty())throw std::logic_error("invalid wave boundary");
    reactions.newWave();
    for(auto& u:state.units)if(u.alive()&&u.kit)
        for(size_t i=0;i<u.kit->size();++i)if(book().skills[(*u.kit)[i]].refreshWave)u.uses[i]=0;
}
void Battle::writeBoundary(std::ostream& out)const{
    if(replies.empty()||reacting||ended())throw std::logic_error("not awaiting reaction");
    out<<"reaction46 "<<state.battle<<' '<<state.seq<<' '<<hidden.eventCount<<' '<<hidden.serial<<' '<<replies.size();
    for(auto n:hidden.rng.draws)out<<' '<<n;
    for(auto r:replies)out<<' '<<r.holder<<' '<<r.attacker<<' '<<r.initial<<' '<<r.parent;
    out<<'\n';reactions.checkpoint(out);
}
void Battle::readBoundary(std::istream& in){
    std::ostringstream expected;writeBoundary(expected);
    std::string payload((std::istreambuf_iterator<char>(in)),{});
    if(payload!=expected.str())throw std::logic_error("stale reaction prefix");
    std::istringstream data(payload);
    string line;std::getline(data,line);std::istringstream header(line);
    string tag;int b,s,n,z;size_t count;
    header>>tag>>b>>s>>n>>z>>count;
    Draws cursors{};for(auto& x:cursors)header>>x;
    std::deque<Reply> q;
    for(size_t i=0;i<count;++i){
        Reply r;
        if(!(header>>r.holder>>r.attacker>>r.initial>>r.parent))throw std::logic_error("truncated reply");
        q.push_back(r);
    }
    auto restored=Flow::restore(data);
    reactions=std::move(restored);replies.swap(q);
}
void Battle::forceForm(Unit& h,bool terminal){
    if(h.mode.empty()||h.mode==h.def().initial||!h.kit)return;
    auto& form=h.def().modes.at(h.mode);
    auto& name=terminal?form.end:form.afflict;
    if(name.empty())return;
    if(name==h.def().moveKey){
        for(int id:h.def().moveFx)trigger(book().effects[id],h,h,false,false);
        return;
    }
    for(auto k:*h.kit) if(book().skills[k].native==name){
        auto prior=active;auto p=triggerParent,r=requested,i=triggerIid,t=triggerHolder;
        active=k;requested=triggerHolder=h.id;triggerIid=h.abilityId(k);
        use(h,{version,state.id,state.seq,h.id,k,h.id,triggerIid,{},0});
        triggerParent=p;requested=r;triggerIid=i;triggerHolder=t;active=prior;
        return;
    }
    throw std::logic_error("forced ability unavailable");
}
void Battle::retaliate(Unit& h,Unit& attacker,int initial,int parent){
    if(reacting||ended()||!h.counterTurns||!h.alive()||!attacker.alive()||h.def().inert||attacker.def().inert||
       h.sum(Buff::Stun)||h.hero()==attacker.hero())return;
    const int k=h.def().counter;
    if(k<0||!h.counterRule)throw std::logic_error("invalid reaction");
    auto prior=active;auto p=triggerParent,r=requested,i=triggerIid,t=triggerHolder;
    reacting=true;active=k;triggerParent=parent;triggerHolder=h.id;triggerIid=h.counterSerial;requested=initial;
    use(h,{version,state.id,state.seq,h.id,k,attacker.id,triggerIid,{},0});
    reacting=false;triggerParent=p;requested=r;triggerIid=i;triggerHolder=t;active=prior;
}
void Battle::use(Unit& a,const Action& action) {
    Skill k=action.skill;
    int chosen=action.target;
    int draw=-1;
    if(!chosen) {
        // Only a validated random-target command reaches this point. No
        // target draw is made during menu generation, preview, or rejection.
        int candidates=0;
        for(int id:action.targets) candidates+=id!=0;
        assert(candidates>0 && k>=0 && book().skills[k].random);
        draw=hidden.rng.pick(Target,candidates);
        chosen=action.targets[draw];
    }
    if(k>=0&&a.sum(Buff::Wild)>0){
        auto& move=book().skills[k];
        if(!move.friendly&&!move.response&&!move.group&&!move.random&&hidden.rng.odds(Target,a.sum(Buff::Wild))){
            Choices options;targets(a,options);std::vector<int> eligible;
            for(auto& cmd:options)if(cmd.skill==k&&cmd.target)eligible.push_back(cmd.target);
            if(!eligible.empty())chosen=eligible[hidden.rng.pick(Target,int(eligible.size()))];
        }
    }
    auto& t=*unit(chosen);
    emit(Type::Use,a.id,t.id,a.rank,t.rank,k);
    const int cast=hidden.eventCount;
    const bool passive=!a.def().onAttack.empty() && !reactions.done.empty() &&
        std::any_of(reactions.done.rbegin(),reactions.done.rend(),[&](auto& q){return q.event.parent==cast&&q.rule=="cast46"&&q.outcome=="fired";});
    if(recording && draw>=0) {
        journal.back().targets=action.targets;
        journal.back().value=draw;
    }
    if(k==Move) {
        if(&a!=&t)rank(a,t.rank);
        for(int id:a.def().moveFx)trigger(book().effects[id],a,a,false,false);
        if(book().expedition.resolve.enabled) for(auto& f:state.units)
            if(f.hero() && &f!=&a) react(f,Reaction::AfterMove,a);
        return;
    }
    if(k==Pass) { stress(a,params().pass_stress,a.id,Cause::Pass); return; }
    if(k==battle::Retreat) {
        int chance=min(10000,params().flee+hidden.attempts*params().flee_bonus);
        bool escaped=hidden.rng.odds(Stream::Retreat,chance);
        ++hidden.attempts;
        emit(Type::Retreat,a.id,0,hidden.attempts-1,hidden.attempts,chance,escaped);
        if(escaped) {
            for(auto& h:state.units) if(h.alive() && h.hero()) stress(h,params().flee_stress,a.id,Cause::Retreat);
            flushStress();
            if(!count(true)) { decideEnd(); return; }
            finish(Status::Retreated);
        }
        return;
    }
    const auto& s=book().skills[k];
    struct Scope {const Ability*& ptr;const Ability* old;~Scope(){ptr=old;}} scope{activeAbility,activeAbility};
    activeAbility=&s;
    // Capture exactly the holder's existing modifiers before any target roll.
    // Equipped levels and variants of the same native ability share this rule.
    // Granting a new status never changes this cast, even for multiple targets.
    int skillDamage=0,skillCrit=0;
    if(s.response){skillDamage=a.counterRule->amount;skillCrit=a.counterRule->bonus;}
    if(book().schema>=6) for(int i=0;i<a.size;++i) {
        const auto& e=a.effects[i];
        if(!e.rule || e.rule->requiredSkill.empty()) continue;
        const bool matched=e.source==a.id && s.owner==a.kind && s.native==e.rule->requiredSkill;
        if(recording) skillLog.push_back({hidden.eventCount,a.id,k,e.iid,e.rule,e.kind,e.amount,matched});
        if(matched) {
            if(e.kind==Buff::Crit) skillCrit+=e.amount;
            else if(e.kind==Buff::Damage) skillDamage+=e.amount;
        }
    }
    struct Outcome { int instance,original; Unit* target; bool corpse,hit,crit,died; int reaction; };
    Outcome results[4]{};
    int n=0;
    Recipients selection=action.targets;
    if(s.extraCount) {
        // The chosen monster action carries only its other legal choices.
        // This list was fixed before the cooldown and before any target moves.
        const auto more=extendTargets(hidden.rng,chosen,action.targets,s.extraCount,s.extraChance);
        selection=more.targets;
        if(recording){
            journal.back().extraCandidates=more.available;
            journal.back().extraRoll=more.gate;
        }
    }
    if(s.group || s.extraCount) {
        // Freeze the selected entities before damage, corpse replacement or movement.
        if(recording) journal.back().targets=selection;
        for(int id:selection) if(id && !blocked(k,id)) results[n++].target=unit(id);
    } else results[n++].target=&t;
    for(int i=0;i<n;++i)results[i].original=results[i].target->id;
    const auto useEvent=journal.size();
    // Freeze any interceptions before the hit roll or damage changes the formation.
    for(int i=0;i<n;++i) if(results[i].target->guardedBy){
        requested=results[i].original;results[i].target=guardTarget(a,s,*results[i].target,selection);
    }
    auto& dice=hidden.rng;
    const int roll=s.friendly?0:dice.pick(Hit,10000);
    if(recording && (s.group || s.extraCount) && !s.friendly) journal[useEvent-1].value=roll;
    // The attack uses the pre-cast band, including every target of a group.
    const auto& light=environment();
    const int acc=s.acc+(s.response?a.counterRule->precision:0)+a.sum(Buff::Blind)+(a.door()&&a.def().altDoor.empty()?params().door_acc:a.scar?params().scar_acc:0)
                 +(a.hero()?hidden.misses*params().bonus_per_miss:light.monsterAccuracy);
    bool anyHit=false,liveHit=false,anyCrit=false;
    for(int i=0;i<n;++i) {
        auto& x=results[i]; requested=x.original; auto& u=*x.target;
        x.instance=u.id;
        if(!u.alive())continue;
        if(s.friendly) {
            x.hit=true;
            if(!i)gearEvent("friendly_skill",a,u);
            if(s.high>0) x.crit=heal(u,a,s.low+dice.pick(Heal,s.high-s.low+1),s.canCrit,Cause::Normal,s.group);
            continue;
        }
        x.corpse=u.def().inert;
        int defense=u.defense(u.hero()?light.heroDodge:0);
        int instant=0;for(int id:s.effects){auto& p=book().effects[id];if(p.op==Op::Aim && a.sum(Buff::Stealth))instant+=p.amount;}
        const int pendingHit=acc+instant+scoped(a,Buff::Precision,&s,&u)-max(0,defense);
        int raw=clamp(pendingHit,0,params().cutoff);
        x.hit=x.corpse || u.def().unmissable || s.sure || u.def().baseClass.starts_with("pew_") || u.def().baseClass.starts_with("cauldron_") || u.def().baseClass=="nest" || u.def().baseClass=="brigand_barrel" || hitTest(raw*100,roll*100);

        if(!x.hit&&a.quirks)for(auto q:*a.quirks){
            int chance=book().expedition.quirks[q].missConvert;
            if(!chance)continue;
            x.hit=dice.odds(Hit,chance);
            emit(Type::Conversion,a.id,u.id,0,x.hit,q,chance);
            if(x.hit)break;
        }
        emit(x.hit?Type::Hit:Type::Miss,a.id,u.id,0,x.hit,x.corpse?10000:raw+10000-params().cutoff,k);
        if(recording&&book().reactionAudit)journal.back().audit={pendingHit,params().cutoff,journal.back().detail,roll,0,s.canCrit};
        if(!s.response && s.ripostable && u.counterTurns){
            if(u.def().special)x.reaction=hidden.eventCount;
            for(auto it=reactions.done.rbegin();it!=reactions.done.rend() && it->event.parent==hidden.eventCount;++it)
                if((it->rule=="hit46"||it->rule=="miss46")&&it->outcome=="fired")x.reaction=hidden.eventCount;
        }
        if(!x.hit){if(a.quirks)for(int q:*a.quirks)if(auto n=book().expedition.quirks[q].missStress)stress(a,n,a.id,Cause::Normal);
            gearEvent("on_dodge",u,a);gearEvent("attack_skill",a,u,false);continue;}
        anyHit=true;
        liveHit|=!x.corpse;
        if(s.canCrit) {
            int rate=s.crit+scoped(a,Buff::Crit,&s,&u)+skillCrit+u.sum(Buff::CritReceived)
                     +(a.hero()?light.heroCrit:light.monsterCrit);
            if(u.size && u.sum(Buff::Mark)) rate+=u.sum(Buff::CritReceivedMarked);
            if(s.conditionalCrit) for(int fx:s.effects) {
                const auto& effect=book().effects[fx];
                if(effect.critBonus && matches(effect,u)) rate+=effect.critBonus;
            }
            if(recording&&book().reactionAudit)journal.back().audit.crit=rate;
            x.crit=dice.odds(Crit,rate);
        }
        anyCrit|=x.crit;
        if(x.crit) emit(Type::Crit,a.id,u.id,0,1);
        int fire=0;
        if(s.burnBonus)for(int j=0;j<u.size;++j)if(u.effects[j].kind==Buff::Burn){
            auto layer=u.effects[j];fire+=s.burnBonus;
            if(s.copyBurn)for(auto& behind:state.units)if(behind.alive()&&behind.hero()==u.hero()&&behind.rank==u.rank+u.width())
                apply(behind,a.id,Buff::Burn,layer.amount,layer.turns);
        }
        if(u.def().baseClass=="ancestor_pod"&&a.hero()){
            for(auto& ef:book().effects)if(ef.origin.uid.starts_with("s64_")&&(ef.key=="Egg Heal Hero"||ef.key=="Egg Blight Hero"))
                trigger(ef,u,a,false,false);
        }
        if(!s.noDirectDamage && s.damage>-10000 && u.def().baseClass!="cauldron_empty" && u.def().baseClass!="ancestor_small")strike(a,s,u,x.crit,skillDamage+fire);
        x.died=!u.alive() || (!x.corpse && u.def().inert);
        if(!x.corpse&&!ended()){
            gearEvent(s.response?"riposte_skill":"attack_skill",a,u,true,x.crit,x.died);
            if(s.response&&x.crit)gearEvent("riposte_crit",a,u,true,true,x.died);
            if(x.died){gearEvent("kill_performer",a,u,true,x.crit,true);gearEvent("kill_all_monsters",a,u,true,x.crit,true);
                if(s.response)gearEvent("riposte_kill",a,u,true,x.crit,true);}
            else gearEvent("was_hit",u,a,true,x.crit);
            if(!x.died){
                for(int i=0;i<a.size;++i)if(a.effects[i].kind==Buff::BurnHit){
                    auto& proc=a.effects[i];
                    apply(u,a.id,Buff::Burn,proc.amount,std::stoi(proc.subject));
                }
                for(auto [chance,id]:u.def().injured)if(dice.odds(Effects,chance))trigger(book().effects[id],u,a,false,false);
                for(auto& item:u.trinkets)if(item.item)for(int id:item.item->injured)trigger(book().effects[id],u,a,false,false);
            }
            for(auto& item:a.trinkets)if(item.item){
                if(x.died){for(int id:item.item->killed)if(!book().effects[id].queued)trigger(book().effects[id],a,u,x.crit,true);}
                else for(int id:item.item->attacked)trigger(book().effects[id],a,u,x.crit,false);
            }
        }
        if(ended()) return;
    }
    if(a.hero() && !s.friendly) hidden.misses=anyHit?0:hidden.misses+1;
    // Apply per-target effects after direct damage. Performer-only effects with
    // apply_once and a hero's critical benefit are both scoped to the cast.
    const auto& sequence=s.branches.empty()?s.effects:s.branches.at(a.mode);
    for(int index:sequence) {
        const auto& e=book().effects[index];
        if(e.when==Trigger::Critical || e.when==Trigger::BeforeDamage) continue;
        for(int i=0;i<n;++i) {
            auto& x=results[i];
            if((!x.hit && e.when==Trigger::Hit) || (x.hit && e.when==Trigger::Miss)) continue;
            if(e.party){
                for(auto& ally:state.units)if(ally.alive() && ally.hero()==a.hero() && (e.include||ally.id!=a.id) && !ally.def().inert){
                    requested=ally.id;trigger(e,a,ally,false,false);
                }
                break;
            }
            if(!e.self && x.instance!=x.target->id)continue;
            requested=x.original; trigger(e,a,*x.target,x.crit,x.died);
            if(ended()) return;
            if(e.partyShuffle || (e.once && (e.self||!e.signal.empty())) || e.op==Op::ClearCorpses || e.op==Op::Light) break;
        }
        if(!anyHit && !s.friendly && e.self && e.op==Op::Heal && e.when==Trigger::Hit)
            emit(Type::NoHeal,a.id,a.id,a.hp,a.hp);
    }
    // Queued kill effects follow the cast, including any cooldown installed by that cast.
    for(int i=0;i<n;++i)if(results[i].died && !results[i].corpse){
        requested=results[i].original;
        for(auto& item:a.trinkets)if(item.item)for(int id:item.item->killed){
            const auto& e=book().effects[id];
            if(e.queued)trigger(e,a,*results[i].target,results[i].crit,true);
        }
    }
    requested=action.target;
    if(anyCrit && liveHit) {
        for(int i=0;i<n;++i) if(results[i].crit) {
            critEffects(a,*results[i].target);
            if(a.hero() || ended()) break;
        }
    }
    if(!ended() && book().expedition.resolve.enabled && !s.friendly) {
        for(int i=0;i<n;++i) if(!results[i].corpse) comment(a,*results[i].target,results[i].hit);
    }
    if(!ended() && s.shift && a.alive()) rank(a,a.rank+s.shift);
    if(!ended()&&a.alive()&&passive&&!s.friendly&&!reacting)for(int id:a.def().onAttack){
        auto& e=book().effects[id];requested=a.id;
        emit(Type::Passive,a.id,a.id,0,1,id);if(recording)journal.back().rule=&e;
        trigger(e,a,a,false,false);
    }
    if(!reacting && !ended()){
        for(int i=0;i<n;++i)if(results[i].reaction && !results[i].died)
            replies.push_back({results[i].target->id,a.id,results[i].original,results[i].reaction});
        if(!replies.empty()&&onBoundary)onBoundary(*this);
        while(!replies.empty()){
            auto job=replies.front();
            if(!ended()&&unit(job.holder)&&unit(job.attacker))retaliate(*unit(job.holder),*unit(job.attacker),job.initial,job.parent);
            replies.pop_front();
        }
    }
}
void Battle::suspendEnemies(){
        if(book().retainOnTransit){
        suspended.push_back({state.scene,{},{}});auto& row=suspended.back().group;
        for(int rank=1;rank<=4;rank++)for(auto& x:state.units)if(x.alive()&&!x.hero()&&!x.def().inert&&x.rank==rank){
            Spawn z{};z.kind=x.kind;z.hp=x.hp;z.kit=x.def().defaultKit;row.push_back(z);suspended.back().prior.push_back(x);
            facts64.push_back("suspend:"+x.def().key+":"+std::to_string(x.hp));
        }
        }
}
void Battle::execute(Unit& actor,const Action& action) {
    Skill k=action.skill;
    int serial=hidden.serial;
    ++actor.actions;
    if(k>=0 && (action.remaining||book().skills[k].turnLimit))
        for(size_t slot=0;slot<actor.kit->size();++slot)
            if(actor.equipped[slot]==action.iid){if(action.remaining)++actor.uses[slot];++actor.turnUses[slot];}
    const int prevParent=triggerParent,prevHolder=triggerHolder,prevRequest=requested,prevIid=triggerIid;
    const auto previous=active;
    triggerHolder=actor.id;requested=action.target;triggerIid=action.iid;
    active=k;
    use(actor,action);
    if(k>=0&&actor.alive()&&!actor.timed.empty()&&!book().skills[k].friendly&&!book().skills[k].response)advanceTimed(actor);
    active=previous;
    if(!ended()&&k>=0&&book().skills[k].rangeTag=="teleport"){
        facts64.push_back("teleport_request");
        suspendEnemies();
        finish(Status::Retreated);
    }
    if(!ended()&&k>=0)hooks64(3,book().skills[k].native);
    flushStress();
    triggerParent=prevParent;triggerHolder=prevHolder;requested=prevRequest;triggerIid=prevIid;
    if(ended()) return;
    if(actor.hero()&&actor.alive()&&k>=0&&book().skills[k].continues&&!actor.sum(Buff::Stun)){
        decideEnd();continuing=!ended();return;
    }
    if(actor.alive()&&!ended())gearEvent("turn_end",actor,actor);
    expire(actor,serial);
    // Count one accepted ability, never the number of targets, damage events or successful hits.
    if(actor.hero()) {
        if(k>=0 && book().skills[k].invalidatesStall) ++hidden.stallBreaks;
        else if(k!=battle::Retreat) ++hidden.idle;
    }
    decideEnd();
}
void Battle::targets(const Unit& actor,Choices& list) const {
    auto append=[&](Skill skill,int target,int iid,const Recipients& recipients=Recipients{},int remaining=0) {
        list.actions.emplace_back();
        list.actions[list.count++]={version,state.id,state.seq,actor.id,skill,target,iid,recipients,remaining};
    };
    if(!actor.kit) return;
    const Unit* ally[5]={};
    const Unit* foe[5]={};
    int enemies=0;
    const bool hero=actor.hero();
    auto side=[](const Unit& u){return u.hero()&&!u.controlled;};
    auto seat=[&](const Unit& u){
        if(!u.hero())return u.rank;
        if(u.controlled)return occupied(false)+1;
        int n=u.rank;
        for(auto& f:state.units)if(f.alive()&&f.controlled&&f.rank<u.rank)--n;
        return n;
    };
    auto inRange=[&](const Unit& u,int mask){return (mask & (((1<<u.width())-1)<<(seat(u)-1)))!=0;};
    for(auto& u:state.units) if(u.alive()) {
        int pos=seat(u);
        if(pos<1||pos>4)throw std::logic_error("control capacity");
        if(side(u)==side(actor))ally[pos]=&u;
        else {foe[pos]=&u;++enemies;}
    }
    const bool lone=enemies==1;
    for(size_t z=0;z<actor.kit->size();++z) {
        const auto i=(*actor.kit)[z];
        auto& s=book().skills[i];
        if(s.capture && !std::any_of(state.units.begin(),state.units.end(),[&](auto& u){return u.alive()&&u.hero()==actor.hero()&&!u.prisoner&&u.def().full>=0;}))continue;
        if(actor.def().special && !resolving64 && s.weights.empty())continue;
        if(s.native=="siren_song"&&std::any_of(state.units.begin(),state.units.end(),[](auto& u){return u.alive()&&u.controlled;}))continue;
        if(!s.bonus.empty())continue; // corpse-enabled campaign uses the independent round-finish phase
        if(hero && ((s.high>0&&s.friendly) || std::find(s.attributes.begin(),s.attributes.end(),"heal")!=s.attributes.end())
            && std::any_of(state.units.begin(),state.units.end(),[](auto& u){return u.alive()&&!u.hero()&&u.def().lockHealing;}))continue;
        if(s.owner!=actor.kind || (!inRange(actor,s.launch)&&!(actor.sum(Buff::LaunchAny)&&!s.friendly)) || 10000LL*actor.hp<1LL*s.minHp*actor.maxHp() || 10000LL*actor.hp>1LL*s.maxHp*actor.maxHp() || actor.performed<actor.readyAfter[z]) continue;
        if(!s.modes.empty()&&std::find(s.modes.begin(),s.modes.end(),actor.mode)==s.modes.end())continue;
        if(s.turnLimit&&actor.turnUses[z]>=s.turnLimit)continue;
        if(std::any_of(s.attributes.begin(),s.attributes.end(),[&](auto& key){return actor.lockValue(key)>0;}))continue;
        int remaining=s.limit-actor.uses[z];
        if(s.limit && remaining<=0) continue;
        Recipients group{};
        int n=0;
        bool visible=false;
        for(int r=1;r<=4;++r) if(auto* t=(s.friendly&&!s.cross)?ally[r]:foe[r]; t && (inRange(*t,s.target)||(!s.friendly&&actor.sum(Buff::TargetAny)))) {
            if(t->def().baseClass=="ancestor_nebula" || (s.native=="siren_song"&&t->controlled))continue;
            if(s.lane && !(actor.marks&(((1<<t->width())-1)<<t->rank)))continue;
            if(s.capture&&std::any_of(state.units.begin(),state.units.end(),[&](auto& v){return v.alive()&&v.prisoner==t->id;}))continue;
            if(s.native=="siren_song" && (t->door()||count(true)<=1||occupied(false)>=4||std::any_of(state.units.begin(),state.units.end(),[](auto& x){return x.alive()&&x.controlled;})))continue;
            if(s.capture && (t->door()||count(true)<=1))continue;
            if(std::any_of(state.units.begin(),state.units.end(),[&](auto& u){return u.alive()&&u.prisoner==t->id&&(u.def().freeOnDoor||u.def().baseClass=="cauldron_full");}))continue;
            if(s.burnBonus&&!t->sum(Buff::Burn))continue;
            if(s.selfOnly && t!=&actor) continue;
            if(!s.allowSelf && t==&actor) continue;
            if(s.friendly && (t->def().inert || blocked(i,t->id))) continue;
            if((s.unprotectedOnly && t->guardedBy) || (s.nonProtectorOnly && t->guarding)) continue;
            const bool eligible=s.friendly || s.ignoreStealth || actor.sum(Buff::See) || lone || !t->sum(Buff::Stealth);
            // A single random shot still requires a targetable recipient.
            // Area casts can include hidden ranks once a visible anchor exists.
            if(s.random && (!t->def().randomEligible || !eligible)) continue;
            if(s.group || s.random) { group[n++]=t->id; visible|=eligible; }
            else if(eligible) append(i,t->id,actor.equipped[z],{},remaining);
        }
        if(n && visible) append(i,s.random?0:group.front(),actor.equipped[z],group,remaining);
    }
    if(actor.hero()&&!actor.controlled) {
        auto held=[&](int id){return std::any_of(state.units.begin(),state.units.end(),[&](auto& x){return x.alive()&&x.prisoner==id;});};
        if(!held(actor.id)&&!actor.def().moveFx.empty()&&!actor.def().forward&&!actor.def().back)append(Move,actor.id,actor.abilityId(Move));
        for(int r=1;r<=4;++r)
            if(ally[r] && r!=actor.rank && !held(actor.id)&&!held(ally[r]->id)&&!blocked(Move,ally[r]->id) && r>=actor.rank-actor.def().forward && r<=actor.rank+actor.def().back) append(Move,ally[r]->id,actor.abilityId(Move));
        append(Pass,actor.id,actor.abilityId(Pass));
        if(book().scenes[state.scene].canRetreat && !(state.round==1 && state.surprise==Surprise::Heroes) &&
           !(hidden.blocked & (15<<(4*int(Reaction::Retreat)))))
            append(battle::Retreat,actor.id,actor.abilityId(battle::Retreat));
    }
}
Choices Battle::legal() const {
    Choices result;
    for(auto& u:state.units) if(u.alive() && u.id==state.actor) {
        if(choice64){
            auto sk=pickedSkill;
            for(auto& h:state.units)if(h.hero()&&h.alive()){
              result.actions.push_back({version,state.id,state.seq,u.id,sk,h.id,u.abilityId(sk)});++result.count;
            }
        }else targets(u,result);
        break;
    }
    return result;
}
void Battle::checkStall() {
    if(!book().scenes[state.scene].stallEnabled) return;
    const auto& p=params();
    int heroes=0,enemies=0;
    bool accelerated=true,disabled=false;
    for(const auto& u:state.units) if(u.alive()) {
        if(u.hero()) { ++heroes; continue; }
        const auto& d=u.def();
        disabled|=d.stallDisabled;
        if(!d.stallCounts) continue;
        ++enemies;
        accelerated&=d.stallAccelerates;
    }
    if(disabled || heroes<p.stall_party || !enemies || enemies>p.stall_enemies || hidden.stallBreaks>=p.stall_actions) {
        hidden.stall=0;
        hidden.accelerated=false;
        return;
    }
    int before=hidden.stall;
    hidden.stall+=accelerated?(hidden.accelerated?p.stall_repeat:p.stall_first):1;
    hidden.accelerated=accelerated;
    const auto& r=book().expedition.stall;
    int offset=r.extraForTwo && enemies==r.extraWhen?r.extraRounds:0;
    StallCheck q{hidden.eventCount,state.battle,state.round,heroes,enemies,hidden.stallBreaks,before,hidden.stall,
        p.stall_threshold+offset,p.stall_summon+offset,book().scenes[state.scene].region,0,-1,0,0,accelerated};
    if(hidden.stall>=q.threshold) {
        if(r.enabled) callReinforcements(q);
        else finish(Status::Missing,Reason::Stall);
    } else if(hidden.stall==q.warning) {
        if(r.enabled) emit(Type::StallWarning,0,0,before,hidden.stall,1,p.stall_stress,Cause::Stall);
        for(auto& u:state.units) if(u.alive() && u.hero()) stress(u,p.stall_stress,0,Cause::Stall);
    } else if(r.enabled && accelerated && !before)
        emit(Type::StallWarning,0,0,before,hidden.stall,0,0,Cause::Stall);
    if(recording && r.enabled) {
        q.event=hidden.eventCount;
        stallLog.push_back(q);
    }
}
void Battle::bonusActions(){
    // Snapshot owners in formation order. A revived unit cannot inherit a bonus or a spent turn.
    std::vector<int> owners;
    for(int seat=1;seat<=4;++seat)for(auto& u:state.units)
        if(u.alive()&&!u.hero()&&!u.def().inert&&u.rank==seat&&u.kit)owners.push_back(u.id);
    for(int id:owners){
        auto* a=unit(id);if(!a||!a->alive()||!a->kit)continue;
        for(size_t i=0;i<a->kit->size();++i){
            int k=(*a->kit)[i];auto& s=book().skills[k];
            if(s.bonus.empty()||!a->intersects(s.launch)||a->performed<a->readyAfter[i])continue;
            bool match=false;
            for(auto& condition:s.bonus){
                if(a->sum(Buff::Stun)&&!condition.ignoreStun)continue;
                int count=0;
                for(auto& u:state.units)if(u.alive()&&u.def().inert&&u.formerKind>=0&&u.def().baseClass==condition.base)++count;
                if(count>=condition.low&&count<=condition.high)match=true;
            }
            if(!match)continue;
            Action extra{version,state.id,state.seq,id,k,id,a->equipped[i],{},0};
            a->readyAfter[i]=a->performed+s.cooldown+1;
            const int parent=triggerParent,holder=triggerHolder,request=requested,iid=triggerIid;
            triggerHolder=id;requested=id;triggerIid=extra.iid;
            auto prev=active;active=k;use(*a,extra);active=prev;flushStress();
            triggerParent=parent;triggerHolder=holder;requested=request;triggerIid=iid;decideEnd();
            if(ended())return;
            break;
        }
    }
}
void Battle::beginRound() {
    if(state.round && !state.clock.uid.empty())
        for(auto& u:state.units) if(u.id && u.alive()) tick(u,Pace::Round);
    if(state.round>=params().max_rounds) { finish(Status::Interrupted,Reason::RoundLimit); return; }
    if(state.round) {
        for(auto& u:state.units)if(u.alive()&&!u.hero()&&u.def().special&&!u.def().baseActions&&!u.def().inert&&u.size){
            int instance=u.id;upkeep(u);
            if(u.alive()&&instance==u.id)expire(u,hidden.serial);
        }
        for(auto& u:state.units)if(u.alive()&&!u.hero()&&!u.def().inert&&u.lifetime>0&&!--u.lifetime){emit(Type::Death,u.id,u.id,u.rank,0,0);remove(u);}
        decideEnd();if(ended())return;
        for(auto& u:state.units) if(u.alive() && u.def().inert) {
            upkeep(u);
            if(u.alive() && --u.lifetime==0) { emit(Type::Expire,0,u.id,1,0,-1); remove(u); }
        }
        hooks64(2);if(ended())return;
        bonusActions();if(ended())return;
        checkStall();
        flushStress();
        if(!ended()) decideEnd();
        if(ended()) return;
    }
    hidden.idle=hidden.stallBreaks=hidden.doorEntries=0;
    if(state.round){
        for(auto& h:state.units)if(h.alive()&&h.hero())gearEvent("round_end",h,h);
        for(auto& bag:state.units[0].bag){
            if(bag.item->charges>=0&&bag.spent>=bag.item->charges)continue;
            Unit* from=nullptr;std::vector<Unit*> candidates;
            for(auto& t:state.units)if(t.alive()&&!t.def().inert){
                if(t.hero()){if(!from)from=&t;}else candidates.push_back(&t);
            }
            if(from&&!candidates.empty())for(int id:bag.item->hooks.at("round_end")){
                auto& e=book().effects[id];if(!e.inventory)continue;
                trigger(e,*from,*candidates[hidden.rng.pick(Target,int(candidates.size()))],false,false);++bag.spent;
            }
        }
    }
    ++state.round;
    if(state.round==2 && book().format>=17) for(auto& u:state.units) if(u.id && u.hero()) {
        u.firstRound=false;
        if(u.openingModifiers)u.syncPassives(state.lightBP);
    }
    emit(Type::Round,0,0,state.round-1,state.round);
    hidden.head=hidden.tail=0;
    hidden.clear();
    for(auto& u:state.units){
        u.initiative64=0;
        u.heldRounds=(u.rank==u.previousSeat&&u.rank)?u.heldRounds+1:0;u.previousSeat=u.rank;
    }
    hooks64(1);if(ended())return;
    if(state.round>1)for(auto& f:hidden.lanes)if(f.left)--f.left;

    for(int i=0;i<8;++i) {
        auto& u=state.units[i];
        if(!u.alive() || u.def().inert || u.def().stationary) continue;
        int extra=u.extra;u.extra=0;
        hidden.schedule(i,u.id,u.def().baseActions,extra,[&](){
        int score=(u.speed()+1+hidden.rng.pick(Initiative,params().die))*16+(u.hero()?8:0)-u.rank;
        if(state.round==1 && state.surprise==Surprise::Monsters && !u.hero()) score-=1000000;
        return score;
        });
    }
    if(!hidden.tail) finish(Status::Interrupted,Reason::InvalidOrder);
}
namespace {
int resistance(const Unit& u,Resist k) {
    switch(k) {
    case Resist::None: return 0;
    case Resist::Blight: return u.evaluate(Buff::BlightResist);
    case Resist::Bleed: return u.evaluate(Buff::BleedResist);
    case Resist::Debuff: return u.evaluate(Buff::DebuffResist);
    case Resist::Move: return u.evaluate(Buff::MoveResist);
    case Resist::Disease: return u.evaluate(Buff::DiseaseResist);
    case Resist::Stun: return u.evaluate(Buff::StunResist);
    }
    return 0;
}
}
int Battle::selectEnemy(const Unit& actor,const Choices& list) {
    // An eligible skill enters once, independent of the number of eligible
    // targets. Attack lists are contiguous in kit and formation order.
    EnemyChoice record;
    record.actor=actor.id;
    record.event=hidden.eventCount+1;
    record.turn=actor.def().trackTurns?actor.performed+1:0;
    std::vector<int> first(actor.kit->size()+1);
    long long sum=0;int freeHeroes=-1,markedHeroes=-1;
    for(int i=0;i<list.count;) {
        auto k=list.actions[i].skill;
        auto& s=book().skills[k];
        int last=i+1;
        while(last<list.count && list.actions[last].skill==k) ++last;
        long long amount=0;
        for(auto& w:s.weights) {
            if(w.turn && w.turn!=record.turn) continue;
            if(actor.def().special){
                if(actor.def().configuredSpawn){
                    if(record.turn>w.lastTurn||actor.heldRounds<w.heldRounds||
                     10000LL*actor.hp<1LL*w.minHealth*actor.maxHp()||10000LL*actor.hp>1LL*w.maxHealth*actor.maxHp())continue;
                    int clean=0,stressed=0;
                    for(auto& h:state.units)if(h.alive()&&h.hero()){clean+=h.timed.empty();stressed+=h.stress>=w.minStress;}
                    if(stressed<w.stressed||clean<w.cleanMin||clean>w.cleanMax)continue;
                }
                int controls=0,healthy=0;
                for(auto& h:state.units)if(h.alive()&&h.hero()){controls+=h.controlled>0;healthy+=!h.door();}
                if(record.turn<w.from || (w.first&&actor.initiative64>1)||count(false)<w.actorsMin||count(false)>w.actorsMax||
                   count(true)<w.heroesMin||healthy<w.healthyMin||controls<w.controlsMin||controls>w.controlsMax)continue;
            }
            if(w.requireGuard>=0 && (w.requireGuard!=!!actor.guardedBy+2*!!actor.guarding||std::count_if(state.units.begin(),state.units.end(),[](auto& v){return v.alive()&&!v.hero()&&!v.guardedBy&&!v.guarding;})<w.freeMin))continue;
            if(w.selfDots){int mask=(!!actor.sum(Buff::Bleed)+2*!!actor.sum(Buff::Blight))&w.selfDots;
                if(!mask||(w.allDots&&mask!=w.selfDots)||10000LL*actor.hp>1LL*w.selfLimit*actor.maxHp())continue;}
            if(!w.hpClass.empty()&&!std::any_of(state.units.begin(),state.units.end(),[&](auto& v){return v.alive()&&!v.hero()&&v.def().baseClass==w.hpClass&&v.hp*10000LL>=1LL*w.allyLow*v.maxHp()&&v.hp*10000LL<=1LL*w.allyHigh*v.maxHp();}))continue;
            if(!w.corpseEnabled)continue;
            if(w.unmarkedMin && std::count_if(state.units.begin(),state.units.end(),[](auto& u){
                return u.hero()&&u.alive()&&!u.sum(Buff::Mark);})<w.unmarkedMin)continue;
            if(!w.absentClass.empty()&&(count(false)<w.actorsMin||std::any_of(state.units.begin(),state.units.end(),[&](auto& u){
                return u.alive()&&!u.hero()&&u.id!=actor.id&&!u.def().inert&&u.def().baseClass==w.absentClass;})))continue;
            if(w.hpBelow) {
                bool hurt=false;
                for(int j=i;j<last;++j) {
                    const auto* t=unit(list.actions[j].target);
                    if(t && t->alive() && 10000LL*t->hp<1LL*w.hpBelow*t->maxHp()) { hurt=true; break; }
                }
                if(!hurt) continue;
            }
            if(w.guardedMin || w.guardedMax<4 || w.spacesMin || w.spacesMax<4) {
                if(record.guardedCount<0) {
                    record.guardedCount=0;
                    record.monsterSpaces=record.occupiedSpaces=0;
                    for(const auto& u:state.units) if(u.alive() && !u.hero()) {
                        record.occupiedSpaces+=u.width();
                        if(u.def().countsForBrain) record.monsterSpaces+=u.width();
                        record.guardedCount+=u.guardedBy && !u.def().inert;
                    }
                }
                if(record.guardedCount<w.guardedMin || record.guardedCount>w.guardedMax ||
                   record.monsterSpaces<w.spacesMin || record.monsterSpaces>w.spacesMax) continue;
            }
            if(!w.allyBase.empty() && std::none_of(state.units.begin(),state.units.end(),[&](const Unit& u) {
                return u.alive() && u.id!=actor.id && !u.hero() && !u.def().inert && u.def().baseClass==w.allyBase;
            })) continue;
            if(w.minUnstunned) {
                if(freeHeroes<0) {
                    freeHeroes=0;
                    for(const auto& u:state.units) freeHeroes+=u.alive() && u.hero() && !u.sum(Buff::Stun);
                }
                if(freeHeroes<w.minUnstunned) continue;
            }
            if(w.maxVirtuous<4) {
                if(record.virtuousCount<0) {
                    record.virtuousCount=0;
                    for(const auto& u:state.units)
                        record.virtuousCount+=u.alive() && u.hero() && u.trait && u.trait->virtue;
                }
                if(record.virtuousCount>w.maxVirtuous) continue;
            }
            if(w.minMarked>0 || w.maxMarked<4) {
                if(markedHeroes<0) {
                    markedHeroes=0;
                    for(const auto& u:state.units)
                        markedHeroes+=u.alive() && u.hero() && u.sum(Buff::Mark)!=0;
                }
                if(markedHeroes<w.minMarked || markedHeroes>w.maxMarked) continue;
            }
            if(w.conditionEffect>=0) {
                const auto& effect=book().effects[w.conditionEffect];
                bool reachable=false;
                for(int j=i;j<last;++j) {
                    const auto* t=unit(list.actions[j].target);
                    if(t && t->alive() && matches(effect,*t)) { reachable=true; break; }
                }
                if(!reachable) continue;
            }
            long long total=1LL*amount+w.amount+1LL*w.growth*(state.round-1);
            if(total>100000000000000LL||total< -100000000000000LL)throw std::overflow_error("skill weight sum");
            amount=total;
        }
        amount=max(0LL,amount);
        int r=record.skillCount++;
        record.skills.push_back(k);record.skillWeights.push_back(amount);
        if(recording){
            record.instances.push_back(list.actions[i].iid);record.anchors.emplace_back();
            if(s.group) record.anchors[r]=list.actions[i].targets;
            else for(int j=i;j<last;++j)record.anchors[r][j-i]=list.actions[j].target;
        }
        first[r]=i;
        if(sum>1000000000000000LL-amount)throw std::overflow_error("skill choice sum");
        sum+=amount;
        i=last;
    }
    if(!sum && record.skillCount==1 && book().conditionalSelection){
        record.soleLegal=true;
        record.skillRoll=-1;
    } else if(!sum) {
        if(book().format<16) return -1;
        if(recording) {
            record.zeroWeight=true;
            record.skillRoll=-1;
            decisions.push_back(record);
        }
        return noPositiveWeight;
    }
    first[record.skillCount]=list.count;
    const int selected=record.selected=record.soleLegal?0:weightedSlot(hidden.rng,record.skillWeights,record.skillCount,sum,record.skillRoll);
    int start=first[selected],n=record.targetCount=first[selected+1]-start;
    const auto& skill=book().skills[record.skills[selected]];
    for(int i=0;i<n;++i) record.targets[i]=list.actions[start+i].target;
    if(n==1 && skill.group) {
        record.recipient=0; record.targetWeights[0]=1; // one frozen formation, not one entry per victim
        if(recording) decisions.push_back(record);
        return start;
    }
    // A single unrestricted random group normalizes to n equal weights.
    // Preserve the same roll and audit fields as the general accumulator.
    if(skill.preferences.size()==1) {
        const auto& p=skill.preferences[0];
        if(p.ranks==15&&p.kind==Preference::Random && p.amount>0 && p.allowLast && p.allowDoor && p.allowStunned) {
            for(int i=0;i<n;++i) record.targetWeights[i]=1;
            record.recipient=weightedSlot(hidden.rng,record.targetWeights,n,n,record.targetRoll);
            if(recording) decisions.push_back(record);
            return start+record.recipient;
        }
    }
    // Legacy profiles split each term. The observed random term adds its
    // full value to each legal recipient. Scores are kept as integers times 12
    // so the two modes can use the same reduction and sampling code.
    const Unit* targets[4]{};
    for(int i=0;i<n;++i) targets[i]=unit(record.targets[i]);
    for(auto& p:skill.preferences) {
        int tied[4]{},m=0,best=0;
        if(!p.allowLast && count(true)==1) continue;
        for(int i=0;i<n;++i) {
            const Unit& u=*targets[i];
            if(!u.intersects(p.ranks))continue;
            if((!p.allowDoor && u.door()) || (!p.allowStunned && u.sum(Buff::Stun))) continue;
            if(p.kind==Preference::Trinket&&!std::any_of(u.trinkets.begin(),u.trinkets.end(),[&](auto& t){return t.item&&t.item->key==p.base;}))continue;
            if(p.kind==Preference::GuardState&&std::to_string(!!u.guardedBy+2*!!u.guarding)!=p.base)continue;
            if(p.kind==Preference::Infection&&!std::any_of(std::begin(u.disease),std::begin(u.disease)+u.diseaseCount,[](auto* d){return d->key.starts_with("disease_vampire_");}))continue;
            if(p.kind==Preference::ActorDot&&!u.carries(p.base))continue;
            if(p.kind==Preference::Lane && !(actor.marks&(((1<<u.width())-1)<<u.rank)))continue;
            if(p.kind==Preference::EmptyCaptor && !std::any_of(state.units.begin(),state.units.end(),[&](auto& v){return v.alive()&&v.hero()==actor.hero()&&!v.prisoner&&v.def().full>=0;}))continue;
            if(p.kind==Preference::Marked && !u.sum(Buff::Mark)) continue;
            if(p.kind==Preference::Class&&u.def().key!=p.base&&u.def().baseClass!=p.base)continue;
            if(p.kind==Preference::Stunned && !u.sum(Buff::Stun)) continue;
            if(p.kind==Preference::Health) {
                if(m) {
                    const auto& prior=*targets[tied[0]];
                    if(1LL*u.hp*prior.maxHp()>=1LL*prior.hp*u.maxHp()) continue;
                    m=0;
                }
            }
            if(p.kind==Preference::Stress || p.kind==Preference::Resistance) {
                int value=p.kind==Preference::Stress?u.stress:resistance(u,p.stat);
                if(!m || (p.greater?value>best:value<best)) { m=0; best=value; }
                if(value!=best || (m && book().recipientScores && p.kind==Preference::Resistance)) continue;
            }
            tied[m++]=i;
        }
        if(!m) continue;
        const int scale=!book().recipientScores?12/m:
            p.kind==Preference::Stress?12*n/m:12;
        for(int j=0;j<m;++j) record.targetWeights[tied[j]]+=p.amount*scale;
    }
    long long divisor=0;
    for(int i=0;i<n;++i) {
        auto& w=record.targetWeights[i];
        w=max(w,0LL);
        divisor=std::gcd(divisor,w);
    }
    if(!divisor) {
        // The observed case has a valid skill selection, then every in-range
        // target is stunned and explicitly disfavoured. No targeting roll or
        // second skill selection. Preserve missing_rule for other zero sums.
        const bool penalty=std::any_of(skill.preferences.begin(),skill.preferences.end(),
            [](const TargetWeight& p){return p.kind==Preference::Stunned && p.amount<0;});
        if(actor.def().special)return targetExcluded;
        if(!penalty || !std::all_of(targets,targets+n,[](const Unit* u){return u->sum(Buff::Stun)!=0;}))
            return -1;
        if(recording) {
            record.skipped=record.skills[selected];
            record.skippedInstance=list.actions[start].iid;
            decisions.push_back(record);
        }
        return targetExcluded;
    }
    sum=0;
    for(int i=0;i<n;++i) sum+=(record.targetWeights[i]/=divisor);
    const int pick=record.recipient=weightedSlot(hidden.rng,record.targetWeights,n,sum,record.targetRoll);
    if(recording) decisions.push_back(record);
    return start+pick;
}
void Battle::advance() {
    state.actor=0;
    while(!ended()) {
        if(waveVacancies && waveCursor<incoming.size())replenish(false);
        if(choice64&&(!unit(choice64)||!unit(choice64)->alive()))choice64=0;
        if(choice64){state.actor=choice64;return;}
        if(!resume64&&hidden.head==hidden.tail) beginRound();
        if(ended()) break;
        bool resume=resume64!=0;
        Turn ticket{};
        if(resume){
            auto* pending=unit(resume64);resume64=0;
            if(!pending||!pending->alive())continue;
            ticket={int(pending-state.units.data()),pending->id,0,0};
        }else ticket=hidden.pop();
        auto& actor=state.units[ticket.slot];
        if(actor.id!=ticket.instance) continue;
        if(!actor.alive() || actor.def().inert) continue;
        if(!resume){
        ++actor.initiative64;
        for(auto& u:state.units)if(u.alive()&&u.prisoner){
            auto* t=unit(u.prisoner);
            if(!t||!t->alive()){u.prisoner=0;continue;}
            if(u.def().baseClass=="drowned_anchored"){
                if(t->trait&&!t->trait->virtue){suffer(u,hpPanel(u.hp),0,false,false,Cause::Ability);continue;}
                stress(*t,6,u.id,Cause::Ability);
                for(auto& captain:state.units)if(captain.alive()&&captain.def().baseClass=="drowned_captain")
                  heal(captain,u,max(1,hpEvent(captain.maxHp(),250)),false,Cause::Ability);
            }
            if(u.def().drain)suffer(*t,max(1,hpEvent(t->maxHp(),u.def().drain)),u.id,false,false,Cause::Ability);
            if(t->door()&&(u.def().freeOnDoor||u.def().baseClass=="cauldron_full")){int carried=u.hp;bool keep=u.def().carryCurrent;transform(u,u.def().empty,0,true);if(keep)u.hp=min(u.maxHp(),carried);}
        }
        if(std::any_of(state.units.begin(),state.units.end(),[&](auto& u){return u.alive()&&u.prisoner==actor.id&&(u.def().freeOnDoor||u.def().baseClass=="cauldron_full");}))continue;
        ++actor.holderTurns;std::fill(actor.turnUses.begin(),actor.turnUses.end(),0);
        emit(Type::Turn,actor.id,0,0,actor.rank);
        if(actor.scatter>0){
            --actor.scatter;
            int n=count(actor.hero(),true);
            if(n>1){
                int pick=hidden.rng.pick(Effects,n-1);
                for(int r=1;r<=4&&pick>=0;r++)for(auto& f:state.units)
                    if(&actor!=&f&&f.rank==r&&f.hero()==actor.hero()&&pick--==0){rank(actor,r);break;}
            }
        }
        if(!actor.mode.empty()&&actor.def().modes.at(actor.mode).stress)
            stress(actor,actor.def().modes.at(actor.mode).stress,actor.id,Cause::Ability);
        upkeep(actor);
        flushStress();
        decideEnd();
        if(ended()) break;
        if(!actor.alive()||actor.id!=ticket.instance) continue;
        if(actor.def().baseClass=="ancestor_heart"){
            hooks64(3);if(choice64){resume64=actor.id;state.actor=choice64;return;}
        }
        }
        if(actor.size && skipStunned(actor)) continue;
        if(actor.hero()&&actor.controlled>0){
            Choices menu;targets(actor,menu);
            std::vector<Action> opts;
            for(auto a:menu)if(a.skill>=0)opts.push_back(a);
            stress(actor,10,actor.master,Cause::Ability);
            if(!opts.empty())execute(actor,opts[hidden.rng.pick(Target,int(opts.size()))]);else expire(actor,hidden.serial);
            if(actor.controlled&&!--actor.controlled){actor.master=0;facts64.push_back("released:"+std::to_string(actor.id));}
            continue;
        }
        if(actor.hero()) {
            hidden.blocked=0;
            if(book().expedition.resolve.enabled && turnReaction(actor)) continue;
            if(ended()) break;
            if(!actor.alive()) continue;
            state.actor=actor.id; break;
        }
        Choices choices;
        targets(actor,choices);
        if(!choices.count) {
            // Only enter this branch for a complete checked moveset with a usable
            // launch rank and no eligible recipients. Missing AI is not a pass.
            if(!actor.kit || *actor.kit!=actor.def().defaultKit ||
               std::none_of(actor.kit->begin(),actor.kit->end(),[&](int k){return actor.intersects(book().skills[k].launch);})) {
                finish(Status::Missing,Reason::NoEnemyAction); break;
            }
            bool ready=false;
            for(size_t j=0;j<actor.kit->size();++j)
                if(actor.intersects(book().skills[(*actor.kit)[j]].launch) && actor.performed>=actor.readyAfter[j])ready=true;
            if(book().conditionalSelection && actor.def().trackTurns)++actor.performed;
            emit(Type::Skip,actor.id,actor.id,actor.rank,actor.rank,(!ready && book().conditionalSelection)?4:0);
            expire(actor,hidden.serial);
            continue;
        }
        int chosen=selectEnemy(actor,choices);
        if(chosen==noPositiveWeight) {
            if(!book().conditionalSelection) { finish(Status::Missing,Reason::ZeroWeight); break; }
            // Multiple legal choices with no positive mass end this turn without a
            // target draw or conflate this case with stun / no recipients.
            if(actor.def().trackTurns) ++actor.performed;
            emit(Type::Skip,actor.id,actor.id,actor.rank,actor.rank,3);
            expire(actor,hidden.serial);
            continue;
        }
        if(chosen==targetExcluded) {
            emit(Type::Skip,actor.id,actor.id,actor.rank,actor.rank,2);
            expire(actor,hidden.serial);
            continue;
        }
        if(chosen<0) { finish(Status::Missing,Reason::NoEnemyAction); break; }
        if(actor.def().trackTurns) ++actor.performed;
        auto& selected=choices.actions[chosen];
        if(book().skills[selected.skill].extraCount) {
            int j=0;
            for(int i=0;i<choices.count;++i) {
                const auto& other=choices.actions[i];
                if(other.skill==selected.skill && other.target!=selected.target)
                    selected.targets[j++]=other.target;
            }
        }
        const int delay=book().skills[selected.skill].cooldown;
        if(delay) for(size_t slot=0;slot<actor.kit->size();++slot)
            if(actor.equipped[slot]==selected.iid) actor.readyAfter[slot]=actor.performed+delay;
        execute(actor,selected);
    }
}
bool Battle::submit(const Action& a) {
    return accept(a,legal());
}
bool Battle::accept(const Action& a,const Choices& choices) {
    if(state.clock.pending || ended() || a.id!=state.id || a.seq!=state.seq || a.v!=version || a.actor!=state.actor) return false;
    if(std::find(choices.begin(),choices.end(),a)==choices.end()) return false;
    journal.clear(); checks.clear(); impacts.clear(); skillLog.clear(); decisions.clear(); stressLog.clear(); reliefLog.clear();
    traitLog.clear();
    illnessLog.clear(); statusLog.clear(); stallLog.clear();
    state.clock.label.clear();
    ++state.seq;
    auto& actor=*unit(a.actor);
    if(choice64){choice64=0;auto prev=active;active=a.skill;use(actor,a);active=prev;flushStress();decideEnd();if(!ended())hooks64(3);advance();return true;}
    if(book().expedition.resolve.enabled && refused(actor,a)) return true;
    execute(actor,a);
    if(continuing){continuing=false;return true;}
    hidden.blocked=0;
    advance();
    return true;
}
// Same ordered, finite delta contract as journey/march.inc. The caller stages a full
// transition on a copy, then atomically commits only a valid next encounter.
bool Battle::march(int instance,int code) {
    if(book().format<17 || (!state.clock.pending && state.status!=Status::Won) || !admitted || instance<1 || instance>4) return false;
    auto& u=state.units[instance-1];
    if(u.id!=instance || !u.alive() || !u.hero()) return false;
    if(code==2 || code==5 || code==15 || code==20 || code==-8) {
        int after=std::max(0,u.stress+code);
        if(after>=200 || (after>=100 && !u.trait)) return false; // outside-combat resolution required
        u.stress=after;
    } else if(code==10 || code==11 || code==12) {
        int pct=code==10?5:(code==11?-20:-25);
        const int ceiling=state.scene<0?admitted->roadMax[instance-1]:u.maxHp();
        int delta=hpTicks(std::max(1,hpEvent(ceiling,100*std::abs(pct))));
        if(u.door() || (pct<0 && u.hp<=delta)) return false;
        u.hp=std::min(ceiling,u.hp+(pct>0?delta:-delta));
    } else if(code==30 || code==31) {
        auto kind=code==30?Buff::Bleed:Buff::Blight;
        int n=0;
        for(int i=0;i<u.size;++i)if(u.effects[i].kind!=kind)u.effects[n++]=u.effects[i];
        if(n==u.size)return false;
        u.size=n;
    } else return false;
    return true;
}

#include "clock.inc"
bool Battle::next(int v,int instance,int seq,Scene destination,int lightBP,Observation* arrival,Surprise surprise,const TownTransition& town,int battleTile) {
    if(state.clock.closed && !count(true))return false;
    if(battleTile && (state.clock.uid.empty() || !state.clock.closed || destination<0)) return false;
    const bool first=state.clock.pending && destination>=0 && admitted;
    if(state.clock.home || (!first && !state.clock.uid.empty() && !state.clock.closed)) return false;
    if((!first && state.status!=Status::Won && !(state.clock.closed && state.status==Status::Retreated)) || instance!=state.id || seq!=state.seq || v!=version || state.battle>=10000) return false;
    if(destination< -1 || destination>=int(book().scenes.size()) || lightBP< -1 || lightBP>10000) return false;
    if(surprise!=Surprise::None && (book().format<8 || destination<0)) return false;
    bool townActive=false;
    if(admitted && !book().expedition.town.empty()) {
        for(size_t i=0;i<admitted->heroes.size();++i) {
            const auto& u=state.units[i];
            townActive=townActive || u.townMask!=0;
            const auto mask=town.remaining[i];
            if(mask & ~u.townMask) return false;
            if(mask!=u.townMask) {
                // No assumed health refund, damage or healing at an unobserved boundary.
                auto trial=u;
                trial.townMask=mask;
                trial.syncPassives(lightBP<0?state.lightBP:lightBP);
                if(u.hp>trial.maxHp()) return false;
            }
        }
    }
    if(townActive!=town.supplied) return false;
    if(destination>=0) {
        const auto& old=book().scenes[state.scene];
        const auto& nextScene=book().scenes[destination];
        if(!old.encounterOrigin.line || !nextScene.encounterOrigin.line ||
            old.region<0 || old.region!=nextScene.region || old.quest!=nextScene.quest || old.length!=nextScene.length ||
            old.questId!=nextScene.questId || old.stallEnabled!=nextScene.stallEnabled ||
            old.usesOffer!=nextScene.usesOffer || old.requiresEntry!=nextScene.requiresEntry || (nextScene.requiresEntry && !admitted) ||
            old.sensitivity || nextScene.sensitivity || old.exposure!=nextScene.exposure ||
            old.effectiveGaps!=nextScene.effectiveGaps || nextScene.lightBP<0) return false;
        state.scene=destination;
    } else if(lightBP>=0 || town.supplied) return false;
    if(town.supplied) {
        for(size_t i=0;i<admitted->heroes.size();++i) {
            auto& u=state.units[i];
            if(u.townMask!=town.remaining[i]) {
                u.townMask=town.remaining[i];
                // Also reset the last modifier if the actor has no quirks or items.
                u.syncPassives(lightBP<0?state.lightBP:lightBP);
            }
        }
    }
    if(lightBP>=0) {
        state.lightBP=lightBP;
        state.lightBand=book().lighting.bandFor(lightBP);
    }
    journal.clear(); checks.clear(); impacts.clear(); skillLog.clear(); decisions.clear(); stressLog.clear(); reliefLog.clear();
    traitLog.clear();
    illnessLog.clear(); statusLog.clear(); stallLog.clear();
    state.marchEvents=0;
    if(battleTile) {
        ++state.clock.steps;
        if(battleTile==2)++state.clock.rooms;
        for(auto& u:state.units) if(u.id && u.hero() && u.alive())tick(u,battleTile==2?Pace::Room:Pace::Tile);
    }
    state.clock.closed=false; state.clock.label.clear();
    if(first)state.clock.pending=false; else ++state.battle;
    ++state.seq;
    state.surprise=surprise;
    start(arrival);
    return true;
}
Action baseline(const Choices& list) {
    assert(list.count);
    // Generated skill order: attacks, single-target heals, movement, pass, retreat.
    return list.actions.front();
}
}






