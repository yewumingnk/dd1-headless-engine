// The host supplies an ordered observation, never a replacement HP value.
void Battle::clearFrame(){
    journal.clear(); checks.clear(); impacts.clear(); skillLog.clear(); decisions.clear(); stressLog.clear(); reliefLog.clear();
    traitLog.clear(); illnessLog.clear(); statusLog.clear(); stallLog.clear();
}
void Battle::cleanup(Unit& u){
    int kept=0;
    for(int j=0;j<u.size;++j){
        const auto e=u.effects[j];
        if(e.removeAfterBattle || (e.turns<0 && !state.clock.uid.empty())){
            emit(Type::Expire,e.source,u.id,e.turns,0,int(e.kind),e.amount);
            if(recording) journal.back().rule=e.rule;
        }else u.effects[kept++]=e;
    }
    u.size=kept;
}
void Battle::tick(Unit& u,Pace pace){
    int kept=0;
    for(int i=0;i<u.size;++i){
        auto e=u.effects[i];
        if(e.pace==pace && e.turns>0 && --e.turns==0){
            emit(Type::Expire,e.source,u.id,1,0,int(e.kind),e.amount);
            if(recording) journal.back().rule=e.rule;
        }else u.effects[kept++]=e;
    }
    u.size=kept;
}
void Battle::clockEvent(string_view op,int serial,int instance,int code,string_view origin,Pace pace,Observation& arrival,bool first){
    auto& c=state.clock;
    if(!admitted || c.uid.empty() || serial!=c.serial+1 || serial>1000000) throw std::invalid_argument("clock_order");
    bool consumable=op=="travel" && !c.pending && !c.closed && state.status==Status::Running &&
        (travel.op=="ill"||travel.op=="cure"||travel.op=="hurt_pct"||travel.op=="block"||travel.op=="refresh"||travel.op=="stress"||travel.op=="clean"||travel.op=="purge"||travel.op=="replace"||travel.op=="buff"||travel.op=="light") && instance==state.actor;
    if(!consumable && !c.pending && state.status==Status::Running) throw std::invalid_argument("clock_in_combat");
    if(c.home && op!="week" && op!="attach") throw std::invalid_argument("already_home");
    if(c.closed && !count(true) && op!="home")throw std::invalid_argument("expedition_failed");
    if(first){clearFrame();++state.seq;}
    ++c.serial;
    if(op=="end"){
        if(c.pending || c.closed) throw std::invalid_argument("already_closed");
        for(auto& u:state.units) if(u.id && u.hero()){
            if(u.guardedBy) releaseGuard(u,GuardEnd::Transition);
            cleanup(u);
            tick(u,Pace::Encounter);u.hp=min(u.hp,u.maxHp()); // field layers count completed combats, all cleared at home
            u.counterTurns=0;u.counterRule=nullptr;
        }
        ++c.ends;c.closed=true;c.label="战末清理";
        return;
    }
    if(!consumable && !c.pending && !c.closed) throw std::invalid_argument("close_battle_first");
    if(op=="travel"){
#include "travel.inc"
    }else if(op=="walk_pressure" || op=="reverse_pressure"){
        auto& u=state.units[instance-1];
        if(!u.alive() || marchSeed<0)throw std::invalid_argument("walk_pressure");
        auto old=hidden.rng; auto prior=state.status;
        hidden.rng=Dice(u32(marchSeed));state.status=Status::Running;
        marchLight=state.lightBP;marching=outsideHall=true;backing=op=="reverse_pressure";
        stress(u,code,0,Cause::Normal);
        flushStress();
        marching=outsideHall=backing=false;hidden.rng=old;marchLight=marchSeed=-1;
        state.status=count(true)?prior:Status::Lost;
        c.label="行军压力";
    }else if(op=="abandon"){
        if(!count(true) || code<0 || code>200) throw std::invalid_argument("bad_abandon");
        auto& policy=book().scenes[state.scene];
        if(!policy.canRetreat)throw std::invalid_argument("no_exit");
        c.pending=false;c.closed=true;
        state.status=Status::Running;
        for(int n=0;n<policy.leaveCost && count(true)>1;++n){
            int roll=hidden.rng.pick(Stream::Retreat,count(true));
            for(auto& u:state.units)if(u.alive()&&u.hero()&&!roll--){
                facts64.push_back("exit_cost:"+std::to_string(u.id));loseHero(u,u.id);break;
            }
        }
        marchLight=state.lightBP;
        marching=true;
        for(auto& u:state.units)if(u.id && u.hero() && u.alive())stress(u,code,0,Cause::Retreat);
        flushStress();
        marching=false;
        state.status=count(true)?Status::Retreated:Status::Lost;
        c.label="远征撤离";
    }else if(op=="begin"){
        if(!c.pending) throw std::invalid_argument("already_started");
        c.pending=false;c.label.clear();start(&arrival);
    }else if(op=="touch"){
        if(instance<1 || instance>int(admitted->heroes.size())) throw std::invalid_argument("clock_target");
        auto& target=state.units[instance-1];
        const int hp=target.hp, stress=target.stress, old=target.size;
        if(state.scene>=0 && target.alive() && (code==12||code==11) &&
           hp<=hpTicks(max(1,hpEvent(target.maxHp(),code==12?2500:2000)))){
            auto prior=state.status;state.status=Status::Running;
            marching=outsideHall=true;marchLight=state.lightBP;
            suffer(target,max(1,hpEvent(target.maxHp(),code==12?2500:2000)),0,false,false,Cause::Normal);
            flushStress();marching=outsideHall=false;marchLight=-1;
            state.status=count(true)?prior:Status::Lost;
            c.label="历史触碰";return;
        }
        if(!march(instance,code)) throw std::invalid_argument("unresolved_or_invalid_march");
        if(old>target.size) emit(Type::Cure,0,instance,old-target.size,0);
        if(hp!=target.hp) emit(hp>target.hp?Type::Damage:Type::Heal,0,instance,hp,target.hp,std::abs(hp-target.hp));
        if(stress!=target.stress){
            emit(Type::Stress,0,instance,stress,target.stress);
            if(target.trait && !target.trait->virtue && target.stress<=book().expedition.resolve.deactivate)
            {
                if(state.scene<0)throw std::invalid_argument("field_trait_transition");
                changeTrait(target,nullptr);
            }
        }
        c.label=code==30?"止血":code==31?"解毒":"行军变化";
    }else if(op=="attach"){
        // Explicitly isolated, post-proc controlled inputs for testing the clocks.
        if(!c.fixture || c.home!=(pace==Pace::Week)) throw std::invalid_argument("clock_fixture_only");
        if(instance<1 || instance>int(admitted->heroes.size())) throw std::invalid_argument("clock_target");
        auto& u=state.units[instance-1];
        if(!u.alive() || u.size>120) throw std::invalid_argument("clock_target");
        const EffectRule* rule=nullptr;
        for(auto& e:book().effects) if(e.origin.uid==origin){
            if(rule) throw std::invalid_argument("ambiguous_effect");
            rule=&e;
        }
        if(!rule || rule->op!=Op::Apply || rule->turns<1 || rule->battleLong || rule->annotated() ||
            !rule->unresisted.empty() || rule->cleanse || rule->guardedEffect || !rule->status.empty() ||
            !rule->tag.empty()) throw std::invalid_argument("unsupported_effect");
        auto add=[&](Buff b,int amount){
            if(!((dotKind(b) && pace==Pace::Holder) || b==Buff::BleedResist || b==Buff::BlightResist || b==Buff::StunResist))
                throw std::invalid_argument("unsupported_clock_kind");
            apply(u,0,b,amount,rule->turns,rule->removeAfterBattle,false,nullptr,rule);
            u.effects[u.size-1].pace=pace;
        };
        add(rule->buff,rule->amount);
        for(auto& part:rule->secondary) add(part.buff,part.amount);
        c.label="附着 · 受控输入";
    }else if(op=="stay"){c.label="原地停留";}
    else if(op=="corridor"){c.label="走廊入口 · 未跨格";}
    else if(op=="forward" || op=="back" || op=="door" || op=="room" || op=="return_room"){
        // Inputs are completed crossings. Waiting, the entrance and starting
        // an encounter are different events. One expedition ticket owns every draw on this crossing.
        if(op=="door"){++c.doors;c.label="经过门口";return;}
        const auto combatDice=hidden.rng;
        if(marchSeed>=0)hidden.rng=Dice(u32(marchSeed));
        const bool crossed=op=="forward" || op=="back";
        for(auto& u:state.units) if(u.id && u.hero() && u.alive()){
            if(!crossed)continue;
            // Finite holder layers use completed crossings. Pulse owns DOT/Horror once.
            bool pulseDue=false; long long cost=0;
            for(int j=0;j<u.size;++j){
                auto& e=u.effects[j];
                if(e.pace!=Pace::Holder || e.turns<=0)continue;
                if(atTurnOpen(e.kind))pulseDue=true;
                else --e.turns;
            }
            if(pulseDue){
                auto prior=state.status;
                for(int j=0;j<u.size;++j)if(dotKind(u.effects[j].kind))cost+=u.effects[j].amount;
                if(cost && cost*HP_SCALE>=u.hp && (marchSeed<0 || marchLight<0))throw std::invalid_argument("expedition_ticket_required");
                if(marchLight<0)marchLight=state.lightBP;
                state.status=Status::Running;
                marching=outsideHall=true;backing=op=="back";
                pulse(u,true);
                for(int j=0;j<u.size && u.alive();++j){
                    auto& e=u.effects[j];
                    if(e.kind==Buff::Horror && e.pace==Pace::Holder && e.turns>0){
                        --e.turns;
                        stress(u,e.amount,e.source,Cause::Horror);
                    }
                }
                flushStress();
                marching=outsideHall=backing=false;
                state.status=count(true)?prior:Status::Lost;
            }
            expire(u,-1);
        }
        hidden.rng=combatDice;marchSeed=marchLight=-1;
        if(op=="forward"){++c.steps;c.label="走廊前进";}
        if(op=="back"){++c.back;c.label="走廊后退";}
        if(!count(true)){c.label="远征失败 · 全员阵亡";return;}
        if(op=="room" || op=="return_room"){++c.rooms;c.label=op=="room"?"进入房间":"返回已清房间";}
        for(auto& u:state.units) if(u.id && u.hero() && u.alive()) tick(u,crossed?Pace::Tile:Pace::Room);
    }else if(op=="home"){
        for(auto& u:state.units) if(u.id && u.hero()){
            for(int i=0;i<u.size;++i){
                const auto& e=u.effects[i];
                emit(Type::Expire,e.source,u.id,e.turns,0,int(e.kind),e.amount);
            }
            u.size=0;u.hp=min(u.hp,u.maxHp());
        }
        if(c.expeditionScope && c.pending){
            // Expeditions may end through starvation or a noncombat objective before the first fight.
            c.pending=false;c.closed=true;
            state.status=count(true)?Status::Won:Status::Lost;
        }
        c.home=true;c.label="离开远征";
    }else if(op=="week"){
        if(!c.home) throw std::invalid_argument("week_requires_home");
        ++c.weeks;c.label="周次推进";
        for(auto& u:state.units) if(u.id && u.hero() && u.alive()) tick(u,Pace::Week);
    }else throw std::invalid_argument("unknown_clock");
}



