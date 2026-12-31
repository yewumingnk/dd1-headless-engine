#pragma once
#include <array>
#include <algorithm>
#include <stdexcept>
namespace battle {
struct Turn {
    int slot, instance, ordinal, score;
};
struct RoundQueue {
    std::array<Turn,32> tickets{};
    int head=0, tail=0;
    void clear(){ *this=RoundQueue{}; }
    void cancel(int slot){
        tail=int(std::remove_if(tickets.begin()+head,tickets.begin()+tail,
            [slot](Turn t){return t.slot==slot;})-tickets.begin());
    }
    template<class Roll>
    void schedule(int slot,int iid,int base,int bonus,Roll roll){
        if(head || slot<0 || slot>=8 || iid<=0 || base<0 || base>4 ||
           bonus<0 || bonus>1 || tail+base+bonus>32)
            throw std::invalid_argument("initiative bounds");
        for(int i=0;i<tail;i++)
            if(tickets[i].slot==slot || tickets[i].instance==iid)
                throw std::invalid_argument("duplicate initiative");
        if(!base)return;
        for(int n=1;n<=base+bonus;++n){
            Turn t{slot,iid,n,roll()};
            int j=tail++;
            while(j && tickets[j-1].score<t.score){
                tickets[j]=tickets[j-1];--j;
            }
            tickets[j]=t;
        }
    }
    Turn pop(){
        if(head==tail)throw std::logic_error("empty initiative");
        return tickets[head++];
    }
};
}
