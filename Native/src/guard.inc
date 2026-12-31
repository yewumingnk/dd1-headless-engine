// The ward owns the timer. The guardian indexes active wards in insertion order. A death substitution
// can reuse the same object and id, so detach before a corpse overwrites the unit.
void Battle::releaseGuard(Unit& ward,GuardEnd why) {
    if(!ward.guardedBy) return;
    auto* guardian=unit(ward.guardedBy);
    assert(guardian && std::find(guardian->wards.begin(),guardian->wards.end(),ward.id)!=guardian->wards.end());
    emit(Type::GuardEnd,ward.guardedBy,ward.id,ward.guardTurns,0,int(why));
    if(recording) {
        journal.back().rule=ward.guardRule;
        journal.back().iid=ward.guardIid;
    }
    if(guardian){
        std::erase(guardian->wards,ward.id);
        guardian->guarding=guardian->wards.empty()?0:guardian->wards.front();
    }
    ward.guardedBy=ward.guardTurns=ward.guardIid=0;
    ward.guardRule=nullptr;
}
void Battle::detachGuards(Unit& u,GuardEnd why,bool outgoing,bool incoming) {
    if(outgoing && u.guarding) for(int id:std::vector<int>(u.wards)) {
        auto* ward=unit(id);
        assert(ward && ward->guardedBy==u.id);
        if(ward && ward->guardedBy==u.id) releaseGuard(*ward,why);
    }
    if(incoming && u.guardedBy) releaseGuard(u,why);
}
void Battle::establishGuard(Unit& guardian,Unit& ward,const EffectRule& rule) {
    if(!guardian.alive() || !ward.alive() || &guardian==&ward || (!rule.cross&&guardian.hero()!=ward.hero()) ||
       guardian.def().inert || ward.def().inert) return;
    // A bare link also replaces old endpoints. Explicit clear events have already run.
    bool append=rule.multiGuard;
    for(int id:guardian.wards){
        auto* w=unit(id);
        if(!w||!w->guardRule||!w->guardRule->multiGuard){append=false;break;}
    }
    detachGuards(guardian,GuardEnd::Cleared,!append,true);
    detachGuards(ward,GuardEnd::Cleared);
    assert((append||!guardian.guarding) && !guardian.guardedBy && !ward.guarding && !ward.guardedBy);
    guardian.wards.push_back(ward.id);guardian.guarding=guardian.wards.front();
    ward.guardedBy=guardian.id;
    ward.guardIid=++hidden.serial;
    ward.guardTurns=max(1,up(rule.turns,10000+guardian.sum(Buff::GuardLength)));
    ward.guardRule=&rule;
    emit(Type::Guard,guardian.id,ward.id,0,rule.turns,rule.reverse?1:0,rule.reverse?ward.id:guardian.id);
    if(recording) {
        journal.back().rule=&rule;
        journal.back().iid=ward.guardIid;
    }
}
Unit* Battle::guardTarget(Unit& attacker,const Ability& skill,Unit& chosen,const Recipients& selection) {
    if(!chosen.guardedBy || skill.friendly || skill.ignoreGuard || chosen.hero()==attacker.hero()) return &chosen;
    if((skill.group || (skill.extraCount && selection[1])) && (!book().partialGuard ||
       std::find(selection.begin(),selection.end(),chosen.guardedBy)!=selection.end())) return &chosen;
    auto* guardian=unit(chosen.guardedBy);
    if(!guardian || guardian==&attacker || !guardian->alive() || std::find(guardian->wards.begin(),guardian->wards.end(),chosen.id)==guardian->wards.end() || guardian->def().inert ||
       (guardian->hero()!=chosen.hero()&&(!chosen.guardRule||!chosen.guardRule->cross)) || guardian->sum(Buff::Stun)) return &chosen;
    // The target was legal at submission. The protector intercepts even outside the launcher's target ranks.
    emit(Type::Intercept,guardian->id,chosen.id,chosen.id,guardian->id,int(&skill-book().skills.data()),attacker.id);
    if(recording) {
        journal.back().rule=chosen.guardRule;
        journal.back().iid=chosen.guardIid;
    }
    return guardian;
}
