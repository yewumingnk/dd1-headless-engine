
// Included by load.cpp under the same checked decoder and source table.
Buff persistentStat(string_view name) {
    if(name=="max_hp") return Buff::MaxHp;
    if(name=="dodge_scale") return Buff::DodgeScale;
    if(name=="disease_resist") return Buff::DiseaseResist;
    if(name=="death_resist") return Buff::DeathResist;
    if(name=="resolve_check") return Buff::ResolveBonus;
    if(name=="stress_heal_received") return Buff::ReliefReceived;
    if(name=="trap_resist") return Buff::TrapResist;
    if(name=="stun_chance")return Buff::StunChance;
    if(name=="move_chance")return Buff::MoveChance;
    if(name=="debuff_chance")return Buff::DebuffChance;
    if(name=="damage_received")return Buff::DamageReceived;
    auto b=status(name);
    require(b!=Buff::Mark && b!=Buff::Stun && b!=Buff::Stealth && b!=Buff::Bleed && b!=Buff::Blight &&
              b!=Buff::Recovery && b!=Buff::Blind,"invalid persistent modifier");
    return b;
}
int passiveValue(Buff b,int n) {
    require(n!=0,"zero passive");
    if(b==Buff::Speed) return within(n,-100,100,"speed passive");
    if(b==Buff::MaxHp || b==Buff::DodgeScale) return within(n,-9000,10000,"size passive");
    return within(n,-10000,20000,"passive");
}
void loadResolve(Book& b,const V& root,const V& sources) {
    auto& ctx=get(root,"expedition");
    if(!ctx.HasMember("resolve")) return;
    auto& c=get(ctx,"resolve");
    auto& r=b.expedition.resolve;
    r.enabled=true;
    require(field(c,"mode")=="fresh_campaign" && field(c,"sha256")==field(sources,readText(c,"source").c_str()),
        "unsupported resolve context");
    const auto& survival=get(c,"door_policy");
    require(field(survival,"sha256")==field(sources,readText(survival,"source").c_str()) &&
        field(survival,"other_zero_at_door")=="unresolved" && flag(survival,"heart_replaces_mortality") &&
        flag(survival,"clear_recovery_on_reentry"),"unsupported death's door context");
    r.noRollIfAbsorbed=known<bool>(field(survival,"positive_hit_reduced_to_zero"),
        {{"preserve_hit_without_death_roll",true},{"unresolved",false}});
    r.threshold=integer(c,"threshold",b.p.stress_stop,b.p.stress_stop);
    r.heart=integer(c,"heart_threshold",r.threshold+1,400);
    r.afterHeart=integer(c,"heart_reset",r.threshold,r.heart-1);
    r.afterLoss=integer(c,"virtue_loss_reset",0,r.threshold-1);
    r.relief=integer(c,"relief",1,r.threshold-1);
    r.deactivate=integer(c,"deactivate",0,r.threshold-1);
    r.deathCap=integer(c,"death_resist_max_bp",0,10000);
    r.minimum=integer(c,"minimum_bp",0,10000);
    r.maximum=integer(c,"maximum_bp",r.minimum,10000);
    r.base=integer(c,"onset_bp",r.minimum,r.maximum);
    r.barkPerGap=integer(c,"bark_per_gap",0,100);
    int i=0;
    for(auto& n:rows(c,"gap_bp",7,7)) {
        require(n.IsInt() && (!i?n.GetInt()==0:n.GetInt()>=r.difficulty[i-1]),"resolve gap");
        r.difficulty[i++]=within(n.GetInt(),0,10000,"difficulty");
    }
    i=0;
    for(auto& n:rows(c,"history_increment",4,4)) {
        require(n.IsInt() && (!i?n.GetInt()==0:n.GetInt()>=r.history[i-1]),"history weight");
        r.history[i++]=within(n.GetInt(),0,10000,"history");
    }
    auto effect=[&](const V& row,const char* key) {
        auto name=field(row,key);
        if(name.empty()) return -1;
        auto ix=lookup(b.effects,name);
        const auto& e=b.effects[ix];
        require((e.op==Op::Stress || e.op==Op::Apply) && !e.annotated()
             && e.when!=Trigger::Critical && e.when!=Trigger::Miss,"ambiguous trait operation");
        return ix;
    };
    for(auto& part:rows(c,"recovery",1,8)) {
        auto kind=persistentStat(field(part,"stat"));
        require(!r.recovery[int(kind)],"duplicate heart recovery stat");
        r.recovery[int(kind)]=passiveValue(kind,number(part,"amount"));
        for(auto& src:rows(part,"refs",1,2))
            require(source(src,sources).path=="shared/buffs/base.buffs.json","heart recovery reference");
    }
    r.feedback=effect(c,"virtue_feedback");
    require(r.feedback>=0 && b.effects[r.feedback].op==Op::Stress && b.effects[r.feedback].amount<0
            && b.effects[r.feedback].chance==10000 && !b.effects[r.feedback].self,"invalid onset feedback");
    std::set<string> classes;
    for(auto& s:rows(c,"hero_classes",1,512))
        require(classes.insert(string(str(s))).second,"duplicate hero class");
    std::set<string> refs;
    bool positive=false,negative=false;
    for(auto& entry:rows(c,"traits",2,65536)) {
        Trait t;
        t.origin=source(entry,sources);
        t.exclusive=entry.HasMember("exclusive")&&flag(entry,"exclusive");
        t.indirectRelief=t.exclusive && entry.HasMember("indirect_relief") && flag(entry,"indirect_relief");
        require(t.origin.path=="shared/trait/trait_library.json"||(t.exclusive&&(t.origin.path.ends_with(".trait_library.json")||t.origin.path.ends_with(".quirk_act_outs.json"))),"trait source");
        t.index=int(r.traits.size());
        t.key=readText(entry,"id");
        t.label=readText(entry,"label");
        t.virtue=known<bool>(field(entry,"group"),{{"virtue",true},{"affliction",false}});
        positive|=t.virtue;
        negative|=!t.virtue;
        t.weight=integer(entry,"weight",1,10000);
        for(auto& part:rows(entry,"modifiers",0,int(Buff::Count))) {
            auto kind=persistentStat(field(part,"stat"));
            auto& change=t.adjust[int(kind)];
            require(!change,"duplicate trait stat");
            change=passiveValue(kind,number(part,"amount"));
            if(!t.origin.path.starts_with("dlc/"))for(auto& src:rows(part,"refs",1,2))
                require(source(src,sources).path=="shared/buffs/base.buffs.json"||(t.exclusive&&source(src,sources).path.ends_with(".buffs.json")),"trait modifier source");
        }
        for(auto& item:rows(entry,"start",1,128)) {
            ActOut a;
            auto origin=source(item,sources);
            require(origin.path==t.origin.path && refs.insert(origin.uid).second,"duplicate start action");
            a.line=origin.line;
            a.op=known<Act>(field(item,"op"),{
                {"nothing",Act::None},{"bark_stress",Act::Bark},{"change_pos",Act::Shift},
                {"ignore_command",Act::Ignore},{"random_command",Act::RandomCast},
                {"attack_self",Act::SelfAttack},{"mark_self",Act::Mark},{"attack_friendly",Act::AllyAttack},
                {"stress_heal_self",Act::Soothe},{"stress_heal_party",Act::SootheParty},
                {"buff_random_party_member",Act::Inspire},{"buff_party",Act::InspireParty},
                {"heal_self",Act::Recover},{"consume_item",Act::Consume}});
            a.weight=integer(item,"weight",1,10000);
            a.value=integer(item,"value_bp",-10000,10000);
            a.effect=effect(item,"effect");
            for(auto& h:rows(item,"classes",0,256)) {
                a.classes.emplace_back(str(h));
                require(classes.count(a.classes.back())==1,"trait class filter");
            }
            bool numberRequired=a.op==Act::SelfAttack || a.op==Act::AllyAttack || a.op==Act::Recover;
            require(numberRequired?a.value>0:a.op==Act::Shift?a.value%10000==0:!a.value,"trait action amount");
            if(a.op==Act::Bark || a.op==Act::Soothe || a.op==Act::SootheParty)
                require(a.effect>=0 && b.effects[a.effect].op==Op::Stress &&
                     (b.effects[a.effect].amount>0)==(a.op==Act::Bark),"trait stress effect");
            else if(a.op==Act::Mark || a.op==Act::Inspire || a.op==Act::InspireParty)
                require(a.effect>=0 && b.effects[a.effect].op==Op::Apply,"trait buff effect");
            else require(a.op==Act::AllyAttack || a.effect<0,"unexpected start effect");
            t.turn.push_back(std::move(a));
        }
        for(const auto& u:b.units) if(u.hero) {
            require(std::any_of(t.turn.begin(),t.turn.end(),[&](const auto& a) {
                return a.op==Act::None && a.eligible(u.key);
            }),"missing normal turn");
        }
        for(auto& item:rows(entry,"reactions",0,int(Reaction::Count))) {
            auto op=known<Reaction>(field(item,"op"),{
                {"block_move",Reaction::Move},{"block_heal",Reaction::Heal},{"block_buff",Reaction::Buff},
                {"block_item",Reaction::Item},{"block_combat_retreat",Reaction::Retreat},
                {"comment_self_hit",Reaction::SelfHit},{"comment_self_missed",Reaction::SelfMiss},
                {"comment_ally_hit",Reaction::AllyHit},{"comment_ally_missed",Reaction::AllyMiss},
                {"comment_ally_attack_hit",Reaction::AttackHit},{"comment_ally_attack_missed",Reaction::AttackMiss},
                {"comment_move",Reaction::AfterMove},{"block_effect",Reaction::BlockEffect}});
            auto& f=t.reactions[int(op)];
            auto origin=source(item,sources);
            require(origin.path==t.origin.path && refs.insert(origin.uid).second && !f.line &&
                rows(item,"classes",0,0).Empty() && !number(item,"value_bp"),"ambiguous reaction");
            f.line=origin.line;
            f.chance=integer(item,"weight",1,10000);
            f.effect=effect(item,"effect");
            require(op<Reaction::SelfHit&&f.effect<0?true:f.effect>=0 && b.effects[f.effect].op==Op::Stress,"reaction effect");
        }
        add(r.traits,std::move(t));
    }
    require(positive && negative,"empty resolve group");
}
void loadInitialResolve(Book& b,const V& member,Spawn& a,bool hero,const V& sources) {
    auto& rules=b.expedition.resolve;
    if(!(hero && rules.enabled)) {
        require(!member.HasMember("trait") && !member.HasMember("resolve_bonuses"),"unscoped resolve state");
        return;
    }
    std::set<string> refs;
    for(auto& p:rows(member,"resolve_bonuses",0,32)) {
        auto src=source(p,sources);
        require(src.path=="shared/buffs/base.buffs.json" && refs.insert(src.uid).second,"resolve bonuses");
        a.resolveBonus+=integer(p,"amount",-10000,10000);
    }
    if(member.HasMember("trait")) {
        a.initialTrait=lookup(rules.traits,field(member,"trait"));
        auto& t=rules.traits[a.initialTrait];
        require(t.virtue || a.stress>rules.deactivate,"inactive affliction");
    } else require(a.stress<rules.threshold,"missing initial trait");
}
