#include "batch.hpp"
#include "wire.hpp"
#include <chrono>
#include <atomic>
#include <iostream>
#include <iomanip>
#include <latch>
#include <numeric>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

namespace {
using namespace battle;
using Clock=std::chrono::steady_clock;

struct alignas(64) Totals {
    u64 decisions=0, sum=0;
    std::array<u64,6> outcomes{};
    void add(Result r,u32 index) {
        decisions+=r.decisions;
        sum+=(u64(index)+1)*(u64(r.decisions)*256+int(r.status));
        ++outcomes[int(r.status)];
    }
};
u64 peakWorkingSet() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS c{};
    if(!GetProcessMemoryInfo(GetCurrentProcess(),&c,sizeof(c))) throw std::runtime_error("peak memory unavailable");
    return c.PeakWorkingSetSize;
#else
    return 0;
#endif
}
int benchmark(int n,int jobs) {
    if(n<jobs || jobs<1 || jobs>16 || n>2000000) return 2;
    std::latch ready(jobs),start(1),done(jobs);
    std::vector<Totals> totals(jobs);
    std::vector<std::jthread> pool;
    std::atomic<int> failedWarmup{};
    for(int w=0;w<jobs;++w) pool.emplace_back([&,w]{
        FirstLegal choose;
        for(u32 i=0;i<25;++i) {
            auto out=play(book().scene("skirmish"),i,choose,1+int(i));
            if(out.status!=Status::Won && out.status!=Status::Lost) ++failedWarmup;
        }
        ready.count_down(); start.wait();
        for(int i=w;i<n;i+=jobs) {
            auto out=play(book().scene("skirmish"),10000u+i,choose,1+i);
            totals[w].add(out,u32(i));
        }
        done.count_down();
    });
    ready.wait();
    auto begin=Clock::now(); start.count_down(); done.wait();
    const double elapsed=std::chrono::duration<double>(Clock::now()-begin).count();
    u64 peak=peakWorkingSet();
    Totals t;
    for(auto& p:totals) {
        t.decisions+=p.decisions; t.sum+=p.sum;
        for(size_t i=0;i<t.outcomes.size();++i) t.outcomes[i]+=p.outcomes[i];
    }
    u64 complete=t.outcomes[1]+t.outcomes[2]+t.outcomes[3];
    std::cout<<std::setprecision(12)<<"{\"workers\":"<<jobs<<",\"games\":"<<n<<",\"decisions\":"<<t.decisions
        <<",\"complete\":"<<complete<<",\"abnormal\":"<<n-complete<<",\"warmup_abnormal\":"<<failedWarmup.load()
        <<",\"won\":"<<t.outcomes[1]<<",\"lost\":"<<t.outcomes[2]<<",\"retreated\":"<<t.outcomes[3]
        <<",\"missing_rule\":"<<t.outcomes[4]<<",\"interrupted\":"<<t.outcomes[5]
        <<",\"seconds\":"<<elapsed<<",\"decisions_per_second\":"<<t.decisions/elapsed
        <<",\"games_per_second\":"<<complete/elapsed<<",\"peak_working_set_bytes\":"<<peak
        <<",\"checksum\":\""<<wire::hex(t.sum)<<"\"}\n";
    return failedWarmup.load()?3:0;
}

// Exercise an actual state-reading policy, stale actions, exceptions and hidden data isolation.
static bool policyChecks() {
    const int scene=book().scene("skirmish");
    Result reviewed[8]{},base[8]{};
    auto review=[](const PolicyObservation& view,const Choices& choices) {
        if(view.v!=version || view.scenario!="skirmish" || view.count<2 || view.count>8 ||
           view.id<31 || view.id>38 || !view.actor) throw std::logic_error("bad snapshot");
        for(const auto& a:choices) if(a.id!=view.id || a.seq!=view.seq || a.actor!=view.actor)
            throw std::logic_error("mismatched action");
        for(const auto& u:view.units) {
            if(u.scar && (!u.alive || u.door)) throw std::logic_error("hidden scar");
            if(size_t(u.size)!=u.effects.size()) throw std::logic_error("unused effect");
        }
        return baseline(choices);
    };
    batch(scene,10000,reviewed,4,review,31);
    batch(scene,10000,base,1);
    for(int i=0;i<8;++i)
        if(reviewed[i]!=base[i] || reviewed[i].status!=Status::Won) return false;
    auto first=Battle(scene,10000,31).legal().actions[0];
    auto stale=[=](const Choices&){return first;};
    auto invalid=play(scene,10000,stale,32);
    if(invalid.status!=Status::Interrupted || invalid.reason!=Reason::RejectedAction || invalid.decisions!=0) return false;
    auto broken=[](const Choices&) -> Action {throw std::logic_error("policy failed");};
    batch(scene,10000,reviewed,2,broken);
    for(const auto& r:reviewed)
        if(r.status!=Status::Interrupted || r.reason!=Reason::PolicyException || r.decisions) return false;
    auto snapshot=Battle(scene,10000,31).observe();
    auto& u=snapshot.units[0];
    u.scar=true; u.hp=0; u.size=41;
    u.effects.assign(42,{Buff::Bleed,31,7,9,1});
    u.effects[40]={Buff::Blight,70,7,4,3};
    const auto large=forPolicy(snapshot).units[0];
    if(large.size!=41 || large.effects.size()!=41 || large.effects.back().kind!=Buff::Blight ||
       large.effects.back().amount!=4 || large.effects.back().turns!=3) return false;
    u.size=0;
    auto hidden=forPolicy(snapshot).units[0];
    if(!hidden.door || hidden.scar || hidden.size || !hidden.effects.empty()) return false;
    try { batch(scene,10000,reviewed,1,FirstLegal{},2147483645); }
    catch(const std::invalid_argument&) {return true;}
    return false;
}

// A separate untimed pass verifies that disabling event capture does not affect any state.
int ledger(int n) {
    if(n<1 || n>10000) return 2;
    if(!policyChecks()) {std::cerr<<"policy boundary regression\n"; return 6;}
    std::vector<Result> one(n),four(n);
    batch(book().scene("skirmish"),10000,one,1);
    batch(book().scene("skirmish"),10000,four,4);
    for(int i=0;i<n;++i) {
        Battle a(book().scene("skirmish"),10000+i,1,false),b(book().scene("skirmish"),10000+i,1,true);
        std::string hashes;
        for(;;) {
            wire::Doc d; auto& p=d.GetAllocator();
            auto f=wire::frame(p,b);
            if(wire::state(p,a.observe())!=f["state"] || wire::internal(p,a)!=f["internal"] ||
               wire::legal(p,a)!=f["legal"] || !a.events().empty()) {
                std::cerr<<"first mismatch seed="<<10000+i<<" index="<<b.observe().seq<<"\n"; return 3;
            }
            if(!hashes.empty()) hashes+=',';
            hashes+=wire::field(f,"hash");
            if(a.ended()) break;
            auto action=baseline(a.legal());
            if(!a.submit(action) || !b.submit(action)) return 4;
        }
        auto& s=b.observe();
        if(one[i]!=four[i] || one[i]!=Result{s.status,s.reason,s.seq,s.round}) return 5;
        std::cout<<10000+i<<'\t'<<outcomes[int(s.status)]<<'\t'<<s.seq<<'\t'<<hashes<<'\n';
    }
    return 0;
}
// Audit-only cohort output. This shares the production executor and action
// selector. No policy can inspect the frame digest or future event queue.
int cohort(int first,int n) {
    if(first<0 || n<1 || n>250000) return 2;
    auto scene=book().scene("skirmish");
    auto append=[](std::string& s,std::string_view value) {
        if(!s.empty()) s+=',';
        s+=value;
    };
    for(int i=0;i<n;++i) {
        const auto seed=u32(first)+u32(i);
        Battle game(scene,seed,1,true);
        std::string publicFrames,actions,full,firstCritical;
        for(;;) {
            wire::Doc d;
            auto& pool=d.GetAllocator();
            auto frame=wire::frame(pool,game);
            append(full,wire::field(frame,"hash"));
            auto view=wire::obj();
            wire::put(pool,view,"state",std::move(frame["state"]));
            wire::put(pool,view,"legal",std::move(frame["legal"]));
            wire::put(pool,view,"events",std::move(frame["events"]));
            append(publicFrames,wire::digest(wire::encode(view)));
            if(firstCritical.empty()) {
                for(const auto& event:game.events()) {
                    if(event.type!=Type::Status || !event.iid || event.source!=event.target) continue;
                    int left=0;
                    for(const auto& u:game.observe().units) if(u.id==event.target)
                        for(int j=0;j<u.size;++j) if(u.effects[j].iid==event.iid) left=u.effects[j].turns;
                    using std::to_string;
                    append(firstCritical,to_string(game.observe().seq)+":"+to_string(event.source)+":"+
                        to_string(event.detail)+":"+to_string(event.value)+":"+to_string(event.after)+":"+
                        to_string(left)+":"+to_string(event.iid));
                }
            }
            if(game.ended()) break;
            auto a=baseline(game.legal());
            if(view["legal"].Empty() || wire::action(pool,a,true)!=view["legal"][0u]) return 4;
            append(actions,wire::digest(wire::encode(view["legal"][0u])));
            if(!game.submit(a)) return 4;
        }
        const auto& s=game.observe();
        std::cout<<seed<<'\t'<<s.seq<<'\t'<<s.round<<'\t'<<int(s.status)<<'\t'<<int(s.reason)
                 <<'\t'<<publicFrames<<'\t'<<actions<<'\t'<<full<<'\t'<<(firstCritical.empty()?"-":firstCritical)<<'\n';
    }
    return std::cout?0:3;
}
int distribution(int n) {
    if(n<1 || n>2000000) return 2;
    int trials=0,hits=0,crits=0,healCrit=0,falseHeal=0,wild=0;
    std::array<int,10> bins{};
    int fleeTrials=0,fled=0;
    for(int i=0;i<n;++i) {
        Battle game(book().scene("probe"),u32(i),1,true);
        auto& s=game.observe();
        // Condition on a fourth-rank, full-living-roster Judgement without a previous hero action.
        if(s.actor==4) {
            auto action=baseline(game.legal());
            if(key(action.skill)!="judgement" || action.target!=101 || !game.submit(action)) return 3;
            ++trials;
            bool connected=false;
            for(auto& e:game.events()) if(e.source==4) {
                if(e.type==Type::Hit) { ++hits; connected=true; }
                if(e.type==Type::Crit) ++crits;
                if(e.type==Type::Damage && e.detail>=0 && e.detail<=9) ++bins[e.detail];
                if(e.type==Type::Heal) {
                    if(!connected || e.target!=4) ++falseHeal;
                    if(e.after-e.before==6) ++healCrit;
                    else if(e.after-e.before!=3) ++wild;
                }
            }
        }
        Battle retreat(book().scene("retreat"),u32(i));
        auto options=retreat.legal();
        if(!options.count || !retreat.submit(options.actions[options.count-1])) return 4;
        ++fleeTrials;
        fled+=retreat.observe().status==Status::Retreated;
    }
    std::cout<<"{\"seeds\":"<<n<<",\"eligible\":"<<trials<<",\"hits\":"<<hits<<",\"attack_crit\":"<<crits
        <<",\"double_heal\":"<<healCrit<<",\"unexpected_heal\":"<<falseHeal+wild<<",\"damage_bins\":[";
    for(int i=0;i<10;++i) std::cout<<(i?",":"")<<bins[i];
    std::cout<<"],\"retreat_attempts\":"<<fleeTrials<<",\"escaped\":"<<fled<<"}\n";
    return (falseHeal+wild)?5:0;
}
}
int measure(int argc,char** argv) {
    using namespace battle;
    std::string_view mode=argv[1];
    if(mode=="hit-check" && argc==2) {
        int raw,roll;
        while(std::cin>>raw>>roll) {
            if(raw<0 || raw>1000000 || roll<0 || roll>1000000) return 2;
            std::cout<<int(hitTest(raw,roll))<<'\n';
        }
        return std::cin.eof()?0:2;
    }
    if(!GetEnvironmentVariableW(L"LOCALAIHUB_CONTROL_FILE",nullptr,0)) { std::cerr<<"Use tools/manage.ps1 for performance runs.\n"; return 2; }
    auto arg=[&](int at) {
        int n=0;
        if(argc<=at) return 0;
        auto v=std::string_view(argv[at]);
        auto [p,ec]=std::from_chars(v.data(),v.data()+v.size(),n);
        return (ec==std::errc() && p==v.data()+v.size())?n:-1;
    };
    if(mode=="benchmark" && argc==4) return benchmark(arg(2),arg(3));
    if(mode=="ledger" && argc==3) return ledger(arg(2));
    if(mode=="cohort" && argc==4) return cohort(arg(2),arg(3));
    if(mode=="distribution" && argc==3) return distribution(arg(2));
    return 2;
}
