
// Static additions are constrained at decode time. The hot path never reads campaign files.
Buff persistentStat(string_view name);
int passiveValue(Buff b,int n);
std::vector<Quirk::Modifier> readModifiers(const Book& b,const V& item,const V& sources,bool quirk=false) {
    std::vector<Quirk::Modifier> result;
    std::set<std::tuple<Buff,string,int,string>> used;
    for(const auto& mod:rows(item,"modifiers",0,32)) {
        Buff stat=persistentStat(field(mod,"stat"));
        if(item.HasMember("source")&&field(item,"source").starts_with("dlc/")&&mod.HasMember("gear_rule")){
            Quirk::Modifier m{stat,passiveValue(stat,number(mod,"amount"))};
            auto r=readText(mod,"gear_rule");int n=number(mod,"threshold");
            m.refs=readText(mod,"refs");m.inverse=flag(mod,"inverse");m.subject=readText(mod,"subject",true);m.need=n;
            if(mod.HasMember("pair"))m.pair=readText(mod,"pair");
            if(r=="in_rank")m.atRank=n+1;
            else if(r=="at_deaths_door")m.atDoor=true;
            else if(r=="hpabove")m.hpAbove=n;
            else if(r=="hpbelow")m.hpBelow=n;
            else if(r=="stress_above")m.stressAbove=n*100;
            else if(r=="stress_below"){m.stressAbove=n*100-1;m.inverse=!m.inverse;}
            else if(r=="lightabove")m.aboveBP=n*100;
            else if(r=="lightbelow")m.belowBP=n*100;
            else if(r=="firstroundonly")m.firstOnly=true;
            else if(r!="always"){m.gate=r;if(r=="rangedonly"||r=="meleeonly")m.subject=r.substr(0,r.size()-4);}
            result.push_back(m);continue;
        }
        if(mod.HasMember("gear_rule")){
            require(!quirk && item.HasMember("hero_class_requirements") && mod.MemberCount()==7,"equipment context");
            auto r=readText(mod,"gear_rule"),sub=readText(mod,"subject",true);
            int n=integer(mod,"threshold",0,10000);
            Quirk::Modifier m{stat,passiveValue(stat,number(mod,"amount"))};
            m.refs=readText(mod,"refs");
            require(!m.refs.empty(),"gear provenance");
            require(stat!=Buff::MaxHp || r=="always","recursive gear");
            m.inverse=flag(mod,"inverse") && r!="firstroundonly";
            if(r=="firstroundonly"){m.firstOnly=true;m.later=flag(mod,"inverse");}
            else if(r=="in_rank")m.atRank=n+1;
            else if(r=="at_deaths_door")m.atDoor=true;
            else if(r=="hpabove")m.hpAbove=n;
            else if(r=="hpbelow")m.hpBelow=n;
            else if(r=="lightabove")m.aboveBP=n;
            else if(r=="lightbelow")m.belowBP=n;
            else if(r=="in_dungeon")m.district=sub;
            else if(r=="monsterSize" || r=="monsterType" || r=="meleeonly" || r=="rangedonly" || r=="actorStatus" || r=="skill" || r=="outgoing" || r=="mode_stress"){
                require(!sub.empty(),"scope subject");
                m.gate=r;m.subject=sub;
            }else require(r=="always","unsupported item trigger");
            result.push_back(std::move(m));continue;
        }
        if(b.format<10) require(stat==Buff::Damage || stat==Buff::StunResist || stat==Buff::Speed,"unknown passive stat");
        else switch(stat) {
            case Buff::Damage: case Buff::Speed: case Buff::Dodge: case Buff::Precision: case Buff::Protection:
            case Buff::Crit: case Buff::MaxHp: case Buff::StunResist: case Buff::BlightResist: case Buff::BleedResist:
            case Buff::MoveResist: case Buff::DebuffResist: case Buff::DeathResist: case Buff::DiseaseResist:
            case Buff::PoisonChance: case Buff::BleedChance: case Buff::Healing: case Buff::HealingReceived: break;
            case Buff::ReliefReceived:require(quirk && field(mod,"rule")=="always","unsupported relief gate");break;
            case Buff::StressHealing: case Buff::StressReceived: case Buff::ResolveBonus: break;
            default:throw Err("unsupported persistent item modifier");
        }
        int amount=passiveValue(stat,number(mod,"amount"));
        auto gate=field(mod,"rule");
        int threshold=integer(mod,"threshold_bp",0,10000);
        const bool contextual=b.format>=17 && quirk && stat!=Buff::MaxHp;
        bool ranged=gate=="meleeonly"||gate=="rangedonly";
        bool versus=gate=="monsterType", census=gate=="monster_type_count_min";
        bool scoped=contextual && (ranged||versus||census);
        const bool region=gate=="in_dungeon";
        string district=region?readText(mod,"district"):"";
        require(mod.MemberCount()==(region||scoped?6u:5u),"unexpected passive data");
        if(region) require(!district.empty() && district.size()<=128,"empty passive location");
        require(scoped || (gate=="always" && threshold==0) ||
            (contextual && (gate=="hpbelow" || gate=="stress_above" ||
              ((region || gate=="firstroundonly") && !threshold))) ||
            (b.format<10 && gate=="lightabove" && stat==Buff::Damage) ||
            (b.format>=10 && stat!=Buff::MaxHp && (gate=="lightabove" || gate=="lightbelow")),
            "unsupported passive trigger");
        const int parts=stat==Buff::Damage?2:1;
        std::set<string> refs;
        for(const auto& row:rows(mod,"refs",parts,parts)) {
            auto origin=source(row,sources);
            require(origin.path=="shared/buffs/base.buffs.json" && refs.insert(origin.uid).second &&
                !readText(row,"id").empty(),"unbound passive stat");
        }
        int lo=gate=="lightabove"?threshold:-1,hi=gate=="lightbelow"?threshold:-1;
        require(used.emplace(stat,string(gate),threshold,scoped?readText(mod,"subject"):district).second,"repeated passive condition");
        Quirk::Modifier m{stat,amount,lo,hi};
        if(scoped){
            m.gate=string(gate);m.subject=readText(mod,"subject");m.need=threshold;
            require(!m.subject.empty() && (census?(stat==Buff::StressReceived && threshold>=1 && threshold<=4):
              (!threshold && (stat==Buff::Damage || stat==Buff::Precision || stat==Buff::Crit))),"bad scoped modifier");
            if(ranged)require(m.subject+"only"==gate,"wrong skill scope");
        }
        if(gate=="hpbelow") m.hpBelow=threshold;
        if(gate=="stress_above") m.stressAbove=threshold;
        m.firstOnly=gate=="firstroundonly";
        m.district=std::move(district);
        result.push_back(std::move(m));
    }
    return result;
}
void loadTown(Book& b,const V& root,const V& sources) {
    if(!b.expedition.enabled) return;
    const auto& ex=get(root,"expedition");
    if(b.format<12) {
        require(!ex.HasMember("town_effects"),"unversioned town effects");
        return;
    }
    std::set<string> seen,keys;
    std::set<std::pair<string,string>> pointers;
    for(const auto& item:rows(ex,"town_effects",1,32)) {
        TownEffect t;
        t.key=readText(item,"id");
        auto path=readText(item,"source");
        require(field(item,"clock")=="campaign" &&
            (path=="campaign/town/buildings/abbey/abbey.building.json" ||
             path=="campaign/town/buildings/tavern/tavern.building.json") &&
             field(sources,path.c_str())==field(item,"sha256") &&
             readText(item,"pointer").starts_with("/activities/") && !readText(item,"activity").empty(),
             "unbound facility option");
        std::set<string> required;
        for(const auto& id:rows(item,"ids",1,16)) {
            string key(str(id));
            require(!key.empty() && seen.insert(key).second,"ambiguous town id");
            t.ids.push_back(key);
            required.insert(key);
        }
        t.effects=readModifiers(b,item,sources);
        for(const auto& mod:rows(item,"modifiers",1,16)) {
            require(field(mod,"rule")=="always","town conditional");
            for(const auto& row:rows(mod,"refs",1,2))
                require(required.erase(readText(row,"id"))==1,"unexpected source in facility effect");
        }
        require(required.empty(),"incomplete facility group");
        require(keys.insert(t.key).second && pointers.emplace(path,readText(item,"pointer")).second,
                "duplicated town option");
        b.expedition.town.push_back(std::move(t));
    }
}
void loadQuirks(Book& b,const V& root,const V& sources) {
    if(!b.expedition.enabled) return;
    const auto& ex=get(root,"expedition");
    if(b.format<10) {
        require(!ex.HasMember("trinkets") && !ex.HasMember("quirk_conflicts"),"unversioned trinkets or exclusions");
        if(!ex.HasMember("quirks")) return;
    }
    require(b.format>=8 && b.schema>=5,"quirks need environment bindings");
    for(const auto& item:rows(ex,"quirks",0,512)) {
        Quirk q;
        q.key=readText(item,"id");if(item.HasMember("negative")){q.negative=flag(item,"negative");q.missStress=number(item,"miss_stress");} q.origin=source(item,sources);
        require((q.origin.path.starts_with("dlc/") || (q.origin.path=="shared/quirk/quirk_library.json" && q.origin.uid=="quirk/base/"+q.key) ||
                 (q.origin.path.starts_with("custom/quirks/") && q.origin.uid=="quirk/custom/"+q.key)) &&
            readText(item,"pointer").starts_with("/quirks/"),"unbound quirk");
        q.effects=readModifiers(b,item,sources,true);
        if(item.HasMember("in_corridor"))q.inHall=integer(item,"in_corridor",-10000,10000);
        if(item.HasMember("walking_backwards"))q.backing=integer(item,"walking_backwards",-10000,10000);
        if(item.HasMember("miss_convert"))q.missConvert=integer(item,"miss_convert",1,10000);
        require(q.origin.path.starts_with("dlc/") || ((!q.effects.empty()||q.missConvert)&&!item.HasMember("external_scope")) ||
            (q.effects.empty()&&q.origin.path=="shared/quirk/quirk_library.json"&&item.HasMember("external_scope")&&
             !readText(item,"external_scope").empty()),"unclassified empty quirk");
        add(b.expedition.quirks,std::move(q));
    }
    if(b.format<10) return;
    for(const auto& row:rows(ex,"quirk_conflicts",0,512)) {
        int i=lookup(b.expedition.quirks,field(row,"id"));
        auto& links=b.expedition.quirks[i].excludes;
        require(links.empty(),"duplicate conflict list");
        for(const auto& ref:rows(row,"excludes",1,512)) {
            int n=lookup(b.expedition.quirks,str(ref));
            require(n!=i && std::find(links.begin(),links.end(),n)==links.end(),"self or repeated conflict");
            links.push_back(n);
        }
    }
}
void loadTrinkets(Book& b,const V& root,const V& sources) {
    if(b.format<10) return;
    if(root.HasMember("equipment_slots"))for(auto& u:b.units)if(u.hero)
        u.trinketSlots=integer(get(root,"equipment_slots"),u.key.c_str(),0,1024);
    require(field(root,"light")=="dynamic","fixed light passive context");
    for(const auto& item:rows(get(root,"expedition"),"trinkets",1,4096)) {
        Trinket t;
        t.key=readText(item,"id"); t.origin=source(item,sources);
        require((t.origin.path=="trinkets/base.entries.trinkets.json" || t.origin.path.starts_with("custom/trinkets/") || ((t.origin.path.starts_with("dlc/")||t.origin.path.starts_with("mods/")||t.origin.path.starts_with("trinkets/"))&&t.origin.path.ends_with(".entries.trinkets.json"))) && readText(item,"pointer").starts_with("/entries/"),
            "unsupported trinket source");
        t.limit=integer(item,"limit",0,1000000);
        for(const auto& wearer:rows(item,"hero_class_requirements",0,64)) {
            int k=lookup(b.units,str(wearer));
            require(b.units[k].hero && std::find(t.classes.begin(),t.classes.end(),k)==t.classes.end(),"invalid class restriction");
            t.classes.push_back(k);
        }
        auto hooks=[&](const char* name,auto& dest){if(item.HasMember(name))for(auto& v:rows(item,name,0,b.effects.size()))dest.push_back(lookup(b.effects,str(v)));};
        if(item.HasMember("hooks")){
          t.pair=readText(item,"pair",true);t.charges=number(item,"charges");t.protect=flag(item,"protect");
          auto& all=get(item,"hooks");
          for(auto f=all.MemberBegin();f!=all.MemberEnd();++f)
           for(auto& a:f->value.GetArray())t.hooks[f->name.GetString()].push_back(lookup(b.effects,str(a)));
        }
        hooks("was_hit",t.injured);hooks("kill_performer",t.killed);hooks("attack_skill",t.attacked);
        t.effects=readModifiers(b,item,sources);
        add(b.expedition.trinkets,std::move(t));
    }
}
// Verify the projection against the pinned base-game fields before accepting a UID.
// Verify canonical percent notation including fractional basis-point values.
void loadGear(Book& b,const V& root,const V& sources) {
    if(b.format<9) {
        require(!root.HasMember("gear"),"unversioned gear");
        return;
    }
    vector<vector<int>> byUnit;
    for(auto& u:b.units) byUnit.emplace_back(u.hero?u.weapons+u.armours:0,-1);
    for(const auto& x:rows(root,"gear",1,20480)) {
        Equipment g;
        g.origin=source(x,sources);
        g.key=readText(x,"id");
        g.owner=lookup(b.units,field(x,"owner"));
        const auto& def=b.units[g.owner];
        g.slot=known<int>(field(x,"slot"),{{"weapon",0},{"armour",1}});
        g.level=integer(x,"level",0,(g.slot?def.armours:def.weapons)-1);
        require(def.hero && def.origin.uid==field(x,"owner_uid") && g.origin.path==def.origin.path &&
            ((g.origin.path.starts_with("mods/") && !g.key.empty()) || g.key==def.key+"_"+readText(x,"slot")+"_"+std::to_string(g.level)),"equipment owner or tier");
        int& key=byUnit[g.owner][g.slot*def.weapons+g.level];
        require(key==-1 && b.gearByRef.emplace(g.origin.uid,int(b.gear.size())).second,"repeated equipment identity");
        key=int(b.gear.size());
        const auto& stats=get(x,"stats");
        const auto& attrs=get(x,"attributes");
        require(attrs.IsObject() && attrs.MemberCount()==(g.level?6u:5u) &&
            stats.IsObject() && stats.MemberCount()==(g.slot?4u:5u),"equipment field count");
        auto check=[&](const char* k,const string& value) {
            require(str(rows(attrs,k,1,1)[0])==value,"equipment projection "+g.key+" "+k);
        };
        auto numeric=[&](const char* k,int n){check(k,std::to_string(n));};
        auto percent=[&](const char* k,int n) {
            auto digits=std::to_string(100+std::abs(n)%100).substr(1);
            while(!digits.empty()&&digits.back()=='0')digits.pop_back();
            check(k,(n<0?"-":string())+std::to_string(std::abs(n)/100)+(digits.empty()?"":"."+digits)+"%");
        };
        check("name",g.key);
        if(g.level) numeric("upgradeRequirementCode",g.level-1);
        g.speed=integer(stats,"speed",-100,100);
        numeric("spd",g.speed);
        if(g.slot==0) {
            g.low=integer(stats,"low",1,1000);
            g.high=integer(stats,"high",g.low,1000);
            g.crit=integer(stats,"crit",0,10000);
            g.acc=integer(stats,"acc",0,0);
            const auto dmg=rows(attrs,"dmg",2,2);
            require(str(dmg[0])==std::to_string(g.low) && str(dmg[1])==std::to_string(g.high),"equipment damage");
            percent("crit",g.crit); percent("atk",g.acc);
            if(!g.level) require(g.origin.uid==def.weaponRef && g.key==def.weapon && g.low==def.low &&
                g.high==def.high && g.crit==def.crit,"baseline weapon");
        } else {
            g.maxHp=integer(stats,"max_hp",1,10000);
            g.dodge=integer(stats,"dodge",-10000,30000);
            g.protection=integer(stats,"protection",0,0);
            numeric("hp",g.maxHp); percent("def",g.dodge); numeric("prot",0);
            if(!g.level) require(g.origin.uid==def.armourRef && g.key==def.armour && g.maxHp==def.maxHp &&
                g.dodge==def.dodge && g.protection==def.prot,"baseline armour");
        }
        b.gear.push_back(std::move(g));
    }
    for(size_t i=0;i<b.units.size();++i) if(b.units[i].hero) {
        const auto& a=byUnit[i];
        require(std::find(a.begin(),a.end(),-1)==a.end(),"incomplete equipment");
        require(b.gear[a[0]].speed+b.gear[a[b.units[i].weapons]].speed==b.units[i].speed,"baseline speed");
    }
}
void loadOriginClass(const Book& b,const V& v,const V& sources,Definition& d) {
    if(d.hero || b.format<8) {
        require(!v.HasMember("size") && !v.HasMember("size_ref") && !v.HasMember("base_class"),"unversioned geometry");
        return;
    }
    d.width=integer(v,"size",1,2);
    d.baseClass=readText(v,"base_class");
    auto sizeRef=source(get(v,"size_ref"),sources);
    require(sizeRef.path==d.origin.path && ((d.origin.path.starts_with("mods/") && d.origin.path.ends_with(".info.darkest")) || d.origin.path=="monsters/"+d.baseClass+"/"+d.key+"/"+d.key+".info.darkest"),
        "base class or size reference");
}
