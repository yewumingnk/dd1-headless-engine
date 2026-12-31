#pragma once
#include "battle.hpp"
#include <exception>
#include <limits>
#include <span>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

namespace battle {
struct Result {
    Status status{};
    Reason reason{};
    int decisions=0,rounds=0;
    bool operator==(const Result&) const = default;
};

// A policy receives a snapshot, never the simulator's Unit storage. No kits, effect
// serial numbers, hidden scars, initiative queue, expired slots or RNG state.
struct VisibleEffect {
    Buff kind{};
    int amount=0,turns=0;
    string_view requiredSkill{};
    bool clearDebuffValid=true,requiresGuarded=false;
};
// Keep the previous policy's two addressable cells on the stack. This is
// inline storage only. The class data controls the actual number of slots.
template<class T> struct PublicSlots {
    std::array<T,2> local{};
    std::vector<T> overflow;
    size_t used=0;
    size_t size()const{return used;}
    const T& operator[](size_t i)const{return i<local.size()?local[i]:overflow.at(i-local.size());}
    void push_back(T v){
        if(used<local.size())local[used]=v;
        else overflow.push_back(v);
        ++used;
    }
};
struct VisibleUnit {
    string_view def;
    string_view trait{};
    std::array<string_view,3> diseases{};
    std::array<string_view,10> quirks{};
    int guardedBy=0,guarding=0,guardTurns=0,guardIid=0;
    u32 townMask=0; // Bit i names public option expedition.town[i] in the pinned book.
    std::array<string_view,2> equipment{};
    std::array<string_view,2> gearUids{};
    PublicSlots<string_view> trinkets,inventoryUids;
    PublicSlots<int> trinketInstances,trinketSlots;
    std::array<int,2> levels{},gearInstances{};
    int width=1,resolveLevel=-1;
    bool virtue=false,heartRecovery=false;
    static constexpr int hpScale=HP_SCALE,hpVersion=2;
    int id=0,rank=0,hp=0,maxHp=0,stress=0,lifetime=0;
    bool hero=false,alive=false,door=false,scar=false;
    int size=0;
    std::vector<VisibleEffect> effects;
};
struct PolicyObservation {
    string_view scenario;
    string_view district{},encounter{},quest{},missionBasis{};
    int difficulty=0,length=0;
    string_view questId{},groupName{},offerRef{};
    int regionLevel=-1;
    Surprise surprise=Surprise::None;
    bool stallEnabled=true;
    int v=version,id=0,seq=0,battle=0,round=0,actor=0,count=0;
    std::array<VisibleUnit,8> units{};
    // Match state.light on the public protocol. A fixed-light legacy pack has
    // no meter. Zero is valid and belongs to the darkest band.
    int lightBP=-1,lightBand=-1;
    string_view lightMode{};
};

inline PolicyObservation forPolicy(const Observation& s) {
    PolicyObservation view{};
    const auto& scene=book().scenes[s.scene];
    view.scenario=scene.key;
    view.questId=scene.questId; view.groupName=scene.groupName; view.surprise=s.surprise;
    view.stallEnabled=scene.stallEnabled;
    if(scene.region>=0) {
        const auto& district=book().expedition.stall.pools[scene.region];
        view.missionBasis=scene.sensitivity?"sensitivity":"source_group";
        view.district=district.region; view.difficulty=district.difficulty; view.encounter=scene.encounter;
        view.quest=scene.quest; view.length=scene.length;
        if(s.offer) {
            view.offerRef=s.offer->key; view.regionLevel=s.offer->regionLevel;
            view.quest=s.offer->type; view.length=s.offer->length;
        }
    }
    if(s.lightBP>=0) {
        view.lightBP=s.lightBP;
        view.lightBand=s.lightBand;
        view.lightMode="base";
    }
    view.id=s.id; view.seq=s.seq; view.battle=s.battle; view.round=s.round; view.actor=s.actor;
    for(const auto& u:s.units) if(u.id) {
        auto& v=view.units[view.count++];
        v.def=u.def().key;
        v.width=u.width(); v.resolveLevel=u.resolveLevel;
        if(u.hero() && book().format>=9) for(int i=0;i<2;++i) {
            v.equipment[i]=u.equipmentRef(i);
            v.levels[i]=u.equipmentLevel(i);
            v.gearInstances[i]=u.gear[i];v.gearUids[i]=u.gearUids[i];
        }
        for(auto& worn:u.trinkets)if(worn.item){
            v.trinkets.push_back(worn.item->origin.uid);
            v.inventoryUids.push_back(worn.uid);
            v.trinketSlots.push_back(worn.slot<0?int(v.trinketInstances.size()):worn.slot);
            v.trinketInstances.push_back(worn.iid);
        }
        v.townMask=u.townMask;
        v.guardedBy=u.guardedBy; v.guarding=u.guarding; v.guardTurns=u.guardTurns; v.guardIid=u.guardIid;
        if(u.quirks) for(size_t i=0;i<u.quirks->size();++i)
            v.quirks[i]=book().expedition.quirks[(*u.quirks)[i]].key;
        v.id=u.id; v.rank=u.rank; v.hp=u.hp; v.maxHp=u.maxHp(); v.stress=u.stress;
        if(u.trait) { v.trait=u.trait->key; v.virtue=u.trait->virtue; }
        v.heartRecovery=u.heartRecovery;
        for(int i=0;i<u.diseaseCount;++i) v.diseases[i]=u.disease[i]->key;
        v.hero=u.hero(); v.alive=u.alive(); v.door=u.door();
        v.scar=v.alive && !v.door && u.scar;
        v.lifetime=v.alive && u.def().inert?u.lifetime:0;
        v.size=u.size;
        v.effects.reserve(u.size);
        for(int i=0;i<u.size;++i) {
            const auto& e=u.effects[i];
            VisibleEffect effect{e.kind,e.amount,e.turns};
            effect.requiresGuarded=e.requiresGuarded;
            if(e.rule) {
                effect.requiredSkill=e.rule->requiredSkill;
                effect.clearDebuffValid=e.rule->clearDebuffValid;
            }
            v.effects.push_back(effect);
        }
    }
    return view;
}
struct FirstLegal {
    Action operator()(const Choices& legal) const { return baseline(legal); }
};

template<class Policy>
Result play(Scene scene,u32 seed,Policy& policy,int instance) {
    Battle game(scene,seed,instance);
    while(!game.ended()) {
        const auto reason=game.chooseAndSubmit([&](const Choices& choices) {
            if constexpr (std::is_invocable_r_v<Action,Policy&,const PolicyObservation&,const Choices&>) {
                const auto view=forPolicy(game.observe());
                return policy(view,choices);
            } else {
                return policy(choices);
            }
        });
        if(reason!=Reason::None) return {Status::Interrupted,reason,game.observe().seq,game.observe().round};
    }
    const auto& s=game.observe();
    return {s.status,s.reason,s.seq,s.round};
}

// Logical index, never worker number, determines seed and instance. When retaining
// actions across batch calls, assign each batch a disjoint interval of instance IDs.
template<class Policy=FirstLegal>
void batch(Scene scene,u32 firstSeed,std::span<Result> results,int workers,const Policy& policy={},int firstInstance=1) {
    if(workers<1 || workers>64 || scene<0 || scene>=int(book().scenes.size()) ||
       results.size()>(1ULL<<32)-firstSeed || firstInstance<1 ||
       results.size()>size_t((std::numeric_limits<int>::max)()-firstInstance)+1)
        throw std::invalid_argument("invalid batch");
    // Each episode owns a fresh value copy, including episodes on the same lane.
    // The policy owns the lifetime/thread safety of explicitly shared resources.
    std::vector<std::exception_ptr> failures(workers);
    auto lane=[&](int offset) {
        try {
            for(auto i=size_t(offset);i<results.size();i+=workers) {
                Policy local(policy);
                results[i]=play(scene,firstSeed+u32(i),local,firstInstance+int(i));
            }
        } catch(...) { failures[offset]=std::current_exception(); }
    };
    if(workers==1) lane(0);
    else {
        std::vector<std::jthread> pool;
        for(int w=0;w<workers;++w) pool.emplace_back(lane,w);
    }
    for(const auto& error:failures) if(error) std::rethrow_exception(error);
}
}
