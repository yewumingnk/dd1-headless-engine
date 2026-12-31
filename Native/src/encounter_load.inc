// Disease provenance, dispositions and scenario-local inputs. Optional only for
// tables that contain neither a disease effect nor a disease target preference.
void loadDiseases(Book& b,const V& root,const V& sources) {
    if(!b.expedition.enabled || !get(root,"expedition").HasMember("illness")) return;
    const auto& data=get(get(root,"expedition"),"illness");
    auto& r=b.expedition.illness;
    require(field(data,"mode")=="base" && number(data,"schema")==1 && field(data,"sha256")==field(sources,readText(data,"source").c_str()),
        "unverified disease data");
    const auto& options=get(data,"assumptions");
    r.requireUnique=field(options,"at_capacity")=="unique_or_refuse";
    require(field(options,"threshold")=="strictly_above" && field(options,"duplicates")=="exclude_acquired" &&
        (r.requireUnique || field(options,"at_capacity")=="uniform_replaceable") && !number(options,"critical_bonus_bp"),"disease policy");
    r.capacity=integer(data,"max_diseases",1,3);
    r.base=integer(data,"checks_base_bp",1,10000);
    std::unordered_map<string,const V*> passive;
    for(auto& v:rows(data,"buffs",1,512)) {
        auto src=source(v,sources);
        require(src.path=="shared/buffs/base.buffs.json" && passive.emplace(src.uid,&v).second,"disease passive source");
    }
    for(auto& v:rows(data,"diseases",1,256)) {
        Disease d;
        d.index=int(r.entries.size());
        d.key=readText(v,"id");
        d.label=readText(v,"label");
        d.origin=source(v,sources);
        if(d.origin.path.starts_with("dlc/")){
            d.slots=integer(v,"slots",1,r.capacity);d.weight=0;d.replaceable=flag(v,"can_replace");
            for(auto& q:rows(v,"incompatible",0,64))d.incompatible.emplace_back(str(q));
            for(auto& m:rows(v,"modifiers",0,32))d.effects.push_back({persistentStat(field(m,"stat")),number(m,"amount"),-1,readText(m,"refs")});
            add(r.entries,std::move(d));continue;
        }
        require(d.key!="any" && (d.origin.path=="shared/quirk/quirk_library.json" ||
            (d.origin.path=="custom/diseases/"+d.key && d.origin.uid=="disease/custom/"+d.key)),"disease origin");
        for(auto& q:b.expedition.quirks)require(q.key!=d.key,"disease collision");
        d.weight=integer(v,"weight",1,10000);
        d.replaceable=flag(v,"can_replace");
        for(auto& other:rows(v,"incompatible",0,64)) d.incompatible.emplace_back(str(other));
        std::set<string> used;
        for(auto& entry:rows(v,"modifiers",1,32)) {
            auto stat=field(entry,"stat");
            auto cond=field(entry,"condition");
            int threshold=integer(entry,"threshold",0,399);
            bool camp=cond=="in_camp";
            bool thresholded=cond=="stress_above";
            require((camp || thresholded || cond=="always") && (threshold>0)==thresholded,"disease condition");
            string links;std::set<string> parts;
            require(!camp || stat=="healing","invalid camp modifier");
            require(stat!="food_consumption" || cond=="always","invalid food modifier");
            for(auto& ref:rows(entry,"refs",1,4)) {
                auto found=passive.find(string(str(ref)));
                require(found!=passive.end(),"unknown disease modifier");
                const auto& origin=*found->second;
                require(used.insert(found->first).second,"repeated disease source");
                parts.insert(readText(origin,"stat"));
                if(!links.empty())links+="|";
                links+=found->first;
                require(field(origin,"condition")==cond && number(origin,"threshold")==threshold &&
                    (field(origin,"stat")==stat || (stat=="damage" && (field(origin,"stat")=="damage_low" ||
                    field(origin,"stat")=="damage_high"))) &&
                    (camp || number(origin,"amount")==number(entry,"amount")),"disease ability origin");
            }
            if(stat=="damage")require(parts==std::set<string>{"damage_low","damage_high"},"incomplete damage pair");
            if(camp || stat=="food_consumption"){
                require(field(entry,"pending_scope")==(camp?"camp":"food"),"unregistered external disease");
                d.pending.push_back(string(field(entry,"pending_scope"))+":"+links);continue;
            }
            require(!entry.HasMember("pending_scope"),"combat modifier incorrectly deferred");
            auto kind=persistentStat(stat);
            require(!thresholded || (kind!=Buff::MaxHp && kind!=Buff::DodgeScale),"unresolved conditional maximum");
            d.effects.push_back({kind,passiveValue(kind,number(entry,"amount")),thresholded?threshold:-1,links});
        }
        add(r.entries,std::move(d));
    }
}
void loadResistances(Book& b,const V& root,const V& sources) {
    if(!b.expedition.illness.capacity) return;
    for(auto& hero:rows(get(get(root,"expedition"),"illness"),"heroes",1,1024)) {
        auto& actor=b.units[lookup(b.units,field(hero,"id"))];
        require(actor.hero && actor.diseaseResist<0 && source(hero,sources).path==actor.origin.path,
            "invalid disease resistance binding");
        actor.diseaseResist=integer(hero,"disease_resist_bp",0,30000);
    }
    for(auto& actor:b.units) require(!actor.hero || actor.diseaseResist>=0,"missing disease resistance");
}
void loadDiseaseState(Book& b,const V& item,Spawn& u,bool hero) {
    const auto& r=b.expedition.illness;
    if(!r.capacity || !hero) {
        require(!item.HasMember("diseases") && !item.HasMember("excluded_quirks"),"unversioned sickness");
        return;
    }
    if(item.HasMember("excluded_quirks"))
        for(auto& name:rows(item,"excluded_quirks",0,128)) u.exclusions.emplace_back(str(name));
    if(item.HasMember("diseases")) {
        int n=0;
        for(auto& key:rows(item,"diseases",0,r.capacity)) {
            int k=lookup(r.entries,str(key));
            for(auto& x:r.entries[k].incompatible)
                require(std::find(u.exclusions.begin(),u.exclusions.end(),x)==u.exclusions.end(),"incompatible initial disease");
            require(std::find(u.diseases.begin(),u.diseases.end(),k)==u.diseases.end(),"duplicate initial disease");
            u.diseases[n++]=k;
        }
    }
}
void loadStall(Book& b,const V& root,const V& sources) {
    if(!b.expedition.enabled || !get(root,"expedition").HasMember("stall")) return;
    auto& r=b.expedition.stall;
    const auto& config=get(get(root,"expedition"),"stall");
    const auto& p=get(config,"options");
    require(field(config,"sha256")==field(sources,readText(config,"source").c_str()) &&
          field(p,"placement")=="behind_survivors" && field(p,"clear")=="summon_ranks_only_as_needed" &&
          field(p,"initiative")=="next_round" && field(p,"reset")=="after_summon" &&
          field(p,"on_missing")=="quarantine_whole_row","unknown stall policy");
    r.enabled=true;
    r.reset=integer(config,"reset",1,64);
    r.extraWhen=integer(config,"extra_threshold",1,4);
    r.extraRounds=integer(config,"extra_amount",0,32);
    r.extraForTwo=known<bool>(field(p,"extra_round"),{{"unconfirmed_off",false},{"extra_for_two_enemies",true}});
    std::set<int> seen;
    for(auto& item:rows(config,"corpses",0,512)) {
        int id=lookup(b.units,field(item,"id"));
        auto& d=b.units[id];
        require(d.inert && seen.insert(id).second && d.origin.path==source(item,sources).path,"corpse binding");
        d.summonRank=flag(item,"summon_rank");
        // All three checks refer to the same bound modifier: physical
        // presence, a place available for summons, and AI size eligibility.
        if(b.format>=16) {
            const auto& unit=get(root,"units")[static_cast<j::SizeType>(id)];
            const auto& modifier=get(unit,"battle_modifier");
            auto a=source(item,sources),z=source(modifier,sources);
            require(a.uid==z.uid && a.line==z.line && field(item,"unit_uid")==d.origin.uid &&
                    integer(item,"size",1,4)==d.width && d.summonRank==flag(modifier,"can_be_summon_rank") &&
                    flag(item,"does_count_as_monster_size_for_monster_brain")==d.countsForBrain,
                    "inconsistent physical and AI formation references");
        }
    }
    for(int i=0;i<int(b.units.size());++i) require(!b.units[i].inert || seen.count(i),"missing summons rank flag");
    std::set<string> identities;
    for(const auto& v:rows(config,"pools",0,128)) {
        Reinforcements pool;
        pool.key=readText(v,"id"); pool.region=readText(v,"region"); pool.path=readText(v,"source");
        pool.difficulty=integer(v,"difficulty",1,6);
        require(pool.key==pool.region+"."+std::to_string(pool.difficulty) &&
            pool.path=="dungeons/"+pool.region+"/"+pool.key+".mash.darkest" &&
            field(v,"sha256")==field(sources,pool.path.c_str()) && identities.insert(pool.key).second,"pool source");
        pool.total=integer(v,"F",1,1000000);
        int n=integer(v,"count",1,2048),hi=0,last=0;
        for(auto& row:rows(v,"rows",n,n)) {
            Formation f;
            f.origin=source(row,sources);
            require(f.origin.path==pool.path && f.origin.line>last && identities.insert(f.origin.uid).second,
                     "inconsistent pool order");
            last=f.origin.line;
            f.lower=integer(row,"lo",hi,hi);
            hi+=integer(row,"W",1,pool.total);
            f.upper=integer(row,"hi",hi,hi);
            for(auto& part:rows(row,"members",1,4)) {
                auto key=readText(part,"id");
                auto id=readText(part,"unit_uid");
                int size=integer(part,"size",1,4),turns=integer(part,"turns",0,3);
                f.spaces+=size;
                auto it=std::find_if(b.units.begin(),b.units.end(),[&](auto& d){return d.key==key;});
                require(flag(part,"loaded")==bool(it!=b.units.end()),"ambiguous formation member");
                if(it==b.units.end()) { f.unknown.push_back(key); continue; }
                require(!it->hero && !it->inert && it->origin.uid==id && it->defaultKit.size() &&
                    size==it->width && turns==it->baseActions,"unsupported formation member");
                Spawn s{};
                s.kind=int(it-b.units.begin()); s.hp=hpTicks(it->maxHp); s.kit=it->defaultKit;
                f.group.push_back(std::move(s));
            }
            require(f.spaces<=4,"unusable formation");
            pool.draws.push_back(std::move(f));
        }
        require(hi==pool.total,"weight sum or missing region row");
        r.pools.push_back(std::move(pool));
    }
}
void loadOffers(Book& b,const V& root,const V& sources) {
    if(b.format<11) {
        require(!root.HasMember("offers"),"unversioned mission options");
        return;
    }
    std::set<string> keys,pointers;
    for(const auto& item:rows(root,"offers",1,4096)) {
        QuestOffer offer;
        offer.key=readText(item,"ref");
        offer.type=readText(item,"type");
        offer.district=readText(item,"district");
        offer.regionLevel=integer(item,"region_level",0,100);
        offer.length=integer(item,"length",1,3);
        offer.weight=integer(item,"weight",1,1000000);
        offer.pointer=readText(item,"pointer");
        const auto path=readText(item,"source");
        require(path=="campaign/quest/quest.generation.json" &&
            field(sources,path.c_str())==field(item,"sha256") &&
            offer.pointer.starts_with("/generation/type/available_quests_table/") &&
            offer.pointer.find("/generated_quest_table/"+std::to_string(offer.regionLevel)+"/")!=string::npos &&
            keys.insert(offer.key).second && pointers.insert(offer.pointer).second,"unbound quest option");
        auto& pools=b.expedition.stall.pools;
        require(std::any_of(pools.begin(),pools.end(),[&](const auto& p){return p.region==offer.district;}),
            "quest without district table");
        b.offers.push_back(std::move(offer));
    }
}
void loadMission(Book& b,const V& row,Scenario& scene,const V& sources) {
    const auto& r=b.expedition.stall;
    if(!r.enabled) {
        require(b.format<11 && !row.HasMember("mission"),"mission without regions");
        return;
    }
    const auto& v=get(row,"mission");
    auto mode=field(v,"mode");
    if(b.format>=11) require(mode=="source_group","missing mission source");
    if(mode=="unassigned") { require(v.MemberCount()==1,"no implicit region"); return; }
    scene.region=lookup(r.pools,field(v,"pool"));
    scene.sensitivity=mode=="sensitivity";
    if(scene.sensitivity) { require(v.MemberCount()==2,"ambiguous projected region"); return; }
    unsigned scope=v.HasMember("quest")?4u:3u;
    if(v.HasMember("uses_offer")) {
        require(b.format>=11 && !v.HasMember("quest") && flag(v,"uses_offer"),"ambiguous mission basis");
        scene.usesOffer=true;
        ++scope;
    }
    if(v.HasMember("stall_enabled") || v.HasMember("requires_entry")) {
        require(b.format>=8 && (v.HasMember("quest") || scene.usesOffer),"unversioned mission controls");
        scene.requiresEntry=flag(v,"requires_entry");
        scene.stallEnabled=flag(v,"stall_enabled");
        scope+=2;
    }
    require(mode=="source_group" && v.MemberCount()==scope,"mission basis");
    const auto& formation=get(v,"origin");
    scene.encounterOrigin=source(formation,sources);
    scene.encounter=readText(formation,"kind");
    const bool named=scene.encounter=="named";
    if(b.format>=11) require(scene.requiresEntry && (scene.usesOffer!=named) &&
        (!scene.usesOffer || scene.stallEnabled),"unbound dynamic mission");
    if(named) {
        require(b.format>=8 && v.HasMember("quest"),"named group requires a quest");
        scene.groupName=readText(formation,"name");
    } else require(!formation.HasMember("name"),"unexpected group name");
    // A separate source namespace keeps composed groups distinct from the district's original mash.
    const auto& origin=scene.encounterOrigin;
    const bool custom=origin.path.starts_with("custom/formations/") &&
        origin.path.ends_with(".jsonl") && origin.path.find("..")==string::npos &&
        scene.usesOffer && !named && origin.uid.starts_with("formation/custom/");
    require((custom || (origin.path==r.pools[scene.region].path && !origin.uid.starts_with("formation/custom/"))) &&
        (scene.encounter=="hall" || scene.encounter=="room" || named),"unsupported formation origin");
    for(const auto& item:r.pools[scene.region].draws)
        require((custom || item.origin.line!=scene.encounterOrigin.line) && item.origin.uid!=scene.encounterOrigin.uid,
                "entry formation cannot cite a stall row");
    if(v.HasMember("quest")) {
        const auto& quest=get(v,"quest");
        const auto& pool=r.pools[scene.region];
        const bool scripted=quest.HasMember("id");
        const bool plot=scripted && field(quest,"source")=="campaign/quest/quest.plot_quests.json";
        if(plot) require(scene.requiresEntry && named,"plot must use a deployed party and named origin");
        const char* path=plot?"campaign/quest/quest.plot_quests.json":
            scripted?"scripts/starting_save/persist.raid.json":"campaign/quest/quest.generation.json";
        if(scripted) {
            require(b.format>=8,"unversioned quest identity");
            scene.questId=readText(quest,"id");
        }
        require(quest.MemberCount()==(scripted?7u:6u) && field(quest,"district")==pool.region &&
                integer(quest,"difficulty",1,6)==pool.difficulty &&
                field(quest,"source")==path && field(quest,"sha256")==field(sources,path),
                "quest origin or difficulty mismatch");
        scene.quest=readText(quest,"type");
        scene.length=integer(quest,"length",1,3);
    }
    auto n=scene.enemies.size();
    int i=0;
    for(const auto& x:rows(formation,"types",n,n))
        require(str(x)==b.units[scene.enemies[i++].kind].key,"initial group mismatch");
}
