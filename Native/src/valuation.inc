// The same evaluator supplies live unit queries and optional private traces.
int Unit::evaluate(Buff b,Ledger* log,int field) const {
    int base=0,lo=-2147483647,hi=2147483647;
    bool scale=false;
    const char* unit="percentage_point_bp";
    int slot=-1;
    switch(b){
    case Buff::MaxHp: base=hpTicks(baseHp()); unit="hp_ticks"; scale=true;lo=HP_SCALE;slot=1;break;
    case Buff::Speed: base=baseSpeed();unit="speed";slot=2;break;
    case Buff::Protection:base=baseProt();lo=0;hi=8000;slot=1;break;
    case Buff::Dodge:base=baseDodge();slot=1;break;
    case Buff::Crit:base=baseCrit();slot=0;break;
    case Buff::Precision:base=baseAcc();slot=0;break;
    case Buff::DamageReceived:case Buff::Healing:case Buff::HealingReceived:
    case Buff::Damage:case Buff::ReliefReceived:case Buff::StressHealing:case Buff::StressReceived:unit="relative_bp";break;
    case Buff::ResolveBonus:base=resolveBonus;break;
    case Buff::DeathResist:base=def().deathResist;
        if(!book().expedition.resolve.enabled) return base;
        lo=0;hi=book().expedition.resolve.deathCap;break;
    case Buff::BlightResist:base=def().blightResist;break;
    case Buff::BleedResist:base=def().bleedResist;break;
    case Buff::DebuffResist:base=def().debuffResist;break;
    case Buff::MoveResist:base=def().moveResist;break;
    case Buff::StunResist:base=def().stunResist;break;
    case Buff::TrapResist:base=def().trapBase;break;
    case Buff::DiseaseResist:base=def().diseaseResist;break;
    default:break;
    }
    if(log){
        log->unit=unit; log->base=base; log->lo=lo;log->hi=hi;
        log->origin=slot<0?def().origin.uid:slot==2?equipmentRef(0)+"+"+equipmentRef(1):equipmentRef(slot);
        if(scale)log->rounding="exact_ticks_10000";
    }
    int v=scale?0:base;
    auto add=[&](int amount,bool active,const char* source,const char* condition){
        int before=v;
        if(active)v+=amount;
        if(log)log->steps.push_back({source,std::to_string(id),condition,"add",amount,before,v,active});
    };
    if(resolveLevel>=0)for(auto& curve:def().growth)if(curve.stat==b)
        add(curve.values.at(resolveLevel),true,curve.field.c_str(),"resolve_level");
    auto mods=[&](Buff stat){
        if(!log){v+=sum(stat);return;}
        std::vector<Part> items;
        int actual=sum(stat,&items),before=v;
        for(auto& x:items){
            add(x.value,x.active,x.origin.empty()?x.source.c_str():x.origin.c_str(),x.condition.c_str());
            auto& row=log->steps.back();row.refs=x.refs;
            row.instance+="/"+(x.instance.empty()?x.source:x.instance);
            if(scale || stat==Buff::DodgeScale)row.operation="add_relative_bp";
        }
        if(v-before!=actual)throw std::logic_error("audit contribution mismatch");
    };
    if(b==Buff::StunResist)mods(Buff::Recovery);
    mods(b);
    if(b==Buff::Speed || b==Buff::Damage){
        add(b==Buff::Speed?params().door_spd:params().door_dmg,door()&&def().altDoor.empty(),"death_door","at_door");
        add(b==Buff::Speed?params().scar_spd:params().scar_dmg,!door() && scar,"scar","scar_without_door");
    }
    if(b==Buff::Dodge){
        add(field,true,"field","caller_context");
        if(trait && sum(Buff::DodgeScale)){
            base=max(0,v);v=0;mods(Buff::DodgeScale);scale=true;
            if(log)log->rounding="nearest_half_up";
        }
    }
    if(scale){
        int bp=v;
        if(b==Buff::MaxHp){
            v=hpCapacity(baseHp(),bp);
        }else v=nearest(base,10000+bp);
        if(log)log->steps.push_back({"scale",std::to_string(id),"always","multiply_1_plus_bp",bp,base,v,true});
    }
    int result=clamp(v,lo,hi);
    if(log && result!=v)log->steps.push_back({"bounds",std::to_string(id),"outside","clamp",0,v,result,true});
    return result;
}
int Unit::maxHp() const {return poolCap?poolCap:evaluate(Buff::MaxHp);}
int Unit::protection() const {return evaluate(Buff::Protection);}
int Unit::defense(int field) const {return evaluate(Buff::Dodge,nullptr,field);}
int Unit::survival() const {return evaluate(Buff::DeathResist);}
int Unit::speed() const {return evaluate(Buff::Speed);}
