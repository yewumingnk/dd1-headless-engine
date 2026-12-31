#pragma once
#include "battle.hpp"
#include <string>

namespace display {
using namespace battle;
using std::string;
using std::to_string;
inline constexpr string_view categories[]={"battle","round","turn","use","hit","miss","crit","damage","heal","dot","cure","resist","move","death","door","stress","status","retreat","end","error","corpse","expire","no_heal","skip","light","resolve","recover_trait","heart","act_out","refuse","comment","disease","disease_check","stall_warning","reinforce","vacate","hp_loss","resolve_skipped","surprise","guard","guard_end","intercept","form","counter","passive","miss_conversion","source_mod"};
static_assert(sizeof(categories)/sizeof(categories[0])==int(Type::SourceMod)+1);
inline constexpr string_view results[]={"战斗中","胜利","全队阵亡","撤退成功","规则待补","异常中断"};
inline constexpr string_view causes[]={"直接伤害","击杀","暴击","同伴暴击","死门","同伴阵亡","跳过行动","撤退","治疗暴击","命中自疗","抵抗致死","进入死门","脱离死门","流血","中毒","拖延","技能效果","意志检定","心脏病发","同伴喊话","性情反应","防护抵消","恐惧"};
static_assert(std::size(causes)==int(Cause::Horror)+1);
inline constexpr string_view actNames[]={"照常行动","喊话施压","自行移动","拒绝行动","自行选招","伤害自己","标记自己","攻击同伴",
    "自我减压","全队减压","激励同伴","激励全队","自我恢复","消耗物品"};
inline constexpr string_view responseNames[]={"移动","治疗","增益","物品","撤退","自己受击","自己闪避","同伴受击","同伴闪避",
    "同伴命中","同伴未命中","同伴移动","抵抗特殊效果"};
static_assert(std::size(responseNames)==int(Reaction::Count) && std::size(actNames)==int(Act::Consume)+1);
inline string traitLabel(const Trait& trait) { return (trait.virtue?"美德 · ":"折磨 · ")+trait.label; }
inline string percent(int value) {
    int rem=std::abs(value%100);
    return (value<0?"-":"")+to_string(std::abs(value/100))+(rem?"."+to_string(rem/10)+(rem%10?to_string(rem%10):""):"")+"%";
}
inline string points(int value) {
    string s=percent(value);
    s.pop_back();
    return s;
}
inline string caption(const Unit& u) {
    string s(u.def().label);
    if(!u.hero()) s+=" "+to_string(u.ordinal);
    return s;
}
inline string label(const Observation& view,int id) {
    for(auto& unit:view.units) if(id && unit.id==id) {
        if(!unit.hero()) return "敌方 "+to_string(unit.ordinal);
        string title=caption(unit);
        if(book().expedition.resolve.enabled)
            for(auto& peer:view.units) if(peer.id && peer.id!=id && peer.hero() && peer.kind==unit.kind)
                return title+" #"+to_string(id);
        return title;
    }
    if(id>=101 && book().expedition.stall.enabled) return "敌方 #"+to_string(id);
    return "场地";
}
inline string effectLabel(int k,int value) {
    auto b=Buff(k);
    if(value<0) {
        if(b==Buff::Protection) return "防护降低";
        if(b==Buff::Speed) return "速度降低";
        if(b==Buff::Healing) return "治疗降低";
        if(b==Buff::PoisonChance) return "中毒概率降低";
    }
    string label(buffNames[k]);
    if(b>=Buff::Dodge && b!=Buff::Stealth && b!=Buff::Horror && value) label+=value>0?"提升":"降低";
    return label;
}
inline string scope(const EffectRule* rule,Kind owner) {
    if(rule && rule->guardedEffect) return "受守护时 ";
    if(!rule || rule->requiredSkill.empty()) return {};
    if(owner>=0) {
        const auto& names=book().units[owner].localNames;
        if(const auto found=names.find(rule->requiredSkill);found!=names.end())
            return string(skillName(found->second))+" ";
    }
    return rule->requiredSkill+" ";
}
inline string effect(int k,int value,int turns,const EffectRule* rule=nullptr,Kind owner=-1) {
    if(k<0) return "击退";
    auto b=Buff(k);
    string s=scope(rule,owner)+effectLabel(k,value);
    string duration=turns==-1?" · 本场":"×"+to_string(turns);
    if(b==Buff::Horror) return s+" · 行动前基础压力 +"+to_string(value)+duration;
    if(b==Buff::Mark || b==Buff::Stun || b==Buff::Stealth) return s+duration;
    string amount=(b==Buff::Blight||b==Buff::Bleed||b==Buff::BurnHit||b==Buff::Burn||b==Buff::Speed)?to_string(std::abs(value)):percent(std::abs(value));
    return s+" "+amount+duration+(rule && !rule->clearDebuffValid?" · 不可清除":"");
}
inline string hpExact(int v){
    auto s=to_string(v/HP_SCALE);
    if(v%HP_SCALE){s+="."+to_string(HP_SCALE+v%HP_SCALE).substr(1);while(s.back()=='0')s.pop_back();}
    return s;
}
inline bool hpState(Type t){
    switch(t){
    case Type::Damage: case Type::Heal: case Type::HpLoss: case Type::Dot: case Type::Corpse:
    case Type::Heart: case Type::Resolve: case Type::Recover: case Type::Illness: case Type::NoHeal:return true;
    default:return false;
    }
}
inline string describe(const Event& e,const Observation& s) {
    auto a=label(s,e.source), t=label(s,e.target);
    auto before=to_string(e.before),after=to_string(e.after),delta=before+" → "+after;
    if(hpState(e.type))delta=to_string(hpPanel(e.before))+" → "+to_string(hpPanel(e.after));
    auto why=string(causes[int(e.cause)]);
    auto origin=[&](){return e.ability==Invalid?string():string(skillName(e.ability));};
    auto recipient=[&](){
        if(e.rule) for(const auto& u:s.units) if(u.id==e.target) return u.kind;
        return Kind(-1);
    };
    switch(e.type) {
    case Type::Battle: return "第 "+after+" 场 · "+((e.value<0 || e.value==10000)?"明亮光照":"光照 "+points(e.value));
    case Type::Light: return "光照 "+points(e.before)+" → "+points(e.after)+" · "+origin()+
        " "+(e.detail>0?"+":"")+points(e.detail)+(e.after-e.before!=e.detail?"（已达边界）":"");
    case Type::Resolve: case Type::Recover: {
        auto& trait=book().expedition.resolve.traits[e.detail];
        return t+(e.type==Type::Resolve?" 获得":" 解除")+traitLabel(trait)+(e.before==e.after?"":" · 生命上限 "+delta)
            +(e.value?"，当前生命减少 "+hpExact(e.value):"");
    }
    case Type::Illness: {
        const auto& entries=book().expedition.illness.entries;
        auto old=e.value>=0?"，替换"+entries[e.value].label:string();
        return t+" 患上"+entries[e.detail].label+old+(e.before==e.after?"":" · 生命上限 "+delta);
    }
    case Type::Immune: return t+(e.detail==0?" 未触发疾病":e.detail==1?" 抵抗疾病":e.detail==2?" 疾病重复或不相容":" 疾病栏不可替换");
    case Type::StallWarning: return e.detail?"拖延警告 · 全队基础压力 +"+to_string(e.value):"拖延警告 · 敌方加速呼援";
    case Type::Reinforce: if(e.source) return e.target?book().units[e.detail].label+" 技能召唤 · "+after+" 号位 · #"+to_string(e.target):string("技能召唤未入场 · 空间不足");
    return book().units[e.detail].label+" 增援入场 · "+after+" 号位 · #"+to_string(e.target);
    case Type::Displace: return book().units[e.detail].label+(e.source?" 让出召唤位置 · ":" 让出增援位置 · ")+before+" 号位";
    case Type::Heart: return t+(e.detail?" 在死门时心脏病发":" 心脏病发，进入死门");
    case Type::ActOut: return a+" "+book().expedition.resolve.traits[e.value].label+" · "+string(actNames[e.detail])+
        (e.target && e.target!=e.source?" → "+t:"");
    case Type::Refuse: return a+" 拒绝"+string(responseNames[e.detail]);
    case Type::Feedback: return a+" 喊话 · "+string(responseNames[e.detail]);
    case Type::Round: return "第 "+after+" 回合开始";
    case Type::Turn: return a+" 行动 · "+after+" 号位";
    case Type::Use: {
        string text=a+" 施放「"+string(skillName(e.detail))+"」";
        if(e.detail>=0 && book().skills[e.detail].random) return text+" · 随机选中 "+t;
        if(!e.targets.front()) return text+((e.source==e.target)?"":" → "+t);
        for(int id:e.targets) if(id) text+=(id==e.target?" → ":"、")+label(s,id);
        return text;
    }
    case Type::Hit: case Type::Miss: return a+(e.type==Type::Hit?" 命中 ":" 未命中 ")+t+" · "+percent(e.detail);
    case Type::Crit: return a+" 暴击 · 最大伤害倍率 1.5";
    case Type::ResolveSkipped: return t+" 压力已降至 "+after+" · 本次免检";
    case Type::Guard: return a+" 守护 "+t+" · "+after+" 次受护者行动";
    case Type::GuardEnd: return a+" 对 "+t+" 的守护结束";
    case Type::Form: return a+" 切换形态";
    case Type::Counter: return a+" 反击状态 "+to_string(e.after);
    case Type::Conversion: return a+(e.after?" 未命中转命中":" 未命中未转化");
    case Type::SourceMod: if(e.source>=101 && e.target>=101)return a+" 友军伤害修正 "+to_string(e.value)+" bp"; return a+" 压力修正 "+to_string(e.before)+" → "+to_string(e.after);
    case Type::Passive: return a+" 触发被动";
    case Type::Intercept: return a+" 为 "+t+" 代挡 "+origin();
    case Type::Surprise: return e.after==int(Surprise::Heroes)?"我方受到突袭 · 重排站位":"敌方受到突袭 · 首轮后动";
    case Type::HpLoss: return t+" "+why+"扣血 "+hpExact(e.detail)+" · 生命 "+delta;
    case Type::Damage:
        if(e.cause==Cause::Absorbed) return t+" 防护抵消伤害 · 死门未检定（推定）";
        return t+" 受到 "+(e.source==0?hpExact(e.detail):to_string(e.detail))+" 点伤害 · 生命 "+delta;
    case Type::Heal: return (e.cause==Cause::SelfHeal?origin()+(e.value?"命中，自疗暴击 · ":"命中，自疗 · "):e.value?"治疗暴击 · ":"治疗 · ")+t+" 生命 "+delta+(e.source!=0 && e.after-e.before<1LL*e.detail*HP_SCALE?"（达到上限）":"");
    case Type::Dot: return t+" "+(e.cause==Cause::Normal?"流血与中毒合计":why)+" "+to_string(e.detail)+" · 生命 "+delta;
    case Type::Cure: return t+(e.before?" 清除 "+before+" 层流血或中毒":" 无流血或中毒可清除");
    case Type::Resist:
        if(e.detail==-1 && !e.value) return t+" 抵抗乱位";
        if(e.detail==-2) return t+(e.value<0?" 未触发压力恢复":" 未触发压力增加");
        if(e.detail==-3) return t+" 未触发效果";
        if(e.detail==int(Buff::Horror)) return t+" 未触发恐惧";
        return t+" 抵抗"+(e.detail<0?string(e.value<0?"拉近":"击退"):effectLabel(e.detail,e.value));
    case Type::Move: return a+" 移动 · 站位 "+delta;
    case Type::Death: return t+(e.detail?" 尸体已清除":" 阵亡");
    case Type::Door: return t+" "+why+(e.cause==Cause::Saved?" · 死抗 "+percent(e.detail):e.cause==Cause::Leave?(e.detail?" · 获得心脏病后遗症":" · 获得死门后遗症"):"");
    case Type::Stress:
        if(e.cause==Cause::Resolve && e.source!=e.target) why="同伴美德";
        return t+" 压力 "+delta+" · "+why;
    case Type::Status: return t+" "+effect(e.detail,e.value,e.after,e.rule,recipient());
    case Type::Retreat: return "第 "+after+" 次撤退 · "+percent(e.detail)+(e.value?" 成功":" 失败，消耗行动");
    case Type::End: return "战斗结束 · "+string(results[e.after]);
    case Type::Error: return string(results[e.after])+" · "+string(reasons[e.detail]);
    case Type::Corpse: return t+" 留下尸体 · 生命 "+to_string(hpPanel(e.after));
    case Type::Expire: return t+(e.detail<0?" 尸体消失":" "+scope(e.rule,recipient())+effectLabel(e.detail,e.value)+"结束");
    case Type::NoHeal: return origin()+"未命中，不触发自疗 · 生命 "+delta;
    case Type::Skip: return a+(e.detail==4?" 可用招式均在冷却，行动结束":e.detail==3?" 多招权重全零，行动结束":e.detail==1?" 眩晕，跳过行动":e.detail==2?
        " 所选技能的目标均已眩晕且被排除，跳过行动":" 无合法目标，跳过行动");
    }
    return {};
}
}



