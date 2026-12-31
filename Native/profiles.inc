b.retainOnTransit=true;
char mode[64]={}; auto n69=GetEnvironmentVariableA("DD_CAMPAIGN_PROFILE",mode,64);require(n69>0&&n69<64,"campaign profile");
if(string(mode)=="base"){
b.expedition.resolve.barkPerGap=2;
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_b82e646e12221dee7424545539a6ef81"){require(e.amount==18,"effect origin");e.amount=20;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_9c6b3c0f4cc60269060145ab601056bb"){require(e.amount==8,"effect origin");e.amount=10;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_793f6b93267076e7b8d790361815d14e"){require(e.amount==8,"effect origin");e.amount=10;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_369660f559543c3d2351e6f135e990bf"){require(e.amount==7,"effect origin");e.amount=9;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_15fce312b44d849cdb6b404c431d6f0d"){require(e.amount==18,"effect origin");e.amount=20;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_c6d4ecf766c39e8897df0381908c2879"){require(e.amount==12,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_fa19623a86d93ee9ed256f26e43b28d2"){require(e.amount==2,"effect origin");e.amount=4;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_87837ee3a5904b83bb9d1919caafc113"){require(e.amount==2,"effect origin");e.amount=3;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_22aa84a92d478af917ae720575db390f"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_57c5f222bc714765851f3030ae8fd17b"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_02144390e97bb7c108d6589e65f57620"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
for(auto& s:b.scenes)for(auto& e:s.enemies)e.hp=hpTicks(b.units.at(e.kind).maxHp);}
else if(string(mode)=="radiant"){
b.expedition.resolve.barkPerGap=2;
b.p.flee_stress=20;
b.p.pass_stress=5;
b.p.casualty_odds=5000;
b.p.casualty_stress=12;
b.p.door_self=8;
b.p.door_self_repeat=4;
b.p.door_companion=4;
b.p.door_companion_repeat=2;
b.p.door_companion_odds=2500;
b.p.door_companion_odds_repeat=2500;
b.p.stress_odds=5000;
b.lighting.bands.at(0).heroDodge=750;
b.lighting.bands.at(0).heroCrit=0;
b.lighting.bands.at(0).monsterAccuracy=0;
b.lighting.bands.at(0).monsterCrit=0;
b.lighting.bands.at(0).monsterDamage=0;
b.lighting.bands.at(0).stressDamage=0;
b.lighting.bands.at(0).stressChance=0;
b.lighting.bands.at(1).heroDodge=400;
b.lighting.bands.at(1).heroCrit=0;
b.lighting.bands.at(1).monsterAccuracy=0;
b.lighting.bands.at(1).monsterCrit=100;
b.lighting.bands.at(1).monsterDamage=0;
b.lighting.bands.at(1).stressDamage=1000;
b.lighting.bands.at(1).stressChance=500;
b.lighting.bands.at(2).heroDodge=0;
b.lighting.bands.at(2).heroCrit=100;
b.lighting.bands.at(2).monsterAccuracy=500;
b.lighting.bands.at(2).monsterCrit=200;
b.lighting.bands.at(2).monsterDamage=1000;
b.lighting.bands.at(2).stressDamage=2000;
b.lighting.bands.at(2).stressChance=1000;
b.lighting.bands.at(3).heroDodge=0;
b.lighting.bands.at(3).heroCrit=200;
b.lighting.bands.at(3).monsterAccuracy=1000;
b.lighting.bands.at(3).monsterCrit=300;
b.lighting.bands.at(3).monsterDamage=1500;
b.lighting.bands.at(3).stressDamage=3000;
b.lighting.bands.at(3).stressChance=2500;
b.lighting.bands.at(4).heroDodge=0;
b.lighting.bands.at(4).heroCrit=300;
b.lighting.bands.at(4).monsterAccuracy=1250;
b.lighting.bands.at(4).monsterCrit=500;
b.lighting.bands.at(4).monsterDamage=2500;
b.lighting.bands.at(4).stressDamage=4000;
b.lighting.bands.at(4).stressChance=3500;
for(auto& s:b.scenes)for(auto& e:s.enemies)e.hp=hpTicks(b.units.at(e.kind).maxHp);}
else if(string(mode)=="new_game_plus"){
b.expedition.resolve.barkPerGap=4;
b.p.flee_stress=25;
b.p.pass_stress=7;
b.p.casualty_odds=8000;
b.p.casualty_stress=15;
b.p.door_self=9;
b.p.door_self_repeat=5;
b.p.door_companion=5;
b.p.door_companion_repeat=3;
b.p.door_companion_odds=3300;
b.p.door_companion_odds_repeat=3300;
b.p.stress_odds=5500;
b.lighting.bands.at(0).heroDodge=250;
b.lighting.bands.at(0).heroCrit=0;
b.lighting.bands.at(0).monsterAccuracy=0;
b.lighting.bands.at(0).monsterCrit=0;
b.lighting.bands.at(0).monsterDamage=0;
b.lighting.bands.at(0).stressDamage=0;
b.lighting.bands.at(0).stressChance=0;
b.lighting.bands.at(1).heroDodge=0;
b.lighting.bands.at(1).heroCrit=0;
b.lighting.bands.at(1).monsterAccuracy=0;
b.lighting.bands.at(1).monsterCrit=100;
b.lighting.bands.at(1).monsterDamage=0;
b.lighting.bands.at(1).stressDamage=1000;
b.lighting.bands.at(1).stressChance=500;
b.lighting.bands.at(2).heroDodge=0;
b.lighting.bands.at(2).heroCrit=100;
b.lighting.bands.at(2).monsterAccuracy=500;
b.lighting.bands.at(2).monsterCrit=250;
b.lighting.bands.at(2).monsterDamage=1000;
b.lighting.bands.at(2).stressDamage=2500;
b.lighting.bands.at(2).stressChance=1500;
b.lighting.bands.at(3).heroDodge=0;
b.lighting.bands.at(3).heroCrit=250;
b.lighting.bands.at(3).monsterAccuracy=1000;
b.lighting.bands.at(3).monsterCrit=350;
b.lighting.bands.at(3).monsterDamage=1750;
b.lighting.bands.at(3).stressDamage=3500;
b.lighting.bands.at(3).stressChance=3000;
b.lighting.bands.at(4).heroDodge=0;
b.lighting.bands.at(4).heroCrit=300;
b.lighting.bands.at(4).monsterAccuracy=1250;
b.lighting.bands.at(4).monsterCrit=600;
b.lighting.bands.at(4).monsterDamage=3000;
b.lighting.bands.at(4).stressDamage=5000;
b.lighting.bands.at(4).stressChance=4000;
for(auto& band:b.lighting.bands)band.monsterCrit+=300;
for(auto& u:b.units)if(!u.hero&&!u.inert)u.maxHp=(u.maxHp*(10000+2000)+5000)/10000;
{auto& u=b.units.at(lookup(b.units,"brigand_sapper_D"));
u.maxHp=200;
u.dodge=2500;
}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_b82e646e12221dee7424545539a6ef81"){require(e.amount==18,"effect origin");e.amount=22;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_9c6b3c0f4cc60269060145ab601056bb"){require(e.amount==8,"effect origin");e.amount=12;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_793f6b93267076e7b8d790361815d14e"){require(e.amount==8,"effect origin");e.amount=12;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_369660f559543c3d2351e6f135e990bf"){require(e.amount==7,"effect origin");e.amount=9;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_15fce312b44d849cdb6b404c431d6f0d"){require(e.amount==18,"effect origin");e.amount=20;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_c6d4ecf766c39e8897df0381908c2879"){require(e.amount==12,"effect origin");e.amount=4;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_fa19623a86d93ee9ed256f26e43b28d2"){require(e.amount==2,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_87837ee3a5904b83bb9d1919caafc113"){require(e.amount==2,"effect origin");e.amount=3;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_22aa84a92d478af917ae720575db390f"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_4cfd0ba522a103bbead20a9ebd1e869f"){require(e.amount==3,"effect origin");e.amount=4;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_6aa0e71752dcf7544c1aaa2925637578"){require(e.amount==22,"effect origin");e.amount=24;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_c122fee0afc9f1225b2da97f5c9dbd8b"){require(e.amount==10,"effect origin");e.amount=12;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_57c5f222bc714765851f3030ae8fd17b"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
{int hits=0;for(auto& e:b.effects)if(e.origin.uid=="s64_02144390e97bb7c108d6589e65f57620"){require(e.amount==5,"effect origin");e.amount=6;++hits;}require(hits==1,"overlay coverage");}
for(auto& s:b.scenes)for(auto& e:s.enemies)e.hp=hpTicks(b.units.at(e.kind).maxHp);}
else require(false,"unknown profile");