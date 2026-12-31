// Sickness is a separate, persistent layer. Do not use debuff resistance
// or the timing of ordinary finite statuses for either check.
void Battle::infect(Unit& actor,Unit& target,const EffectRule& effect) {
    const auto& r=book().expedition.illness;
    if(!target.alive() || !target.hero()) return;
    const int source=int(&effect-book().effects.data());
    const int first=hidden.rng.pick(Stream::Disease,10000);
    const int resist=resistance(target,Resist::Disease);
    IllnessCheck q{0,actor.id,target.id,source,effect.chance,first,resist,-1,0,-1,-1,-1};
    auto end=[&](int result) {
        if(result==1) emit(Type::Immune,actor.id,target.id,0,0,result,source,Cause::Ability);
        if(recording) {
            q.event=(result==1 || result<0)?hidden.eventCount:0;
            illnessLog.push_back(q);
        }
    };
    if(first>=effect.chance) {end(0);return;}
    q.test=hidden.rng.pick(Stream::Disease,10000);
    if(q.test>=r.threshold(resist)) {end(1);return;}
    auto eligible=[&](const Disease& d) {
        for(int j=0;j<target.diseaseCount;++j)if(target.disease[j]->slots>=r.capacity)return false;
        if(effect.disease>=0 && effect.disease!=d.index) return false;
        if(d.slots==r.capacity)for(int j=0;j<target.diseaseCount;++j)if(!target.disease[j]->replaceable)return false;
        for(int i=0;i<target.diseaseCount;++i) if(target.disease[i]==&d || d.blocks(target.disease[i]->key) || target.disease[i]->blocks(d.key)) return false;
        if(target.quirks)for(int key:*target.quirks)if(d.blocks(book().expedition.quirks[key].key))return false;
        if(target.exclusions) for(auto& key:d.incompatible)
            if(std::find(target.exclusions->begin(),target.exclusions->end(),key)!=target.exclusions->end()) return false;
        return true;
    };
    for(const auto& d:r.entries) if(eligible(d)) q.weight+=(effect.disease>=0?1:d.weight);
    if(!q.weight) {end(2);return;}
    int slot=target.diseaseCount;
    bool exclusive=effect.disease>=0 && r.entries[effect.disease].slots==r.capacity;
    if(slot==r.capacity && !exclusive) {
        int n=0,choices[3]{};
        for(int i=0;i<slot;++i) if(target.disease[i]->replaceable) choices[n++]=i;
        if(!n) {end(3);return;}
        if(r.requireUnique && n>1){end(4);finish(Status::Missing,Reason::DiseaseReplacement);return;}
        slot=choices[r.requireUnique?0:hidden.rng.pick(Stream::Disease,n)];
        q.replaced=target.disease[slot]->index;
    }
    int draw=q.draw=hidden.rng.pick(Stream::Disease,q.weight);
    for(const auto& d:r.entries) if(eligible(d) && (draw-=(effect.disease>=0?1:d.weight))<0) {
        int prior=target.maxHp();
        if(d.slots==r.capacity && target.diseaseCount){
            q.replaced=target.clearForExclusive();
            slot=0;
        }
        target.disease[slot]=&d;
        if(slot==target.diseaseCount) ++target.diseaseCount;
        q.selected=d.index;
        target.hp=min(target.hp,target.maxHp());
        emit(Type::Illness,actor.id,target.id,prior,target.maxHp(),q.selected,q.replaced,Cause::Ability);
        end(-1);
        return;
    }
}
void Battle::callReinforcements(StallCheck& q) {
    const auto& r=book().expedition.stall;
    if(q.region<0) { finish(Status::Missing,Reason::UnknownRegion); return; }
    const auto& pool=r.pools[q.region];
    q.total=pool.total;
    q.draw=hidden.rng.pick(Stream::Reinforcement,pool.total);
    auto it=std::find_if(pool.draws.begin(),pool.draws.end(),[&](const auto& group){return q.draw<group.upper;});
    assert(it!=pool.draws.end() && q.draw>=it->lower);
    q.line=it->origin.line;
    if(!it->unknown.empty()) {
        // An unsupported row keeps its full probability. No partial join or second roll.
        finish(Status::Missing,Reason::MissingFormation);
        return;
    }
    if(!makeSpace(it->spaces,0,false)){
        facts64.push_back("stall_no_space:"+std::to_string(q.line));
        if(hidden.stall>=r.reset)hidden.stall=0;
        return;
    }
    for(const auto& entry:it->group){
        joinEnemy(entry,0,it->origin.line,nullptr);
        ++q.joined;
    }
    if(hidden.stall>=r.reset) hidden.stall=0;
    hidden.accelerated=false;
}
// Reserve all ranks before emitting anything. Only eligible inert bodies can leave.
bool Battle::makeSpace(int slots,int source,bool front) {
    if(slots<1 || slots>4)return false;
    const int empty=4-occupied(false);
    // Skill summons can replace a body even with vacant ranks. Reserve first.
    int required=front ? slots : slots-empty;
    if(required<=0)return true;
    std::array<Unit*,4> plan{};
    int n=0;
    for(int i=0;i<4 && required>0;++i){
        const int pos=front ? i+1 : 4-i;
        for(auto& u:state.units) if(u.alive() && !u.hero() && u.rank==pos && u.def().inert && u.def().summonRank){
            plan[n++]=&u; required-=u.width(); break;
        }
    }
    if(required>(front ? empty : 0))return false;
    for(int i=0;i<n;++i){
        auto& u=*plan[i];
        emit(Type::Displace,source,u.id,u.rank,0,u.kind,0,source?Cause::Ability:Cause::Stall);
        remove(u);
    }
    return true;
}
void Battle::joinEnemy(const Spawn& entry,int source,int line,const EffectRule* rule,int seat){
    auto vacant=std::find_if(state.units.begin()+4,state.units.end(),[](auto& u){return !u.alive();});
    const auto width=book().units[entry.kind].width;
    if(vacant==state.units.end() || occupied(false)+width>4)throw std::logic_error("unreserved ranks");
    int position=occupied(false)+1;
    if(rule){
        position=seat?seat:rule->spawnRank;
        for(auto& u:state.units)if(u.alive() && !u.hero() && u.rank>=position)u.rank+=width;
    }
    hidden.cancel(int(vacant-state.units.begin()));
    int id=hidden.nextEnemy++;
    emit(Type::Reinforce,source,id,0,position,entry.kind,line,rule?Cause::Ability:Cause::Stall);
    if(recording && rule)journal.back().rule=rule;
    spawn(*vacant,entry,id,position);
    vacant->lootEligible=rule && rule->spawnLoot;
    facts64.push_back("join:"+std::to_string(id)+":"+vacant->def().key+":"+(vacant->lootEligible?"eligible":"excluded"));
    if(seat)vacant->kit=&book().units[entry.kind].defaultKit; // replacement descriptors are local, kits have book lifetime
    vacant->ordinal=id-100;
}
