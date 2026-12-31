#pragma once
namespace battle {
// A unique choice spends no random word. Multiple slots retain zero weights.
inline int weightedSlot(Dice& dice,const auto& weights,int size,int sum,int& roll) {
    assert(size>0 && size<=int(weights.size()) && sum>0);
    if(size==1) return 0;
    int left=roll=dice.pick(Stream::Target,sum);
    for(int i=0;i<size;++i){
        if(left<weights[i])return i;
        left-=weights[i];
    }
    throw std::logic_error("inconsistent selection mass");
}
inline int weightedSlot(Dice& dice,const auto& weights,int size,long long sum,long long& roll) {
    if(size==1)return 0;
    if(sum<=2147483647)roll=dice.pick(Stream::Target,int(sum));
    else{
        u64 span=u64(sum),cut=(0ULL-span)%span,v;
        do{++dice.draws[int(Stream::Target)];v=Dice::next(dice.value[int(Stream::Target)]);}while(v<cut);
        roll=static_cast<long long>(v%span);
    }
    long long left=roll;
    for(int i=0;i<size;i++)if((left-=weights[i])<0)return i;
    throw std::logic_error("invalid mass");
}
struct Extension {
    Recipients targets{};
    int available=0,gate=-1;
};
inline Extension extendTargets(Dice& dice,int primary,const Recipients& others,int count,int chance){
    Extension result;
    result.targets[0]=primary;
    Recipients pool{};
    if(!primary || count<1 || count>3 || chance<1 || chance>10000)
        throw std::logic_error("invalid extra target request");
    for(int id:others) if(id){
        if(id==primary || result.available==3 || std::find(pool.begin(),pool.end(),id)!=pool.end())
            throw std::logic_error("invalid extra target pool");
        pool[result.available++]=id;
    }
    int n=result.available;
    if(!n)return result;
    if(chance<10000 && (result.gate=dice.pick(Stream::Target,10000))>=chance)return result;
    for(int i=1;i<=count && n;++i){
        int slot=dice.pick(Stream::Target,n);
        result.targets[i]=pool[slot];
        pool[slot]=pool[--n];
    }
    return result;
}
}
