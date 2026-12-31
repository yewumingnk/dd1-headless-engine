void Battle::sync64(Unit& t){
    for(auto& x:state.units)if(&x!=&t&&x.alive()&&x.def().pool==t.def().pool){
        x.hp=t.hp;
        if(!x.hp){facts64.push_back("pool_exit:"+std::to_string(t.id)+":"+std::to_string(x.id));emit(Type::Expire,t.id,x.id,x.rank,0,-1);remove(x);}
    }
}
void Battle::transform(Unit& u,int kind,int prior,bool reset){
    int before=u.kind,carry=u.def().carry;bool eligible=u.lootEligible;
    auto& d=book().units.at(kind);
    if(u.def().phase==kind){
        for(auto& x:state.units)if(x.alive()&&!x.hero()&&x.def().link==u.def().baseClass){
            emit(Type::Expire,u.id,x.id,x.rank,0,-1);remove(x);
        }
    }
    if(occupied(false)-u.width()+d.width>4)throw std::logic_error("form_capacity");
    bool returning=reset&&u.priorForm.kind==kind;
    Unit::PriorForm priorState;
    if(returning)priorState=std::move(u.priorForm);
    if(!reset&&d.phase==before&&(d.priorHp||d.priorCooldowns)){
        u.priorForm={before,u.hp,u.performed,u.readyAfter};
    }
    if(reset){
        release65(u);
        hidden.cancel(int(&u-state.units.data()));
        Spawn s{};s.kind=kind;s.hp=carry?max(int(1LL*hpTicks(d.maxHp)*carry/10000),min(prior,hpTicks(d.maxHp))):hpTicks(d.maxHp);
        if(returning&&u.def().priorHp)s.hp=min(priorState.hp,hpTicks(d.maxHp));
        s.kit=d.defaultKit;int seat=u.rank;
        if(u.guardedBy||u.guarding)detachGuards(u,GuardEnd::Transition);
        spawn(u,s,hidden.nextEnemy++,seat);u.kit=&d.defaultKit;
        if(returning&&book().units.at(before).priorCooldowns){
            if(priorState.ready.size()!=d.defaultKit.size())throw std::logic_error("incompatible form cooldowns");
            u.performed=priorState.performed;u.readyAfter=std::move(priorState.ready);
        }
    }else{
        u.kind=kind;u.kit=&d.defaultKit;u.equipped.resize(u.kit->size());
        for(auto& id:u.equipped)id=++hidden.lastInstance;
        u.readyAfter.assign(u.kit->size(),0);u.uses=u.turnUses=u.readyAfter;
        if(d.configuredSpawn){
            u.mode=d.initial;
            for(size_t j=0;j<u.kit->size();++j)u.readyAfter[j]=u.performed+book().skills[u.kit->at(j)].initialDelay;
        }
    }
    emit(Type::Form,u.id,u.id,before,kind);
    facts64.push_back("form:"+book().units[before].key+">"+d.key);
    u.lootEligible=eligible;
    const auto& wave=book().units.at(before).changeWave;
    if(reset && wave.summonCount && book().units.at(before).phase==kind)wave64(wave,u);
}
void Battle::wave64(const EffectRule& e,Unit& owner){
    int reserved=0;for(auto& x:state.units)if(x.alive()&&x.controlled)++reserved;int space=4-reserved;
    for(auto& u:state.units)if(u.alive()&&!u.hero()&&!(u.def().inert&&u.def().summonRank))space-=u.width();
    if(!space||!hidden.rng.odds(Effects,e.chance))return;
    std::vector<EffectRule::Template> batch;
    int width=0;
    for(int i=0;i<e.summonCount;i++){
        int sum=0;std::vector<EffectRule::Template> choices;
        for(auto& c:e.wave){
            int used=0;
            for(auto& u:state.units)used+=u.alive()&&u.kind==c.kind;
            for(auto& x:batch)used+=x.kind==c.kind;
            if(c.weight>0&&used<c.limit&&width+book().units[c.kind].width<=space){
                choices.push_back(c);sum+=c.weight;
            }
        }
        if(!sum)break;
        int roll=choices.size()==1?0:hidden.rng.pick(Effects,sum);
        for(auto& x:choices)if((roll-=x.weight)<0){batch.push_back(x);width+=book().units[x.kind].width;break;}
    }
    if(!width||!makeSpace(width+reserved,owner.id,false))return;
    for(auto& c:batch){
        auto& d=book().units[c.kind];Spawn s{};s.kind=c.kind;s.hp=hpTicks(d.maxHp);s.kit=d.defaultKit;
        std::vector<int> ranks;
        for(char ch:std::to_string(c.rank))if(ch>='1'&&ch<='4'&&ch-'0'<=occupied(false)+1)ranks.push_back(ch-'0');
        int seat=ranks.empty()?occupied(false)+1:ranks.size()==1?ranks[0]:ranks[hidden.rng.pick(Effects,int(ranks.size()))];
        for(auto& x:state.units)if(x.alive()&&!x.hero()&&x.rank<seat&&seat<x.rank+x.width())seat=x.rank;
        joinEnemy(s,owner.id,0,&e,seat);
        if(c.immediate&&state.round&&hidden.tail>0){
            auto* v=unit(hidden.nextEnemy-1);
            if(v&&v->def().baseActions>0&&hidden.tail<int(hidden.tickets.size())){
                int score=(v->speed()+1+hidden.rng.pick(Initiative,params().die))*16-v->rank;
                int j=hidden.tail++;while(j>hidden.head&&hidden.tickets[j-1].score<score){hidden.tickets[j]=hidden.tickets[j-1];--j;}
                hidden.tickets[j]={int(v-state.units.data()),v->id,1,score};
            }
        }
        facts64.push_back("summon:"+d.key);
    }
}
void Battle::special64(const EffectRule& e,Unit& a,Unit& t){
    if(e.fn=="signal"){facts64.push_back("signal:"+e.signal);return;}
    if(e.fn=="actorDot"){
        if(t.alive()&&!t.carries(e.dotId)){t.timed.push_back({&e,0,a.id});facts64.push_back("attach:"+e.dotId+":"+std::to_string(t.id));}
        return;
    }
    if(e.fn=="clearDebuff"||e.fn=="stealSkill"){
        bool steal=e.fn=="stealSkill";if(steal&&&a==&t)return;
        int n=0,prior=t.size;
        for(int i=0;i<prior;++i){
            auto x=t.effects[i];
            if(!x.origin || (steal ? !x.fromSkill||x.fieldSource.size()!=0||x.origin->op!=Op::Apply||dotKind(x.kind)||x.kind==Buff::Stun||x.kind==Buff::Horror||x.kind==Buff::Mark||x.kind==Buff::ShuffleTick : x.origin->resist!=Resist::Debuff)){
                t.effects[n++]=x;continue;
            }
            if(steal){
                int before=a.size;apply(a,x.source,x.kind,x.amount,x.turns,x.removeAfterBattle,false,x.rule,x.origin,x.requiresGuarded);
                if(a.size>before)a.effects[before].fromSkill=true;
            }
        }
        t.size=n;facts64.push_back(e.fn+":"+std::to_string(prior-n));return;
    }
    if(e.fn=="form"&&t.alive()&&!t.hero()){
        if(occupied(false)-t.width()+book().units.at(e.summonIndex).width>4)return;
        transform(t,e.summonIndex,t.hp,false);
        if(e.amount&2)t.size=0;
        if(e.amount&4)hidden.cancel(int(&t-state.units.data()));
        t.hp=(e.amount&1)?t.maxHp():min(t.hp,t.maxHp());
        return;
    }
    if(e.fn=="cancelTickets"){
        int n=e.amount;
        for(int i=hidden.tail-1;i>=hidden.head&&n>0;--i)if(hidden.tickets[i].instance==t.id){
            for(int j=i;j+1<hidden.tail;++j)hidden.tickets[j]=hidden.tickets[j+1];
            --hidden.tail;--n;
        }
        return;
    }
    if(e.fn=="clearCounter"){t.counterTurns=0;t.counterRule=nullptr;return;}
    if(e.fn=="markLane"){a.marks|=1<<t.rank;facts64.push_back("lane:"+std::to_string(t.rank));}
    if(e.fn=="clearLane")a.marks=0;
    if(e.fn=="control"&&t.hero()&&count(true)>1){if(t.guardedBy||t.guarding)detachGuards(t,GuardEnd::Transition);t.controlled=e.amount;t.master=a.id;facts64.push_back("control:"+std::to_string(t.id));}
    if(e.fn=="capture"&&t.hero()){
        for(auto& v:state.units)if(v.alive()&&v.hero()==a.hero()&&!v.prisoner&&v.def().full>=0){
            if(v.def().baseClass=="drowned_anchor"&&t.trait&&t.trait->virtue)return;
            int hp=v.hp;transform(v,v.def().full,0,true);v.prisoner=t.id;
            if(v.def().carryCurrent){v.poolCap=v.hp+hp;v.hp=v.poolCap;}
            facts64.push_back("capture:"+std::to_string(t.id));break;
        }
    }
    if(e.fn=="clearOthers")for(auto& u:state.units)if(u.alive()&&!u.hero()&&u.id!=a.id){emit(Type::Expire,a.id,u.id,u.rank,0,-1);remove(u);}
    if(e.fn=="kill"){
        if(t.hero()&&t.alive()){facts64.push_back("sacrifice:"+std::to_string(t.id));loseHero(t,a.id);}
        else if(t.hero())return;
        else if(t.def().phase>=0)transform(t,t.def().phase,t.hp,true);
        else {
            if(t.def().baseClass=="crow"){facts64.push_back("escape:"+t.def().key);facts64.push_back("trinket_recovery_check");}
            linked65(t);emit(Type::Expire,a.id,t.id,t.rank,0,-1);remove(t);
        }
    }
}
void Battle::hooks64(int phase,const string& last){
    if(resolving64)return;
    resolving64=true;

    if(phase==1&&state.round>1)for(auto& u:state.units)if(u.alive()&&!u.def().forms.empty()){
        int sum=0;
        for(auto& f:u.def().forms)if(u.intersects(f.mask))sum+=f.weight;
        if(sum){int r=hidden.rng.pick(Effects,sum);
          for(auto f:u.def().forms)if(u.intersects(f.mask)&&(r-=f.weight)<0){transform(u,f.kind,u.hp,false);break;}}
    }
    for(auto& u:state.units)if(u.alive()&&!u.hero()&&!u.def().triggers.empty()){
        if(phase==2&&u.def().configuredSpawn&&!u.def().baseActions)++u.performed;
        auto triggers=u.def().triggers;
        for(auto& h:triggers){
            if(!u.alive()||ended()||u.sum(Buff::Stun))break;
            if(h.type=="death")continue;
            if(state.round<h.minRound)continue;
            if(!h.accessory.empty()&&!std::any_of(state.units.begin(),state.units.end(),[&](auto& v){
                return v.alive()&&v.hero()&&std::any_of(v.trinkets.begin(),v.trinkets.end(),[&](auto& t){return t.item&&t.item->key==h.accessory;});
            }))continue;
            if(h.type=="actor_dot_count"){
                int total=0;for(auto& v:state.units)if(v.alive()&&(v.hero()?h.heroes:h.monsters)&&v.carries(h.dot))++total;
                if(total<h.dotMin||total>h.dotMax||count(true)<h.heroesMin||count(true)>h.heroesMax||
                   10000LL*u.hp<1LL*h.minLife*u.maxHp()||10000LL*u.hp>1LL*h.maxLife*u.maxHp())continue;
            }
            if(h.type=="hp_ratio_threshold" && u.def().localNames.count(h.skill)&&book().skills[u.def().localNames.at(h.skill)].chooseTarget){
                int bit=1<<h.heroesMin;
                if((phase==3||(phase==2&&h.end))&&!(u.spent64&bit)&&count(true)>=h.heroesMin&&count(true)<=h.heroesMax&&10000LL*u.hp<=1LL*h.hp*u.maxHp()){
                    pickedSkill=u.def().localNames.at(h.skill);if(!book().skills[pickedSkill].chooseTarget)throw std::logic_error("selection");choice64=u.id;u.spent64|=bit;
                }
                continue;
            }
            if(h.type=="hp_ratio_threshold"&&((10000LL*u.hp<=1LL*h.hp*u.maxHp())!=h.below))continue;
            if(h.type=="ally_last_damaged"){if(phase!=3||damage64!=h.ally)continue;}
            else if(h.type=="last_skill"){if(phase!=3||h.last!=last)continue;}
            else if(!((phase==1&&h.start)||(phase==2&&h.end)||(phase==3&&h.post)))continue;
            int n=0;for(auto& x:state.units)n+=x.alive()&&!x.hero()&&(!u.def().configuredSpawn||x.id!=u.id)&&x.def().baseClass==h.ally;
            if(n<h.lo||n>h.hi||count(false)<h.min||count(false)>h.max||occupied(false)>h.space)continue;
            Choices menu;targets(u,menu);Choices list;
            for(auto& a:menu)if(h.skill.empty()?!book().skills[a.skill].weights.empty():book().skills[a.skill].native==h.skill){
                list.actions.push_back(a);list.count++;
            }
            if(!list.count)continue;
            int j=(h.skill.empty()||!h.dot.empty())?selectEnemy(u,list):list.count==1?0:hidden.rng.pick(Target,list.count);
            if(j<0)continue;
            auto a=list.actions[j];auto& s=book().skills[a.skill];int z=0;
            if(s.extraCount)for(auto& x:list)if(x.skill==a.skill&&x.target!=a.target)a.targets[z++]=x.target;
            if(u.def().configuredSpawn&&s.cooldown)
                for(size_t p=0;p<u.equipped.size();++p)if(u.equipped[p]==a.iid)u.readyAfter[p]=u.performed+s.cooldown+1;
            facts64.push_back("trigger:"+s.native);auto prior=active;int original=u.id;active=a.skill;use(u,a);active=prior;flushStress();
            if(!ended())decideEnd();
            if(u.id!=original)break;
        }
    }
    resolving64=false;damage64.clear();
}
