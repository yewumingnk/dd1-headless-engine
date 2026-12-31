// Only the trusted expedition host may request typed operations.
auto& u=state.units[instance-1]; auto &t=travel;
if(!u.alive()||marchSeed<0||state.scene<0)throw std::invalid_argument("travel_target");
auto prior=state.status;auto rng=hidden.rng;
hidden.rng=Dice(u32(marchSeed));state.status=Status::Running;
marchLight=state.lightBP;marching=true;
auto require=[](bool ok){if(!ok)throw std::invalid_argument("travel_value");};
auto& ex=book().expedition;
if(t.op=="light_profile"){
    Lighting profile=book().lighting;
    std::istringstream input(t.key);
    for(auto& b:profile.bands){
        int lower=0; require(bool(input>>lower)&&lower==b.lower);
        for(int* x:{&b.heroDodge,&b.heroCrit,&b.monsterAccuracy,&b.monsterCrit,&b.monsterDamage,&b.stressDamage,&b.stressChance})
            require(bool(input>>*x)&&*x>=0&&*x<=10000);
    }
    require(input.eof());state.localLighting=profile;
}else if(t.op=="bag_clear"){state.units[0].bag.clear();}
else if(t.op=="bag_item"){
    auto it=std::find_if(ex.trinkets.begin(),ex.trinkets.end(),[&](auto& d){return d.origin.uid==t.key;});
    require(it!=ex.trinkets.end()&&it->hooks.count("round_end")&&code>=0);
    state.units[0].bag.push_back({&*it,t.src,0,-1,code});
}else if(t.op=="fatal"){loseHero(u,u.id);}
else if(t.op=="stock"){
    if(code)u.supplies.push_back(t.key);else std::erase(u.supplies,t.key);
    u.syncPassives(state.lightBP);
}else if(t.op=="charge"){
    auto it=std::find_if(u.trinkets.begin(),u.trinkets.end(),[&](auto& z){return z.uid==t.src;});
    require(it!=u.trinkets.end());it->spent=code;if(t.turns)it->uses=t.turns;u.syncPassives(state.lightBP);
}else if(t.op=="scope"){
    require(state.clock.pending && !state.clock.expeditionScope);
    state.clock.expeditionScope=true;
}else if(t.op=="light"){
    state.lightBP=clamp(state.lightBP+code,0,10000);
    state.lightBand=book().lighting.bandFor(state.lightBP);
    for(auto& member:state.units)if(member.id&&member.hero())member.syncPassives(state.lightBP);
}else if(t.op=="harm"||t.op=="hurt_pct"){
    require(code>0&&code<=10000);
    suffer(u,t.op=="harm"?code:max(1,hpEvent(u.maxHp(),code)),0,false,false,Cause::Normal);
}else if(t.op=="block"){
    require(code>0 && code<=100);
    emit(Type::Passive,u.id,u.id,u.blocks,u.blocks+code);
    u.blocks+=code;
}else if(t.op=="refresh"){
    std::fill(u.uses.begin(),u.uses.end(),0);
}else if(t.op=="stress"){
    require(code>=-200&&code<=200);
    if(code>=0)stress(u,code,0,Cause::Normal);
    else{
        int before=u.stress;
        u.stress=max(0,before+code);
        emit(Type::Stress,0,u.id,before,u.stress);
        if(u.trait&&!u.trait->virtue&&u.stress<=ex.resolve.deactivate)changeTrait(u,nullptr);
    }
}else if(t.op=="heal"||t.op=="heal_pct"){
    require(code>=0&&code<=50000);
    int before=u.hp;
    int n=t.op=="heal"?code:max(1,hpEvent(u.maxHp(),code));
    u.hp=min(u.maxHp(),before+hpTicks(n));
    emit(Type::Heal,0,u.id,before,u.hp,n);
    if(!before && u.hp){
        if(u.heartInjury){u.heartInjury=false;u.heartRecovery=true;}else u.scar=true;
        emit(Type::Door,0,u.id,1,0,u.heartRecovery?1:0,0,Cause::Leave);
    }
}else if(t.op=="recovery"){u.scar=u.heartRecovery=false;}
else if(t.op=="purge" || t.op=="clean" || t.op=="replace"){
    int n=0;
    for(int i=0;i<u.size;++i){
        auto& e=u.effects[i];
        if((t.op=="clean" && int(e.kind)==t.stat)||(t.op=="replace"&&e.fieldSource==t.src)||
           (t.op=="purge"&&e.amount<0&&e.kind!=Buff::StressReceived&&e.kind!=Buff::DamageReceived))continue;
        u.effects[n++]=e;
    }
    u.size=n;
}else if(t.op=="buff"){
    require(t.stat>=0&&t.turns>0&&!t.src.empty());
    apply(u,0,Buff(t.stat),code,t.turns,false,false,nullptr,nullptr);
    require(u.size>0);
    auto& layer=u.effects[u.size-1];
    if(t.combat)layer.pace=Pace::Encounter;
    if(t.key=="quest_end")layer.pace=Pace::Quest;
    if(t.gate==10)layer.pace=Pace::Quest;
    if(t.gate==10 || t.gate==8 || layer.kind==Buff::BurnHit)layer.subject=t.key;
    layer.gate=t.gate;layer.fieldSource=t.src;
}else if(t.op=="ill" || t.op=="cure"){
    auto it=std::find_if(ex.illness.entries.begin(),ex.illness.entries.end(),[&](auto& d){return d.key==t.key;});
    require(it!=ex.illness.entries.end());
    auto end=u.disease.begin()+u.diseaseCount;
    auto pos=std::find(u.disease.begin(),end,&*it);
    if(t.op=="ill"){require(pos==end&&u.diseaseCount<int(u.disease.size()));u.disease[u.diseaseCount++]=&*it;}
    else{require(pos!=end);std::move(pos+1,end,pos);u.disease[--u.diseaseCount]=nullptr;}
    u.syncPassives(state.lightBP);
}else if(t.op=="quirk"||t.op=="forget"){
    auto it=std::find_if(ex.quirks.begin(),ex.quirks.end(),[&](auto& d){return d.key==t.key;});
    require(it!=ex.quirks.end());
    auto keys=u.quirks?*u.quirks:std::vector<int>{};int i=int(it-ex.quirks.begin());
    auto pos=std::find(keys.begin(),keys.end(),i);
    if(t.op=="quirk"){require(pos==keys.end());keys.push_back(i);}
    else{require(pos!=keys.end());keys.erase(pos);}
    u.travelQuirks=std::make_shared<const std::vector<int>>(std::move(keys));
    u.quirks=u.travelQuirks.get();u.syncPassives(state.lightBP);
}else if(t.op=="wear"||t.op=="off"){
    auto it=std::find_if(ex.trinkets.begin(),ex.trinkets.end(),[&](auto& d){return d.origin.uid==t.key;});
    require(it!=ex.trinkets.end()&&code>=0&&code<u.def().trinketSlots);
    auto pos=std::find_if(u.trinkets.begin(),u.trinkets.end(),[&](auto& x){return x.slot==code;});
    if(t.op=="off"){require(pos!=u.trinkets.end()&&pos->uid==t.src&&pos->item==&*it);u.trinkets.erase(pos);}
    else{
        require(pos==u.trinkets.end()&&!t.src.empty());
        for(auto& x:state.units)for(auto& z:x.trinkets)require(z.uid!=t.src);
        for(auto& z:u.trinkets)require(z.item!=&*it);
        require(it->classes.empty()||std::find(it->classes.begin(),it->classes.end(),u.kind)!=it->classes.end());
        u.trinkets.push_back({&*it,t.src,0,code,t.turns,-1});
        std::sort(u.trinkets.begin(),u.trinkets.end(),[](auto& a,auto& b){return a.slot<b.slot;});
    }
    u.syncPassives(state.lightBP);
}else require(false);
if(u.alive())u.hp=min(u.hp,u.maxHp());
flushStress();require(state.status!=Status::Missing);
marching=false;hidden.rng=rng;marchLight=marchSeed=-1;
state.status=count(true)?prior:Status::Lost;
c.label="field:"+t.op;

