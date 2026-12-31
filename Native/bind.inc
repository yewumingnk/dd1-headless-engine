void bind64(Book& b){
 string raw64;
 #include "payload.inc"
 auto data=parse(raw64,true);
 char layers71[1024]={};
 require(GetEnvironmentVariableA("DD_MODULES71",layers71,1024)<1024,"module capacity");
 string active71=layers71;
 auto append71=[&](const string& raw){
    auto extra=parse(raw,true);
    for(auto name:{"units","skills","groups","fx"})for(auto& x:extra[name].GetArray()){
        V row;row.CopyFrom(x,data.GetAllocator());data[name].PushBack(row,data.GetAllocator());
    }
 };
 #include "native.inc"
 require(b.data==field(data,"parent"),"candidate parent");
 auto str64=[](const V& v){return string(v.GetString());};
 auto src=[&](const V& v){return Source{str64(v[0]),str64(v[1]),v[2].GetInt()};};
 auto txt=[](const V& v,const char*k){return v.HasMember(k)?string(v[k].GetString()):string{};};
 auto num=[](const V& v,const char*k,int z=0){return v.HasMember(k)?int(v[k].GetDouble()):z;};
 auto yes=[](const V& v,const char*k,bool z=false){return v.HasMember(k)?v[k].GetBool():z;};
 auto idx=[&](string id){return id.empty()?-1:lookup(b.units,id);};
 for(auto& x:rows(data,"units",113,240)){
    Definition u;u.key=u.label=str64(x[0]);u.origin=src(x[1]);u.baseClass=u.key.substr(0,u.key.size()-2);
    u.brain={str64(x[2]),x.Size()>19?str64(x[19]):"raid/ai/base.monster_brains.json",0};
    auto& s=x[3];u.maxHp=s[0].GetInt();u.speed=s[1].GetInt();u.dodge=s[2].GetInt();u.prot=s[3].GetInt();
    u.stunResist=s[4].GetInt();u.blightResist=s[5].GetInt();u.bleedResist=s[6].GetInt();u.debuffResist=s[7].GetInt();u.moveResist=s[8].GetInt();
    if(x.Size()==32 && x[31].IsArray() && x[31].Size()==3){
        auto& flags=x[x.Size()-1];u.stallCounts=flags[0].GetBool();u.stallAccelerates=flags[1].GetBool();u.stallDisabled=flags[2].GetBool();
    }
    u.width=x[4].GetInt();u.baseActions=x[5].GetInt();u.trackTurns=true;u.special=true;
    for(auto& tag:x[6].GetArray())u.tags.push_back(str64(tag));
    u.link=str64(x[7]);u.pool=str64(x[8]);u.lifetime=x[12].GetInt();u.inert=u.baseClass=="corpse_large";
    if(u.inert){u.summonRank=true;u.randomEligible=false;}
    u.drain=x[15].GetInt();u.carry=x[16].GetInt();u.deathBase=str64(x[17]);u.deathAmount=x[18].GetInt();
    require(u.width>0&&u.width<=4&&u.baseActions>=0&&u.baseActions<=4&&u.maxHp>0,"actor dimensions");
    for(auto& r:x[13].GetArray()){
        auto& d=r["data"];u.triggers.push_back({txt(r,"type"),txt(d,"combat_skill_id_override"),txt(d,"ally_base_class_id"),txt(d,"last_combat_skill_id"),yes(d,"is_round_start"),yes(d,"is_round_finish"),num(d,"monsters_min"),num(d,"monsters_max",4),num(d,"monsters_size_limit",4),num(d,"ally_count_min"),num(d,"ally_count_max",4),num(d,"heroes_min"),num(d,"heroes_max",4),d.HasMember("health_ratio_threshold")?int(d["health_ratio_threshold"].GetDouble()*10000+0.5):0,num(d,"round_min"),yes(d,"is_under_threshold",true),txt(d,"trinket_id")});
        if(d.HasMember("actor_dot_entry_id")){
            auto& h=u.triggers.back();h.dot=txt(d,"actor_dot_entry_id");h.post=yes(d,"is_post_turn");
            h.dotMin=num(d,"actor_dot_count_min");h.dotMax=num(d,"actor_dot_count_max");
            h.heroes=yes(d,"count_heroes");h.monsters=yes(d,"count_monsters");
            h.minLife=int(d["performer_health_ratio_min"].GetDouble()*10000+.5);
            h.maxLife=int(d["performer_health_ratio_max"].GetDouble()*10000+.5);
        }
    }
    if(x.Size()>21){u.initial=str64(x[21]);for(auto& k:x[20].GetArray())u.modes.try_emplace(str64(k));}
    b.units.push_back(std::move(u));
 }
 b.units.at(idx("ancestor_flawed_D")).link="ancestor_small";
 b.units.at(idx("ancestor_nebula_D")).link="ancestor_big";
 b.units.at(idx("ancestor_perfect_D")).link="ancestor_small";
 b.units.at(idx("bloated_corpse_A")).link="siren";
 b.units.at(idx("bloated_corpse_B")).link="siren";
 b.units.at(idx("bloated_corpse_C")).link="siren";
 b.units.at(idx("brigand_barrel_D")).link="brigand_sapper";
 b.units.at(idx("brigand_blood_A")).link="brigand_cannon";
 b.units.at(idx("brigand_blood_B")).link="brigand_cannon";
 b.units.at(idx("brigand_blood_C")).link="brigand_cannon";
 b.units.at(idx("brigand_cutthroat_A")).link="brigand_cannon";
 b.units.at(idx("brigand_cutthroat_B")).link="brigand_cannon";
 b.units.at(idx("brigand_cutthroat_C")).link="brigand_cannon";
 b.units.at(idx("brigand_fuseman_A")).link="brigand_cannon";
 b.units.at(idx("brigand_fuseman_B")).link="brigand_cannon";
 b.units.at(idx("brigand_fuseman_C")).link="brigand_cannon";
 b.units.at(idx("brigand_fusilier_A")).link="brigand_cannon";
 b.units.at(idx("brigand_fusilier_B")).link="brigand_cannon";
 b.units.at(idx("brigand_fusilier_C")).link="brigand_cannon";
 b.units.at(idx("brigand_raider_D")).link="brigand_sapper";
 b.units.at(idx("cauldron_empty_A")).link="hag";
 b.units.at(idx("cauldron_empty_B")).link="hag";
 b.units.at(idx("cauldron_empty_C")).link="hag";
 b.units.at(idx("cauldron_full_A")).link="hag";
 b.units.at(idx("cauldron_full_B")).link="hag";
 b.units.at(idx("cauldron_full_C")).link="hag";
 b.units.at(idx("collector_battle_A")).link="collector";
 b.units.at(idx("collector_battle_B")).link="collector";
 b.units.at(idx("collector_battle_C")).link="collector";
 b.units.at(idx("collector_protect_A")).link="collector";
 b.units.at(idx("collector_protect_B")).link="collector";
 b.units.at(idx("collector_protect_C")).link="collector";
 b.units.at(idx("collector_shaman_A")).link="collector";
 b.units.at(idx("collector_shaman_B")).link="collector";
 b.units.at(idx("collector_shaman_C")).link="collector";
 b.units.at(idx("drowned_anchor_A")).link="drowned_captain";
 b.units.at(idx("drowned_anchor_B")).link="drowned_captain";
 b.units.at(idx("drowned_anchor_C")).link="drowned_captain";
 b.units.at(idx("drowned_anchored_A")).link="drowned_captain";
 b.units.at(idx("drowned_anchored_B")).link="drowned_captain";
 b.units.at(idx("drowned_anchored_C")).link="drowned_captain";
 b.units.at(idx("fishman_crabby_A")).link="siren";
 b.units.at(idx("fishman_crabby_B")).link="siren";
 b.units.at(idx("fishman_crabby_C")).link="siren";
 b.units.at(idx("fishman_harpoon_A")).link="siren";
 b.units.at(idx("fishman_harpoon_B")).link="siren";
 b.units.at(idx("fishman_harpoon_C")).link="siren";
 b.units.at(idx("fishman_shaman_A")).link="siren";
 b.units.at(idx("fishman_shaman_B")).link="siren";
 b.units.at(idx("fishman_shaman_C")).link="siren";
 b.units.at(idx("gargoyle_A")).link="necromancer";
 b.units.at(idx("gargoyle_B")).link="necromancer";
 b.units.at(idx("gargoyle_C")).link="necromancer";
 b.units.at(idx("jellyfish_A")).link="siren";
 b.units.at(idx("jellyfish_B")).link="siren";
 b.units.at(idx("jellyfish_C")).link="siren";
 b.units.at(idx("nest_A")).link="crow";
 b.units.at(idx("nest_B")).link="crow";
 b.units.at(idx("nest_C")).link="crow";
 b.units.at(idx("octotank_A")).link="siren";
 b.units.at(idx("octotank_B")).link="siren";
 b.units.at(idx("octotank_C")).link="siren";
 b.units.at(idx("pew_large_A")).link="prophet";
 b.units.at(idx("pew_large_B")).link="prophet";
 b.units.at(idx("pew_large_C")).link="prophet";
 b.units.at(idx("pew_medium_A")).link="prophet";
 b.units.at(idx("pew_medium_B")).link="prophet";
 b.units.at(idx("pew_medium_C")).link="prophet";
 b.units.at(idx("pew_small_A")).link="prophet";
 b.units.at(idx("pew_small_B")).link="prophet";
 b.units.at(idx("pew_small_C")).link="prophet";
 b.units.at(idx("skeleton_arbalist_A")).link="necromancer";
 b.units.at(idx("skeleton_arbalist_B")).link="necromancer";
 b.units.at(idx("skeleton_arbalist_C")).link="necromancer";
 b.units.at(idx("skeleton_bearer_A")).link="necromancer";
 b.units.at(idx("skeleton_bearer_B")).link="necromancer";
 b.units.at(idx("skeleton_bearer_C")).link="necromancer";
 b.units.at(idx("skeleton_captain_A")).link="necromancer";
 b.units.at(idx("skeleton_captain_B")).link="necromancer";
 b.units.at(idx("skeleton_captain_C")).link="necromancer";
 b.units.at(idx("skeleton_common_A")).link="necromancer";
 b.units.at(idx("skeleton_common_B")).link="necromancer";
 b.units.at(idx("skeleton_common_C")).link="necromancer";
 b.units.at(idx("skeleton_courtier_A")).link="necromancer";
 b.units.at(idx("skeleton_courtier_B")).link="necromancer";
 b.units.at(idx("skeleton_courtier_C")).link="necromancer";
 b.units.at(idx("skeleton_defender_A")).link="necromancer";
 b.units.at(idx("skeleton_defender_B")).link="necromancer";
 b.units.at(idx("skeleton_defender_C")).link="necromancer";
 b.units.at(idx("skeleton_militia_A")).link="necromancer";
 b.units.at(idx("skeleton_militia_B")).link="necromancer";
 b.units.at(idx("skeleton_militia_C")).link="necromancer";
 b.units.at(idx("skeleton_spear_A")).link="necromancer";
 b.units.at(idx("skeleton_spear_B")).link="necromancer";
 b.units.at(idx("skeleton_spear_C")).link="necromancer";
 b.units.at(idx("snail_urchin_A")).link="siren";
 b.units.at(idx("snail_urchin_B")).link="siren";
 b.units.at(idx("snail_urchin_C")).link="siren";
 for(auto& x:rows(data,"units")){
    auto& u=b.units[idx(str64(x[0]))];int next=idx(str64(x[9]));
    if(next>=0 && b.units[next].inert)u.replacement=next;else u.phase=next;
    u.full=idx(str64(x[10]));u.empty=idx(str64(x[11]));
    for(auto& v:x[14].GetArray())u.forms.push_back({idx(str64(v[0])),v[1].GetInt(),v[2].GetInt()});
 }
 std::unordered_map<string,int> fx;
 for(auto& x:rows(data,"fx")){
    EffectRule e;e.key=str64(x[0]);e.origin=src(x[1]);e.fn=str64(x[3]);e.amount=x[4].GetInt();
    e.op=known<Op>(str64(x[2]),{{"Apply",Op::Apply},{"Mode",Op::Mode},{"Cure",Op::Cure},{"Counter",Op::Counter},{"Hurt",Op::Hurt},{"Reveal",Op::Reveal},{"Transfer",Op::Transfer},{"Modifier",Op::Modifier},{"Guard",Op::Guard},{"ClearGuard",Op::ClearGuard},{"Summon",Op::Summon},{"Heal",Op::Heal},{"Stress",Op::Stress},{"Shuffle",Op::Shuffle},{"Shift",Op::Shift},{"Light",Op::Light},{"Unmark",Op::Unmark},{"Disease",Op::Disease}});
    e.resist=known<Resist>(str64(x[6]),{{"None",Resist::None},{"Bleed",Resist::Bleed},{"Blight",Resist::Blight},{"Stun",Resist::Stun},{"Move",Resist::Move},{"Debuff",Resist::Debuff}});
    e.turns=x[7].GetInt();e.battleLong=e.turns<0;e.chance=x[8].GetInt();e.self=x[9].GetBool();e.once=x[10].GetBool();e.queued=x[11].GetBool();e.afterDeath=x[12].GetBool();
    e.when=x[13].GetBool()?(x[14].GetBool()?Trigger::Attempt:Trigger::Miss):Trigger::Hit;
    e.partyShuffle=x[15].GetBool();e.summonCount=x[16].GetInt();
    e.clearGuarding=x[18].GetBool();e.clearGuarded=x[19].GetBool();
    if(e.op==Op::Modifier){e.when=Trigger::BeforeDamage;e.status="tagged";}
    bool first=true;
    for(auto& a:x[5].GetArray()){
       auto k=known<Buff>(str64(a[0]),{{"Wild",Buff::Wild},{"ShuffleTick",Buff::ShuffleTick},{"Bleed",Buff::Bleed},{"Stealth",Buff::Stealth},{"Dodge",Buff::Dodge},{"Hot",Buff::Hot},{"HealingReceived",Buff::HealingReceived},{"BlightResist",Buff::BlightResist},{"StunResist",Buff::StunResist},{"DebuffResist",Buff::DebuffResist},{"StunChance",Buff::StunChance},{"PoisonChance",Buff::PoisonChance},{"PoisonDuration",Buff::PoisonDuration},{"Blight",Buff::Blight},{"Stun",Buff::Stun},{"Mark",Buff::Mark},{"Horror",Buff::Horror},{"Damage",Buff::Damage},{"Precision",Buff::Blind},{"Crit",Buff::Crit},{"Speed",Buff::Speed},{"Protection",Buff::Protection},{"StressReceived",Buff::StressReceived},{"BleedResist",Buff::BleedResist}});
       if(first){e.buff=k;e.amount=a[1].GetInt();first=false;}else e.secondary.push_back({k,a[1].GetInt()});
    }
    for(auto& a:x[17].GetArray())e.wave.push_back({idx(str64(a[0])),a[1].GetInt(),a[2].GetInt(),a[3].GetInt(),a[4].GetInt()});
    if(x.Size()>20){
       e.spawnLoot=x[20].GetBool();e.mode=str64(x[22]);e.bonus=x[23].GetInt();
       if(e.op==Op::Transfer)e.buff=Buff::Blight;
       if(e.fn=="form")e.summonIndex=idx(str64(x[21]));
       if(e.op==Op::Disease&&!e.fn.empty()){e.disease=lookup(b.expedition.illness.entries,e.fn);e.fn.clear();}
    }
    if(x.Size()>24){
       auto& meta=x[24];e.multiGuard=yes(meta,"multi_guard");require(!e.multiGuard||e.op==Op::Guard,"multi_guard scope");e.party=yes(meta,"other_allies");e.signal=txt(meta,"signal");e.dotId=txt(meta,"dot");e.oppositeGroup=yes(meta,"group");
       if(yes(meta,"stealth"))e.condition="is_stealthed";
       if(e.op==Op::Counter)e.bonus=num(meta,"counterCrit");
       if(yes(meta,"vamp"))e.status="infected";
       if(meta.HasMember("below")){e.condition="hpbelow";e.threshold=num(meta,"below");e.removeAfterBattle=true;}
       if(meta.HasMember("steps"))for(auto& stage:meta["steps"].GetArray()){
           EffectRule::Step step{int(stage["completion_chance"].GetDouble()*10000+.5)};
           auto prefix=e.key.substr(0,e.key.rfind('/')+1);
           for(auto& key:stage["completion_effects"].GetArray())step.finish.push_back(prefix+str64(key));
           for(auto& key:stage["increment_effects"].GetArray())step.advance.push_back(prefix+str64(key));
           e.steps.push_back(std::move(step));
       }
    }
    fx.emplace(e.key,int(b.effects.size()));b.effects.push_back(std::move(e));
 }
 for(auto& x:rows(data,"units"))if(x.Size()>23){
    auto& u=b.units.at(idx(str64(x[0])));u.configuredSpawn=true;u.unmissable=x[23].GetBool();
    for(auto& key:x[24].GetArray())u.onHeroKill.push_back(fx.at(str64(key)));
    for(auto& p:x[25].GetArray())u.deathChoices.emplace_back(idx(str64(p[0])),p[1].GetInt());
    u.priorHp=x[29].GetBool();u.priorCooldowns=x[30].GetBool();u.freeOnDoor=x[26].GetBool();u.freeOnDeath=x[27].GetBool();u.carryCurrent=x[28].GetBool();
    for(auto& key:x[22].GetArray())u.spawnEffects.push_back(fx.at(str64(key)));
 }
 for(auto& x:rows(data,"skills",248,591)){
    Ability s;s.owner=idx(str64(x[0]));auto& u=b.units[s.owner];
    s.native=s.label=str64(x[1]);s.ref=str64(x[2]);s.key=u.key+"."+s.native;s.origin={s.ref,u.origin.path,x[3].GetInt()};
    s.response=x[4].GetBool();s.launch=x[5].GetInt();s.target=x[6].GetInt();s.acc=x[7].GetInt();s.crit=x[8].GetInt();
    s.friendly=x[9].GetBool();s.group=x[10].GetBool();s.selfOnly=x[11].GetBool();s.low=x[12][0].GetInt();s.high=x[12][1].GetInt();
    s.cooldown=x[15].GetInt();s.rangeTag=str64(x[17]);s.canCrit=x[18].GetBool();s.ignoreStealth=x[19].GetBool();s.allowSelf=x[20].GetBool();s.extraCount=x[21].GetInt();s.extraChance=x[22].GetInt();if(!s.extraChance)s.extraCount=0;s.shift=x[23].GetInt();s.sure=!x[24].GetBool();s.ripostable=x[25].GetBool();
    if(x.Size()>28)for(auto& k:x[28].GetArray())s.modes.push_back(str64(k));
    if(x.Size()>32){
        for(auto& n:x[29].GetArray())s.rankScale.push_back(n.GetInt());
        require(s.rankScale.empty()||s.rankScale.size()==4,"rank modifier count");
        s.initialDelay=x[30].GetInt();s.ignoreProtection=x[31].GetBool();
        for(auto& n:x[32].GetArray())s.damageRecipients.push_back(str64(n));
    }
    s.chooseTarget=x[27].GetBool();s.noDirectDamage=!s.high;s.ignoreGuard=s.chooseTarget||s.native=="prophet_mark"||s.native=="sapper_throw";
    for(auto& f:x[16].GetArray()){
       int k=fx.at(str64(f));const auto& e=b.effects[k];s.effects.push_back(k);
       if(e.op==Op::Guard)s.establishesGuard=true;
       if(e.fn=="capture")s.capture=true;
       if(e.fn=="clearLane")s.lane=true;
    }
    std::stable_sort(s.effects.begin(),s.effects.end(),[&](int i,int j){return b.effects[i].queued<b.effects[j].queued;});
    for(auto& term:x[13].GetArray()){
       auto& d=term["data"];SkillWeight w;auto type=txt(term,"type");
       double amount=d["base_chance"].GetDouble();w.amount=static_cast<long long>(amount*100.+(amount<0?-.5:.5));w.growth=100*num(d,"per_round_chance");
       if(x.Size()>32){
            auto ratio=[&](const char* k,int def){return d.HasMember(k)?int(10000*d[k].GetDouble()+.5):def;};
            w.minHealth=ratio("performer_health_ratio_min",0);w.maxHealth=ratio("performer_health_ratio_max",10000);
            w.lastTurn=num(d,"performing_turn_max",2147483647);w.heldRounds=num(d,"performer_rounds_in_rank_min");
            w.minStress=num(d,"target_stress_min");w.stressed=num(d,"target_stress_heroes_min");
            w.cleanMin=num(d,"non_actor_dot_heroes_min");w.cleanMax=num(d,"non_actor_dot_heroes_max",4);
       }
       w.turn=num(d,"performing_turn");w.from=num(d,"performing_turn_min");w.first=yes(d,"first_initiative_only");
       w.actorsMin=num(d,"monsters_min");w.actorsMax=num(d,"monsters_max",4);w.heroesMin=num(d,"heroes_min");w.healthyMin=num(d,"non_deaths_door_heroes_min");
       w.controlsMin=num(d,"control_count_min");w.controlsMax=num(d,"control_count_max",4);
       w.spacesMin=num(d,"monsters_size_min");w.spacesMax=num(d,"monsters_size_max",4);
       w.minMarked=num(d,"marked_heroes_min",type=="effect_key_status_skill"?1:0);w.maxMarked=num(d,"marked_heroes_max",4);
       w.guardedMin=num(d,"guarded_monsters_min");w.guardedMax=num(d,"guarded_monsters_max",4);
       w.maxVirtuous=num(d,"virtued_heroes_max",4);w.minUnstunned=num(d,"non_stunned_heroes_min");
       if(type=="performer_guard_skill"){w.requireGuard=yes(d,"is_guarded")+2*yes(d,"is_guarding");w.freeMin=num(d,"non_guard_monsters_min");}
       if(type=="performer_dot_skill"){
         w.selfDots=yes(d,"has_bleed")+2*yes(d,"has_poison");w.allDots=yes(d,"has_all_dots");
         if(d.HasMember("performer_health_ratio_max"))w.selfLimit=int(d["performer_health_ratio_max"].GetDouble()*10000);
       }
       if(type=="ally_hp_ratio_skill"){
         w.hpClass=txt(d,"ally_base_class_id");w.allyLow=int(d["hp_ratio_min"].GetDouble()*10000);w.allyHigh=int(d["hp_ratio_max"].GetDouble()*10000);
       }
       if(type=="ally_dead_skill")w.absentClass=txt(d,"ally_base_class_id");else if(type=="ally_alive_skill")w.allyBase=txt(d,"ally_base_class_id");
       if(d.HasMember("hp_ratio_threshold"))w.hpBelow=int(d["hp_ratio_threshold"].GetDouble()*10000);
       s.weights.push_back(w);
    }
    for(auto& term:x[14].GetArray()){
       auto& d=term["data"];TargetWeight w;w.amount=static_cast<long long>(d["base_chance"].GetDouble());
       if(d.HasMember("valid_ranks")){w.ranks=0;for(char c:txt(d,"valid_ranks"))if(c>='1'&&c<='4')w.ranks|=1<<(c-'1');}
       w.greater=yes(d,"is_greater_comparison");w.base=txt(d,"ally_base_class_id");
       w.allowLast=yes(d,"can_target_last_hero",true);w.allowDoor=yes(d,"can_target_deaths_door",true);
       w.kind=known<Preference>(txt(term,"type"),{{"trinket_target",Preference::Trinket},{"guard_target",Preference::GuardState},{"vampire_target",Preference::Infection},{"actor_dot_target",Preference::ActorDot},{"random_target",Preference::Random},{"rank_target",Preference::Lane},{"fill_ally_captor_empty_target",Preference::EmptyCaptor},{"ally_class_target",Preference::Class},{"marked_target",Preference::Marked},{"stunned_target",Preference::Stunned},{"health_target",Preference::Health},{"stress_target",Preference::Stress},{"resistance_target",Preference::Resistance}});
       if(w.kind==Preference::Resistance)w.stat=known<Resist>(txt(d,"resistance_type_id"),{{"bleed",Resist::Bleed},{"poison",Resist::Blight},{"blight",Resist::Blight},{"stun",Resist::Stun},{"debuff",Resist::Debuff},{"move",Resist::Move}});
       if(w.kind==Preference::Trinket)w.base=txt(d,"trinket_id");
       if(w.kind==Preference::GuardState)w.base=std::to_string(yes(d,"is_guarded")+2*yes(d,"is_guarding"));
       if(w.kind==Preference::ActorDot)w.base=txt(d,"actor_dot_entry_id");
       if(w.kind==Preference::Lane)s.lane=true;
       if(w.kind==Preference::EmptyCaptor)s.capture=true;
       s.preferences.push_back(w);
    }
    if(s.preferences.empty())s.preferences.push_back({"",Preference::Random,1});
    int id=int(b.skills.size());if(s.response)u.counter=id;else u.defaultKit.push_back(id);
    u.localNames.emplace(s.native,id);b.byRef.emplace(s.ref,id);b.skills.push_back(std::move(s));
 }
 char config77[30000]={};
 require(GetEnvironmentVariableA("DD_ROUTES77",config77,30000)<30000,"wave route capacity");
 auto bindings77=parse(string("{\"rows\":")+(config77[0]?string(config77):string("[]"))+"}",true);
 for(auto& x:rows(data,"groups")){
    std::vector<string> hosts;
    if(yes(x,"wave_source")){
        for(auto& rule:bindings77["rows"].GetArray())if(txt(rule,"path")==txt(x,"source"))hosts.push_back(txt(rule,"host"));
    }else hosts.push_back("");
    for(size_t owner=0;owner<hosts.size();++owner){
    Scenario s;s.key=txt(x,"id");s.encounterOrigin={s.key,txt(x,"source"),num(x,"line")};
    s.encounter=txt(x,"kind");s.requiresEntry=true;s.stallEnabled=false;s.lightBP=10000;
    s.heroes=b.scenes.front().heroes;s.exposure=b.scenes.front().exposure;
    const auto& path=s.encounterOrigin.path;
    auto region=x.HasMember("area")?txt(x,"area"):path.substr(9,path.find('/',9)-9);
    int level=x.HasMember("tier")?num(x,"tier"):path[path.find(".mash")-1]-'0';
    bool routed=yes(x,"wave_source");
    if(routed){
        region=hosts[owner];
        if(owner){s.key+="_"+region;s.encounterOrigin={s.key,txt(x,"source"),num(x,"line")};}
    }
    auto& pools=b.expedition.stall.pools;
    for(int j=0;j<int(pools.size());j++)if(pools[j].difficulty==level&&pools[j].region==region)s.region=j;
    if(s.region<0){Reinforcements p;p.key=region+"."+std::to_string(level);p.region=region;p.difficulty=level;
        s.region=int(pools.size());pools.push_back(p);}
    bool local=region=="crypts"||region=="weald"||region=="warrens"||region=="cove";
    if(local&&!routed&&(x.HasMember("module")||path.find(".conditional.")!=string::npos||txt(x,"label")=="summon_mash_shambler")){
        for(auto& ref:b.scenes)if(ref.usesOffer&&ref.region==s.region){
            s.usesOffer=true;s.stallEnabled=ref.stallEnabled;s.quest=ref.quest;s.length=ref.length;
            s.questId=ref.questId;s.exposure=ref.exposure;s.effectiveGaps=ref.effectiveGaps;break;
        }
    }
    if(yes(x,"stall_context"))s.stallEnabled=true;
    if(x.HasMember("quest")){
        s.questId=txt(x,"quest");s.canRetreat=yes(x,"can");s.leaveCost=num(x,"cost");s.stallEnabled=yes(x,"stall");
    }
    int space=0;
    for(auto& n:rows(x,"names",1,4)){
        Spawn a{};a.kind=idx(str64(n));auto& u=b.units[a.kind];a.hp=hpTicks(u.maxHp);a.kit=u.defaultKit;
        space+=u.width;s.enemies.push_back(std::move(a));
    }
    if(s.encounter=="stall"&&(!x.HasMember("module")?region=="darkestdungeon":yes(x,"add_stall"))){
        auto& pool=pools[s.region];Formation f;f.origin=s.encounterOrigin;f.lower=pool.total;
        pool.total+=num(x,"weight");f.upper=pool.total;f.spaces=space;f.group=s.enemies;pool.draws.push_back(f);
    }
    require(space<=4&&b.scene(s.key)<0,"invalid group");b.scenes.push_back(std::move(s));
 }
 }
 #include "bind70.inc"
}
