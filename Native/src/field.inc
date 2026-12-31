// Trusted campaign bridge. Carry layers only with immutable effect provenance.
void readLayers(const V& rows,Admission& a,int i){
    if(!rows.IsArray() || rows.Size()>120)throw Err("entry_layers");
    for(auto& r:rows.GetArray()){
        fields(r,{"iid","source","origin","kind","amount","remaining","battle_only","clock"});
        auto uid=field(r,"origin");
        const EffectRule* rule=nullptr;
        for(auto& z:book().effects)if(z.origin.uid==uid){
            if(rule)throw Err("ambiguous_origin");
            rule=&z;
        }
        if(!rule || rule->op!=Op::Apply || rule->removeAfterBattle || rule->battleLong ||
           !rule->secondary.empty() || !rule->unresisted.empty() || rule->annotated() ||
           !get(r,"battle_only").IsFalse() || rule->amount!=number(r,"amount") ||
           field(r,"kind")!=effectCodes[int(rule->buff)])throw Err("unverified_layer");
        bool dot=rule->buff==Buff::Bleed || rule->buff==Buff::Blight;
        if(field(r,"clock")!=(dot?"turn_open":"turn_end") ||
           !(dot || rule->buff==Buff::StressReceived || rule->buff==Buff::Mark || rule->buff==Buff::StressHealing ||
             rule->buff==Buff::Healing || rule->buff==Buff::Speed || rule->buff==Buff::BleedResist ||
             rule->buff==Buff::BlightResist || rule->buff==Buff::PoisonChance || rule->buff==Buff::Recovery))throw Err("unverified_field_clock");
        int id=bounded(r,"iid",1,1000000);
        for(auto& group:a.carried)for(auto& prev:group)if(prev.iid==id)throw Err("duplicate_layer");
        a.carried[i].push_back({rule->buff,id,bounded(r,"source",0,1000000),rule->amount,
            bounded(r,"remaining",1,rule->turns),false,false,nullptr,rule});
    }
}
void fieldTransaction(const V& req,Doc& reply){
    auto& p=reply.GetAllocator();Admission a;
    a.timeline=string(field(req,"timeline"));
    if(a.timeline.empty() || field(req,"rules")!=book().data)throw Err("road_identity");
    auto& rows=get(req,"heroes");
    if(!rows.IsArray() || rows.Empty() || rows.Size()>4)throw Err("road_party");
    std::unordered_set<string> seen;
    for(auto& row:rows.GetArray()){
        fields(row,{"uid","def","max_hp","hp","hp_scale","hp_version","stress","trait","effects"});
        int i=int(a.heroes.size());
        a.uids[i]=string(field(row,"uid"));
        if(a.uids[i].empty() || !seen.insert(a.uids[i]).second)throw Err("road_uid");
        Spawn h{};
        h.kind=keyOf(book().units,field(row,"def"));
        if(!book().units[h.kind].hero)throw Err("road_role");
        a.roadMax[i]=readHp(row,"max_hp");
        h.hp=readHp(row); if(a.roadMax[i]<HP_SCALE || h.hp>a.roadMax[i]) throw Err("road_hp");
        h.stress=bounded(row,"stress",0,199);
        if(!field(row,"trait").empty())h.initialTrait=keyOf(book().expedition.resolve.traits,field(row,"trait"));
        readLayers(get(row,"effects"),a,i);
        a.heroes.push_back(h);
    }
    auto kind=field(req,"kind");
    int id=number(req,"instance"),code=number(req,"code");
    if(kind=="touch"){
        if(id<1 || id>int(rows.Size()) || a.uids[id-1]!=field(req,"uid"))throw Err("clock_identity");
    }else if((kind!="forward" && kind!="back" && kind!="door" && kind!="room" && kind!="return_room" &&
        kind!="stay" && kind!="corridor") || id || code || !field(req,"uid").empty())throw Err("road_op");
    Battle road(a);Observation unused;
    if(req.HasMember("march_seed") || req.HasMember("light_bp")){
        if(kind!="forward" && kind!="back")throw Err("road_ticket");
        road.marchSeed=bounded(req,"march_seed",0,2147483647);
        road.marchLight=bounded(req,"light_bp",0,10000);
    }
    try{road.clockEvent(kind,1,id,code,{},Pace::Holder,unused,true);}
    catch(const std::invalid_argument& e){throw Err(e.what());}
    auto result=array();
    for(int i=0;i<int(rows.Size());++i){
        auto& u=road.observe().units[i];auto v=obj(),layers=array();
        if(req.HasMember("march_seed")){
            put(p,v,"alive",u.alive());
            put(p,v,"entries",road.observe().clock.members[i].door);
        }
        put(p,v,"uid",a.uids[i]);health(p,v,u.hp,a.roadMax[i]);put(p,v,"stress",u.stress);
        put(p,v,"trait",u.trait?u.trait->key:string{});
        for(int j=0;j<u.size;++j){
            auto& b=u.effects[j];
            for(auto& z:get(rows[static_cast<unsigned>(i)],"effects").GetArray())if(number(z,"iid")==b.iid){
                V r;r.CopyFrom(z,p);r["remaining"].SetInt(b.turns);layers.PushBack(r,p);
            }
        }
        put(p,v,"effects",std::move(layers));result.PushBack(v,p);
    }
    put(p,reply,"road",std::move(result));
}

