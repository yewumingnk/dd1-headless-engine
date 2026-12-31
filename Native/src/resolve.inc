// A burst can put several heroes on a threshold. Processing the entire effect
// queue first is observable: an earlier virtue can save the next hero a check.
void Battle::scheduleCheck(Unit& who) {
    for(int i=0;i<hidden.awaitingCount;++i) if(hidden.awaiting[i]==who.id) return;
    assert(hidden.awaitingCount<4);
    hidden.awaiting[hidden.awaitingCount++]=who.id;
}
void Battle::flushStress() {
    const auto& r=book().expedition.resolve;
    while(hidden.awaitingCount && !ended()) {
        auto& q=hidden.awaiting;
        auto& u=state.units[q[0]-1];
        for(int i=1;i<hidden.awaitingCount;++i) q[i-1]=q[i];
        q[--hidden.awaitingCount]=0;
        if(!u.alive()) continue;
        if(!u.trait) {
            if(u.stress>=r.threshold) resolveStress(u);
            else {
                // A scheduled test was no longer due. Do not take a resolve or
                // trait draw. Report the outcome so a human can see why.
                emit(Type::ResolveSkipped,u.id,u.id,r.threshold,u.stress,0,0,Cause::Resolve);
                if(recording) traitLog.push_back({hidden.eventCount,u.id,-1,3,0,r.threshold,-1,u.stress,0});
            }
        } else if(!u.trait->virtue && u.stress<=r.deactivate) changeTrait(u,nullptr);
        else if(u.stress>=r.heart) heartAttack(u);
    }
}
void Battle::changeTrait(Unit& u,const Trait* next) {
    auto* prev=u.trait;
    auto& changed=*(next?next:prev);
    const int before=u.maxHp(),old=u.hp;
    u.trait=next;
    u.hp=min(u.hp,u.maxHp());
    emit(next?Type::Resolve:Type::Recover,u.id,u.id,before,u.maxHp(),changed.index,old-u.hp,Cause::Resolve);
    if(next&&!next->virtue&&!closing)forceForm(u,false);
    if(!next) hidden.lastAct[u.id-1]=false;
}
void Battle::resolveStress(Unit& u) {
    auto& r=book().expedition.resolve;
    if(!u.def().forcedTrait.empty()){
        for(auto& t:r.traits)if(t.exclusive&&t.key==u.def().forcedTrait){
            changeTrait(u,&t);
            if(t.virtue){
                stress(u,r.relief-u.stress,u.id,Cause::Resolve,nullptr,true);
                for(auto& f:state.units)if(f.alive()&&f.hero())stress(f,book().effects[r.feedback].amount,u.id,Cause::Resolve);
            }
            return;
        }
        throw std::logic_error("unresolved forced trait");
    }
    int gap=u.effectiveGap;
    int bonus=u.evaluate(Buff::ResolveBonus);
    int chance=10000-clamp(r.base+r.difficulty[gap]-bonus,r.minimum,r.maximum);
    int trial=hidden.rng.pick(Stream::Resolve,10000);
    bool good=trial<chance;
    // History belongs to the actor instance and crosses encounter boundaries.
    auto& history=hidden.history[u.id-1];
    auto weight=[&](const Trait& t) {
        int n=history[t.index];
        return t.weight+(t.virtue?n:r.history[min(n,3)]);
    };
    int total=0;
    for(auto& t:r.traits) if(!t.exclusive&&t.virtue==good) total+=weight(t);
    int roll=hidden.rng.pick(Stream::Trait,total);
    int draw=roll;
    for(auto& t:r.traits) if(!t.exclusive&&t.virtue==good) {
        int w=weight(t);
        if((draw-=w)>=0) continue;
        changeTrait(u,&t);
        if(recording) {
            traitLog.push_back({hidden.eventCount,u.id,t.index,0,t.origin.line,10000,trial,chance,bonus});
            traitLog.push_back({hidden.eventCount,u.id,t.index,1,t.origin.line,total,roll,w,history[t.index]});
        }
        if(history[t.index]<255) ++history[t.index];
        if(good) {
            stress(u,r.relief-u.stress,u.id,Cause::Resolve,nullptr,true);
            const auto& e=book().effects[r.feedback];
            for(auto& f:state.units) if(f.alive() && f.hero()) stress(f,e.amount,u.id,Cause::Resolve);
        }
        return;
    }
}
void Battle::loseHero(Unit& u,int source) {
    emit(Type::Death,source,u.id,u.rank,0);
    gearEvent("was_killed_all_heroes",u,u);
    remove(u);
    for(auto& f:state.units)if(f.alive()&&!f.def().inert)
        for(int k:(f.hero()?u.def().fallenAllies:u.def().fallenEnemies))trigger(book().effects[k],u,f,false,false);
    for(auto& f:state.units) if(!ended() && f.hero() && f.alive() && hidden.rng.odds(Stress,params().casualty_odds))
        stress(f,params().casualty_stress,u.id,Cause::AllyDeath);
}
void Battle::heartAttack(Unit& u) {
    const auto& r=book().expedition.resolve;
    if(u.trait->virtue) {
        changeTrait(u,nullptr);
        stress(u,r.afterLoss-u.stress,u.id,Cause::Heart);
        return;
    }
    emit(Type::Heart,u.id,u.id,u.hp,0,u.door()?1:0,0,Cause::Heart);
    if(u.door()) { loseHero(u,u.id); return; }
    stress(u,r.afterHeart-u.stress,u.id,Cause::Heart);
    u.heartInjury=true;
    // Go through exactly the same entry rolls as a damaging hit. The 170
    // intermediate state need not be the next snapshot recorded by a probe.
    suffer(u,u.hp,u.id,false,false,Cause::Heart);
}
void Battle::bark(Unit& who,int effect,Unit* only) {
    auto& e=book().effects[effect];
    auto& r=book().expedition.resolve;
    for(auto& f:state.units) if(f.alive() && f.hero() && &f!=&who && (!only || only==&f)) {
        int amount=e.amount;
        const auto& s=book().scenes[state.scene];
        if(amount>0 && !book().expedition.exposure[s.exposure].observedBarks)
            amount+=r.barkPerGap*f.effectiveGap;
        stress(f,amount,who.id,Cause::Bark);
    }
}
bool Battle::react(Unit& who,Reaction when,Unit& subject) {
    auto acting=who.behavior();
    if(!acting || !who.alive() || !subject.alive()) return false;
    const auto& response=acting->reactions[int(when)];
    if(!response.chance) return false;
    int draw=hidden.rng.pick(Stream::Reflex,10000);
    bool accepted=draw<response.chance;
    if(recording) traitLog.push_back({hidden.eventCount+int(accepted),who.id,acting->index,
        4,response.line,10000,draw,response.chance,int(when)});
    if(!accepted) return false;
    bool comment=response.effect>=0;
    emit(comment?Type::Feedback:Type::Refuse,who.id,subject.id,0,0,int(when),acting->index,Cause::Trait);
    if(comment) bark(who,response.effect,when==Reaction::SelfHit || when==Reaction::SelfMiss?nullptr:&subject);
    return true;
}
void Battle::comment(Unit& attacker,Unit& target,bool hit) {
    if(!attacker.hero() && target.hero()) {
        if(!target.alive()) return;
        react(target,hit?Reaction::SelfHit:Reaction::SelfMiss,target);
        for(auto& f:state.units) if(f.hero() && &f!=&target)
            react(f,hit?Reaction::AllyHit:Reaction::AllyMiss,target);
    } else if(attacker.hero() && !target.hero())
        for(auto& f:state.units) if(f.hero() && &f!=&attacker)
            react(f,hit?Reaction::AttackHit:Reaction::AttackMiss,attacker);
}
int Battle::blockKind(Skill k) const {
    if(k==Move) return int(Reaction::Move);
    if(k==Retreat) return int(Reaction::Retreat);
    if(k<0 || !book().skills[k].friendly) return -1;
    const auto& s=book().skills[k];
    if(s.high>0) return int(Reaction::Heal);
    bool buff=false;
    for(int i:s.effects) {
        const auto& fx=book().effects[i];
        if(fx.self) continue;
        if(fx.op==Op::Heal || (fx.op==Op::Stress && fx.amount<0)) return int(Reaction::Heal);
        if(fx.op==Op::Apply || fx.op==Op::Cure || fx.op==Op::Guard) buff=true;
    }
    return buff?int(Reaction::Buff):-1;
}
bool Battle::blocked(Skill k,int target) const {
    if(!hidden.blocked || target<1 || target>4) return false;
    int bit=blockKind(k);
    return bit>=0 && (hidden.blocked & (1<<(4*bit+target-1)));
}
bool Battle::refused(Unit& a,const Action& move) {
    int bit=blockKind(move.skill);
    if(bit<0) return false;
    auto attempt=[&](Unit& target) {
        if(&target==&a && move.skill!=Retreat) return true;
        if(blocked(move.skill,target.id)) return false;
        if(!react(target,Reaction(bit),a)) return true;
        hidden.blocked|=1<<(4*bit+target.id-1);
        return false;
    };
    if(move.skill==Retreat) {
        for(auto& f:state.units) if(f.hero() && f.alive() && !attempt(f)) return true;
        return false;
    }
    if(move.targets.front()) {
        int n=0;
        for(int id:move.targets) if(id && attempt(*unit(id))) ++n;
        return !n;
    }
    return !attempt(*unit(move.target));
}
bool Battle::turnReaction(Unit& actor) {
    bool prior=hidden.lastForced || hidden.lastAct[actor.id-1];
    hidden.lastForced=hidden.lastAct[actor.id-1]=false;
    auto trait=actor.behavior();
    if(!trait || (prior && !trait->virtue)) return false;
    int total=0;
    for(auto& row:trait->turn) if(row.eligible(actor.def().key)) total+=row.weight;
    int roll=hidden.rng.pick(Stream::ActOut,total),p=roll;
    const ActOut* selected=nullptr;
    for(auto& row:trait->turn) if(row.eligible(actor.def().key) && (p-=row.weight)<0) { selected=&row; break; }
    assert(selected);
    auto& step=*selected;
    bool acts=step.op!=Act::None;
    if(recording) traitLog.push_back({hidden.eventCount+int(acts),actor.id,trait->index,2,step.line,total,roll,step.weight,int(step.op)});
    if(!acts) return false;
    if(!trait->virtue) hidden.lastForced=hidden.lastAct[actor.id-1]=true;
    auto others=[&]() -> Unit* {
        Unit* slots[3]{};
        int n=0;
        for(auto& f:state.units) if(f.alive() && f.hero() && &f!=&actor) slots[n++]=&f;
        return n?slots[hidden.rng.pick(Stream::ActOut,n)]:nullptr;
    };
    auto* t=(step.op==Act::AllyAttack || step.op==Act::Inspire)?others():&actor;
    emit(Type::ActOut,actor.id,t?t->id:0,0,0,int(step.op),trait->index,Cause::Trait);
    auto applyOne=[&](Unit& f) {
        if(step.effect<0 || !f.alive()) return;
        const auto& fx=book().effects[step.effect];
        if(fx.op==Op::Stress && fx.amount<0) stress(f,fx.amount,actor.id,Cause::Trait);
        else trigger(fx,actor,f,false,false);
    };
    bool consumes=false;
    switch(step.op) {
        case Act::None: break;
        case Act::Consume: break;
        case Act::Ignore: consumes=true; break;
        case Act::Bark: bark(actor,step.effect); break;
        case Act::Shift: {
            int shift=step.value?step.value/10000:hidden.rng.pick(Stream::ActOut,2)?1:-1;
            rank(actor,actor.rank+shift);
            break;
        }
        case Act::RandomCast: {
            Choices list;
            targets(actor,list);
            int n=0;
            for(auto a:list) if(a.skill>=0) list.actions[n++]=a;
            if(n) {
                auto a=list.actions[hidden.rng.pick(Stream::ActOut,n)];
                if(!refused(actor,a)) {
                    execute(actor,a);
                    hidden.blocked=0;
                    return true;
                }
                hidden.blocked=0;
            }
            consumes=true;
            break;
        }
        case Act::SelfAttack: case Act::AllyAttack:
            if(t) {
                suffer(*t,max(1,hpEvent(t->maxHp(),step.value)),actor.id,false,false,Cause::Trait);
                if(!ended()) applyOne(*t);
            }
            break;
        case Act::Mark: case Act::Soothe: case Act::Inspire:
            if(t) applyOne(*t);
            break;
        case Act::SootheParty: case Act::InspireParty:
            for(auto& f:state.units) if(f.alive() && f.hero()) applyOne(f);
            break;
        case Act::Recover:
            heal(actor,actor,max(1,hpEvent(actor.maxHp(),step.value)),false,Cause::Trait);
            break;
    }
    flushStress();
    decideEnd();
    if(ended() || !actor.alive()) return true;
    if(consumes) {
        expire(actor,hidden.serial);
        ++hidden.idle;
    }
    return consumes;
}
