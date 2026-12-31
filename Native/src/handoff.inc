// Included by server.cpp, inside wire. The caller owns settlement and map choice.
// No policy paths or hidden rolls enter the projection.
void fields(const V& o,std::initializer_list<string_view> allowed) {
    if(!o.IsObject()) throw Err("bad_entry_object");
    for(auto it=o.MemberBegin();it!=o.MemberEnd();++it)
        if(std::find(allowed.begin(),allowed.end(),str(it->name))==allowed.end()) throw Err("unsupported_entry_field");
}
int bounded(const V& o,const char* k,int a,int b) {
    int n=number(o,k);
    if(n<a || n>b) throw Err("entry_range");
    return n;
}
int readHp(const V& o,const char* k="hp"){
    if(!o.HasMember("hp_scale")&&!o.HasMember("hp_version"))return hpTicks(bounded(o,k,0,50000));
    if(number(o,"hp_scale")!=HP_SCALE||number(o,"hp_version")!=2)throw Err("hp_format");
    return bounded(o,k,0,HP_LIMIT);
}
template<class Rows> int keyOf(const Rows& rows,string_view key) {
    for(int j=0;j<int(rows.size());++j) if(rows[j].key==key) return j;
    throw Err("entry_unknown_definition");
}
#include "field.inc"
void checkOrigin(const V& request,Scene index) {
    const auto& scene=book().scenes[index];
    if(!scene.encounterOrigin.line || scene.sensitivity || scene.region<0 ||
       field(request,"source_uid")!=scene.encounterOrigin.uid) throw Err("entry_origin");
}
Surprise checkEnvironment(const V& x,const Scenario& s) {
    if((s.usesOffer || !s.groupName.empty()) && (!x.HasMember("light_bp") || !x.HasMember("surprise") || !x.HasMember("source_uid")))
        throw Err("entry_missing_encounter_conditions");
    const auto value=x.HasMember("surprise")?field(x,"surprise"):string_view("none");
    if(value=="none") return Surprise::None;
    if(book().format>=8) {
        if(value=="heroes") return Surprise::Heroes;
        if(value=="monsters") return Surprise::Monsters;
    }
    throw Err("unsupported_surprise");
}
u32 townSet(const V& values) {
    const auto& options=book().expedition.town;
    if(options.empty() || !values.IsArray() || values.Size()>64) throw Err("invalid_town_buffs");
    std::unordered_set<string> ids;
    for(const auto& item:values.GetArray())
        if(!ids.emplace(str(item)).second) throw Err("duplicate_town_buff");
    u32 mask=0;
    for(size_t i=0;i<options.size();++i) {
        size_t n=0;
        for(const auto& id:options[i].ids) n+=ids.erase(id);
        if(n && n!=options[i].ids.size()) throw Err("partial_town_buff_group");
        if(n) mask|=u32(1)<<i;
    }
    if(!ids.empty()) throw Err("unresolved_town_buff");
    return mask;
}
TownTransition townAtBoundary(const V& x,const Admission* a) {
    TownTransition t;
    if(!x.HasMember("town_buffs")) return t;
    const auto& list=get(x,"town_buffs");
    if(!a || !list.IsArray() || list.Size()!=a->heroes.size()) throw Err("town_roster");
    std::array<bool,4> used{};
    for(const auto& hero:list.GetArray()) {
        fields(hero,{"uid","ids"});
        size_t i=0;
        for(;i<a->heroes.size();++i) if(a->uids[i]==field(hero,"uid")) break;
        if(i==a->heroes.size() || used[i]) throw Err("town_identity");
        used[i]=true;
        t.remaining[i]=townSet(get(hero,"ids"));
    }
    t.supplied=true;
    return t;
}
std::unique_ptr<Admission> readParty(const V& x,Scene scene,Doc* profile=nullptr) {
    fields(x,{"schema","rules_sha256","source_uid","heroes","light_bp","surprise","offer_ref","timeline","fixture"});
    if(field(x,"schema")!="battle.entry/1" || field(x,"rules_sha256")!=book().data) throw Err("entry_version");
    checkOrigin(x,scene);
    const auto& s=book().scenes[scene];
    auto surprise=checkEnvironment(x,s);
    const auto& ex=book().expedition;
    if(!ex.enabled || !ex.resolve.enabled || s.lightBP<0 || ex.exposure[s.exposure].key!="neutral")
        throw Err("entry_environment");
    auto a=std::make_unique<Admission>();
    if(x.HasMember("timeline")){
        a->timeline=string(field(x,"timeline"));
        if(a->timeline.empty() || a->timeline.size()>100 || a->timeline.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._:/")!=string::npos) throw Err("timeline_id");
        if(x.HasMember("fixture")) {
            if(!x["fixture"].IsBool())throw Err("fixture_type");
            a->fixture=x["fixture"].GetBool();
        }
    } else if(x.HasMember("fixture"))throw Err("timeline_required");
    if(s.usesOffer) {
        if(!x.HasMember("offer_ref")) throw Err("entry_missing_offer");
        a->offer=&book().offers[keyOf(book().offers,field(x,"offer_ref"))];
        if(s.region<0 || ex.stall.pools[s.region].region!=a->offer->district) throw Err("entry_offer_district");
    } else if(x.HasMember("offer_ref")) throw Err("entry_unexpected_offer");
    a->lightBP=bounded(x,"light_bp",0,10000);
    a->surprise=surprise;
    const auto& heroes=get(x,"heroes");
    if(!heroes.IsArray() || heroes.Empty() || heroes.Size()>4 || heroes.Size()>s.heroes.size()) throw Err("entry_count");
    std::unordered_set<string> uids,itemUids;
    // Ownership caps do not establish a formation-wide restriction.
    std::array<bool,4> ranks{};
    for(auto& hero:heroes.GetArray()) {
        int slot=int(a->heroes.size());
        fields(hero,{"uid","instance","rank","def","hp","hp_scale","hp_version","stress","skills","weapon_ref","armour_ref","weapon_uid","armour_uid","trait","diseases","quirks",
                     "resolve_level","scar","heart_injury","heart_recovery","trinkets","effects","town_buffs"});
        if(book().format>=11) for(auto k:{"effects","diseases","trait","quirks","trinkets","resolve_level"})
            if(!hero.HasMember(k)) throw Err("entry_missing_state");
        string uid(field(hero,"uid"));
        if(uid.empty() || uid.size()>120 || !uids.insert(uid).second ||
            uid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._:/")!=string::npos ||
            number(hero,"instance")!=slot+1) throw Err("entry_identity");
        a->uids[slot]=uid;
        int rank=bounded(hero,"rank",1,int(heroes.Size()));
        if(ranks[rank-1]) throw Err("entry_rank");
        ranks[rank-1]=true;
        a->ranks[slot]=rank;
        Spawn member{};
        member.kind=keyOf(book().units,field(hero,"def"));
        const auto& d=book().units[member.kind];
        if(!d.hero || d.inert) throw Err("entry_equipment");
        for(auto& prior:a->heroes){
            auto& other=book().units[prior.kind];
            auto denies=[](auto& x,auto& y){for(auto& k:x.exclude)if(std::find(y.tags.begin(),y.tags.end(),k)!=y.tags.end())return true;return false;};
            if(denies(d,other)||denies(other,d))throw Err("incompatible_party_member");
        }
        for(int k=0;k<2;++k) {
            string ref(field(hero,k?"armour_ref":"weapon_ref"));
            if(book().format<9) {
                if(ref!=(k?d.armourRef:d.weaponRef)) throw Err("entry_equipment");
                continue;
            }
            auto it=book().gearByRef.find(ref);
            if(it==book().gearByRef.end()) throw Err("entry_equipment");
            const auto& gear=book().gear[it->second];
            if(gear.owner!=member.kind || gear.slot!=k) throw Err("entry_equipment");
            member.loadout[k]=it->second;
            if(hero.HasMember("weapon_uid") || hero.HasMember("armour_uid")){
                string id(field(hero,k?"armour_uid":"weapon_uid"));
                if(id.empty() || id.size()>120 || !itemUids.insert(id).second ||
                   id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._:/")!=string::npos)
                    throw Err("entry_gear_identity");
                member.gearUids[k]=id;
            }
        }
        if(s.requiresEntry && !hero.HasMember("resolve_level")) throw Err("entry_missing_level");
        if(hero.HasMember("resolve_level")) {
            member.resolveLevel=bounded(hero,"resolve_level",0,d.maxResolve);
            int gap=std::max(0,ex.stall.pools[s.region].difficulty-member.resolveLevel);
            if(!(ex.exposure[s.exposure].gapMask & (1<<gap))) throw Err("entry_level_scope");
        }
        member.hp=readHp(hero);
        auto boolean=[&](const char* k) {
            if(!hero.HasMember(k)) return false;
            const auto& v=get(hero,k);
            if(!v.IsBool()) throw Err("entry_flag");
            return v.GetBool();
        };
        member.scar=boolean("scar"); member.heartInjury=boolean("heart_injury"); member.heartRecovery=boolean("heart_recovery");
        if((member.hp==0 && (member.scar || member.heartRecovery)) || (member.hp>0 && member.heartInjury) ||
           (member.scar && member.heartRecovery)) throw Err("entry_door_state");
        if(hero.HasMember("effects")) {
            const auto& effects=get(hero,"effects");
            if(a->timeline.empty() && (!effects.IsArray() || !effects.Empty())) throw Err("unsupported_entry_effects");
            readLayers(effects,*a,slot);
        }
        if(!ex.trinkets.empty() && !hero.HasMember("trinkets")) throw Err("entry_missing_trinkets");
        if(hero.HasMember("trinkets")) {
            const auto& items=get(hero,"trinkets");
            if(!items.IsArray() || items.Size()>unsigned(d.trinketSlots) || (ex.trinkets.empty() && !items.Empty()))
                throw Err("unsupported_trinkets");
            member.trinkets.resize(items.Size());
            int index=0;
            for(const auto& item:items.GetArray()) {
                auto& slotItem=member.trinkets[index];
                if(item.IsString()) {
                    // Legacy controlled fixtures only. The combined book always needs a persistent inventory ID.
                    if(book().format>=11) throw Err("entry_trinket_identity");
                    slotItem.kind=keyOf(ex.trinkets,str(item));
                } else {
                    fields(item,{"uid","ref","slot","spent","uses"});
                    if(item.HasMember("spent"))slotItem.spent=bounded(item,"spent",0,1000000);
                    if(item.HasMember("uses"))slotItem.uses=bounded(item,"uses",0,1000000);
                    if(item.HasMember("slot"))slotItem.slot=bounded(item,"slot",0,d.trinketSlots-1);
                    auto& inventory=slotItem.uid;
                    inventory=string(field(item,"uid"));
                    if(inventory.empty() || inventory.size()>120 || !itemUids.insert(inventory).second ||
                        inventory.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._:/")!=string::npos)
                        throw Err("entry_trinket_identity");
                    string_view ref=field(item,"ref");
                    for(size_t j=0;j<ex.trinkets.size();++j) if(ex.trinkets[j].origin.uid==ref) {
                        slotItem.kind=int(j);
                        break;
                    }
                    if(slotItem.kind<0) throw Err("entry_trinket_ref");
                }
                for(int j=0;j<index;++j){
                    const auto& prev=member.trinkets[j];
                    if(prev.kind==slotItem.kind)throw Err("entry_duplicate_trinket");
                    if((prev.slot<0?j:prev.slot)==(slotItem.slot<0?index:slotItem.slot))throw Err("entry_occupied_slot");
                }
                const auto& trinket=ex.trinkets[slotItem.kind];

                if(!trinket.classes.empty() && std::find(trinket.classes.begin(),trinket.classes.end(),member.kind)==trinket.classes.end())
                    throw Err("entry_trinket_owner");
                ++index;
            }
        }
        member.stress=bounded(hero,"stress",0,ex.resolve.heart-1);
        Unit check{};
        check.kind=member.kind;
        check.bindGear(member);
        check.stress=member.stress;
        check.heartRecovery=member.heartRecovery;
        if(hero.HasMember("trait") && !field(hero,"trait").empty()) {
            member.initialTrait=keyOf(ex.resolve.traits,field(hero,"trait"));
            check.trait=&ex.resolve.traits[member.initialTrait];
            if(check.trait->key.starts_with("behavior/"))throw Err("entry_behavior");
            if(!check.trait->virtue && member.stress<=ex.resolve.deactivate) throw Err("entry_trait");
        } else if(!profile && member.stress>=ex.resolve.threshold) throw Err("entry_missing_trait");
        if(hero.HasMember("diseases")) {
            const auto& ds=get(hero,"diseases");
            if(!ds.IsArray() || ds.Size()>member.diseases.size() || int(ds.Size())>ex.illness.capacity)
                throw Err("entry_diseases");
            for(const auto& item:ds.GetArray()) {
                int k=keyOf(ex.illness.entries,str(item));
                const auto& ill=ex.illness.entries[k];
                for(int j=0;j<check.diseaseCount;++j) {
                    auto& prior=*check.disease[j];
                    if(prior.key==ill.key || std::find(prior.incompatible.begin(),prior.incompatible.end(),ill.key)!=prior.incompatible.end()
                        || std::find(ill.incompatible.begin(),ill.incompatible.end(),prior.key)!=ill.incompatible.end())
                        throw Err("entry_incompatible_diseases");
                }
                int used=ill.slots;for(int j=0;j<check.diseaseCount;++j)used+=check.disease[j]->slots;
                if(used>ex.illness.capacity)throw Err("disease_slots");
                member.diseases[check.diseaseCount]=k;
                check.disease[check.diseaseCount++]=&ill;
            }
        }
        if(!s.groupName.empty() && !ex.quirks.empty() && !hero.HasMember("quirks")) throw Err("entry_missing_quirks");
        if(hero.HasMember("quirks")) {
            const auto& list=get(hero,"quirks");
            if(!list.IsArray() || list.Size()>10) throw Err("entry_quirks");
            for(const auto& name:list.GetArray()) {
                int n=keyOf(ex.quirks,str(name));
                if(std::find(member.quirks.begin(),member.quirks.end(),n)!=member.quirks.end()) throw Err("entry_duplicate_quirk");
                for(int other:member.quirks) if(ex.conflict(n,other)) throw Err("entry_incompatible_quirks");
                member.quirks.push_back(n);
            }
        }
        for(int i=0;i<check.diseaseCount;++i)for(int key:member.quirks)
            if(check.disease[i]->blocks(ex.quirks[key].key))throw Err("entry_disease_quirk_conflict");
        int recoverySources=0;
        for(int key:member.quirks)for(auto& m:ex.quirks[key].effects)
            if(m.stat==Buff::ReliefReceived && ++recoverySources>1)throw Err("entry_unverified_relief_stack");
        if(hero.HasMember("town_buffs")) member.townMask=townSet(get(hero,"town_buffs"));
        check.activeRegion=s.region;
        check.bindPassives(member,a->lightBP);
        if(profile){
            // Isolated, persistent loadout only. No encounter, ticks or RNG.
            if(!get(hero,"effects").Empty())throw Err("profile_transient");
            check.id=slot+1;check.resolveLevel=member.resolveLevel;check.scar=member.scar;
            check.heartInjury=member.heartInjury;check.rank=rank;
            check.hp=std::min(member.hp,check.maxHp());
            auto& pool=profile->GetAllocator();auto item=obj();
            put(pool,item,"uid",uid);health(pool,item,check.hp,check.maxHp());
            put(pool,item,"valuation",valueLedger(pool,check));
            put(pool,item,"external_diseases",diseasePending(pool,check));
            put(pool,item,"disease_threshold_bp",ex.illness.threshold(check.evaluate(Buff::DiseaseResist)));
            profile->PushBack(item,pool);
        } else if(member.hp>check.maxHp()) throw Err("entry_max_hp");
        const auto& skills=get(hero,"skills");
        if(!skills.IsArray() || (d.skillSlots>=0 && skills.Size()>unsigned(d.skillSlots))) throw Err("entry_kit");
        if(d.fixedKit && skills.Size()!=d.defaultKit.size())throw Err("entry_fixed_kit");
        std::unordered_set<string> names;
        for(const auto& item:skills.GetArray()) {
            auto it=book().byRef.find(string(str(item)));
            if(it==book().byRef.end()) throw Err("entry_skill_ref");
            const auto& skill=book().skills[it->second];
            if(skill.response || skill.owner!=member.kind || !names.insert(skill.native).second) throw Err("entry_skill_owner");
            if(d.fixedKit && (member.kit.size()>=d.defaultKit.size() || book().skills[d.defaultKit[member.kit.size()]].native!=skill.native))throw Err("entry_fixed_kit");
            member.kit.push_back(it->second);
        }
        for(auto& key:d.aux)if(!names.count(key))throw Err("entry_aux");
        a->heroes.push_back(std::move(member));
    }
    return a;
}

V heroRecord(Pool& p,const Battle& b,const Unit& u) {
    auto x=obj(), effects=array(), equipment=array(), skills=array(), diseases=array();
    put(p,x,"instance",u.id);
    if(!u.rewards.empty()){
        auto pending=array();
        for(auto& reward:u.rewards){auto el=obj();put(p,el,"table",reward.table);put(p,el,"index",reward.index);put(p,el,"roll",reward.roll);pending.PushBack(el,p);}
        put(p,x,"pending_rewards",std::move(pending));
    }
    put(p,x,"uid",b.admission()?b.admission()->uids[u.id-1]:string{});
    put(p,x,"def",u.def().key); put(p,x,"unit_ref",u.def().origin.uid);
    put(p,x,"rank",u.rank); health(p,x,u.hp,u.maxHp());
    if(u.resolveLevel>=0) {
        put(p,x,"resolve_level",u.resolveLevel);
        put(p,x,"effective_gap",u.effectiveGap);
    }
    put(p,x,"stress",u.stress); put(p,x,"alive",u.alive());
    put(p,x,"door",u.door()); put(p,x,"scar",u.scar);
    put(p,x,"heart_injury",u.heartInjury); put(p,x,"heart_recovery",u.heartRecovery);
    put(p,x,"death_event",u.alive()?0:b.heroDeath(u.id));
    put(p,x,"trait",u.trait?u.trait->key:string{});
    put(p,x,"virtue",bool(u.trait && u.trait->virtue));
    for(int i=0;i<u.diseaseCount;++i) diseases.PushBack(val(p,u.disease[i]->key),p);
    put(p,x,"diseases",std::move(diseases));
    if(book().format>=8) put(p,x,"quirks",quirkList(p,u));
    if(book().format>=10) put(p,x,"trinkets",trinketList(p,u));
    if(u.townMask) put(p,x,"town_buffs",townList(p,u));
    guardView(p,x,u);
    if(u.guardedBy || u.guarding) put(p,x,"guard_battle_only",true);
    for(int slot=0;slot<2;++slot) {
        auto item=obj();
        put(p,item,"iid",u.gear[slot]); put(p,item,"slot",slot?"armour":"weapon");
        if(!u.gearUids[slot].empty())put(p,item,"uid",u.gearUids[slot]);
        put(p,item,"ref",u.equipmentRef(slot));
        if(book().format>=9) {
            put(p,item,"def",u.equipmentKey(slot));
            put(p,item,"level",u.equipmentLevel(slot));
        }
        equipment.PushBack(item,p);
    }
    if(u.kit) for(size_t i=0;i<u.kit->size();++i) {
        const auto& skill=book().skills[(*u.kit)[i]];
        auto item=obj();
        put(p,item,"iid",u.equipped[i]); put(p,item,"ref",skill.ref); put(p,item,"def",skill.key);
        put(p,item,"level",skill.level); put(p,item,"variant",skill.variant);
        put(p,item,"used",u.uses[i]); put(p,item,"remaining",skill.limit?skill.limit-u.uses[i]:-1);
        skills.PushBack(item,p);
    }
    put(p,x,"equipment",std::move(equipment)); put(p,x,"skills",std::move(skills));
    for(int i=0;i<u.size;++i) {
        const auto& e=u.effects[i];
        auto item=obj(); put(p,item,"iid",e.iid); put(p,item,"source",e.source);
        put(p,item,"kind",effectCodes[int(e.kind)]);
        put(p,item,"label",display::effect(int(e.kind),e.amount,e.turns,e.rule,u.kind));
        put(p,item,"amount",e.amount); put(p,item,"turns",e.turns);
        put(p,item,"remove_after_battle",e.removeAfterBattle); put(p,item,"tick_now",e.tickNow);
        put(p,item,"clock",e.pace!=Pace::Holder?paceName(e.pace):e.turns<0?"battle_end":(e.kind==Buff::Bleed || e.kind==Buff::Blight || e.kind==Buff::Horror)?"turn_open":"turn_end");
        if(e.origin) put(p,item,"effect_uid",e.origin->origin.uid);
        if(e.requiresGuarded) {
            put(p,item,"requires_guarded",true);
            put(p,item,"active",bool(u.guardedBy));
        }
        if(e.rule && !e.rule->requiredSkill.empty()) put(p,item,"requires_skill",e.rule->requiredSkill);
        effects.PushBack(item,p);
    }
    put(p,x,"effects",std::move(effects));
    return x;
}
V handoff(Pool& p,const Battle& b,const Observation* arrival) {
    const auto& s=arrival?*arrival:b.observe();
    if(!arrival && s.status!=Status::Won && s.status!=Status::Lost && s.status!=Status::Retreated)
        throw Err("not_settleable");
    const auto& source=book().scenes[s.scene];
    auto x=obj(), heroes=array(), order=array(), boundary=obj();
    put(p,x,"schema","battle.transfer/1"); put(p,x,"kernel",kernel); put(p,x,"rules_sha256",book().data);
    put(p,x,"phase",arrival?"arrival":"terminal");
    put(p,x,"v",version); put(p,x,"id",s.id); put(p,x,"seq",s.seq); put(p,x,"battle",s.battle);
    put(p,x,"scenario",source.key); put(p,x,"source_uid",source.encounterOrigin.uid);
    put(p,x,"light_bp",s.lightBP); put(p,x,"persistent_ids",b.admission()!=nullptr);
    if(s.offer) {
        const auto& region=book().expedition.stall.pools[source.region];
        put(p,x,"offer_ref",s.offer->key); put(p,x,"region_level",s.offer->regionLevel);
        put(p,x,"district",region.region); put(p,x,"difficulty",region.difficulty);
        put(p,x,"encounter",source.encounter); put(p,x,"quest",s.offer->type); put(p,x,"length",s.offer->length);
        put(p,x,"surprise",surprises[int(s.surprise)]); put(p,x,"stall_enabled",source.stallEnabled);
    }
    if(!source.groupName.empty()) {
        put(p,x,"group",source.groupName); put(p,x,"quest_id",source.questId);
        if(b.admission()) put(p,x,"surprise",surprises[int(s.surprise)]);
        if(source.requiresEntry) put(p,x,"stall_enabled",source.stallEnabled);
    }
    if(!b.facts64.empty()){auto facts=array();for(auto& f:b.facts64)facts.PushBack(val(p,f),p);put(p,x,"battle_facts",std::move(facts));}
    if(!arrival) {
        put(p,x,"result",outcomes[int(s.status)]);
        bool escaped=std::any_of(b.facts64.begin(),b.facts64.end(),[](auto& f){return f.starts_with("escape:");});
        put(p,x,"reason",escaped?"enemy_escaped":s.status==Status::Won?(s.clock.expeditionScope&&!s.clock.ends?"objective_without_battle":"enemies_defeated"):s.status==Status::Lost?"party_lost":"retreated");
        put(p,x,"terminal_event",Auditor::data(b).eventCount);
    }
    if(!s.clock.uid.empty()){
        auto log=array();
        for(int j=0;j<int(b.admission()->heroes.size());++j){
            const auto& l=s.clock.members[j];
            auto row=obj();
            put(p,row,"uid",b.admission()->uids[j]);put(p,row,"door_entries",l.door);put(p,row,"door_leaves",l.leave);
            put(p,row,"afflictions",l.afflicted);put(p,row,"recoveries",l.recovered);put(p,row,"last_event",l.last);
            log.PushBack(row,p);
        }
        put(p,x,"timeline",s.clock.uid);put(p,x,"occurrences_cumulative",std::move(log));
        put(p,boundary,"clock_end_required",!arrival && s.status==Status::Won);
    }
    put(p,boundary,"settleable",!arrival);
    put(p,boundary,"combat_resolved",!arrival);
    put(p,boundary,"entry_cleanup_applied",s.battle>1);
    put(p,boundary,"cleanup_due_on_next",!arrival && s.status==Status::Won && s.clock.uid.empty());
    if(s.marchEvents>0 && arrival) put(p,boundary,"march_applied",s.marchEvents);
    put(p,boundary,"march_ticks",0); put(p,boundary,"rewards_applied",false);
    put(p,boundary,"campaign_committed",false);
    if(std::any_of(s.units.begin(),s.units.end(),[](const auto& u){return u.id && u.townMask;})) {
        put(p,boundary,"town_clock","campaign");
        put(p,boundary,"town_snapshot_due",!arrival && s.status==Status::Won);
    }
    put(p,x,"boundary",std::move(boundary));
    for(const auto& u:s.units) if(u.id && u.hero()) heroes.PushBack(heroRecord(p,b,u),p);
    for(int rank=1;rank<=4;++rank) for(const auto& u:s.units) if(u.id && u.hero() && u.rank==rank) {
        if(b.admission()) order.PushBack(val(p,b.admission()->uids[u.id-1]),p);
        else order.PushBack(u.id,p);
    }
    put(p,x,"heroes",std::move(heroes)); put(p,x,"order",std::move(order));
    return x;
}

