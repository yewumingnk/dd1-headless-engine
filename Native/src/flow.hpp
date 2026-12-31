// Included inside the battle namespace after Event. Rules generate typed work,
// not new player submissions. FIFO across generations, priority + ID among siblings.
enum class Scope { Event, Target, Cast, Turn, Round, Wave, Battle };
struct Listener {
    string id;
    int on, produce, priority;
    Scope scope=Scope::Event;
    bool live=false;
    int holder=0;
};
struct Signal {
    int id=0,parent=0,kind=0,holder=0,source=0,requested=0,actual=0,instance=0;
    int action=0,turn=0,round=0,wave=0,battle=0;
    Draws draws{};
};
struct Job {
    Signal event;
    Listener rule;
    std::vector<string> path;
};
struct Receipt {
    Signal event;
    string rule,outcome;
    int ordinal,count;
};
class Flow {
    std::vector<Listener> rules;
    std::map<int,Signal> roots;
    std::map<int,size_t> prefix;
    std::map<string,int> counts;
    std::set<std::tuple<string,int,int,int,int>> spent;
    std::set<int> dead;
    int turn=0,round=0,wave=0,battle=0,child=0;
    bool terminal=false;
    void children(Signal e,const std::vector<string>& history) {
        for(auto& r:rules) if(e.kind==r.on) pending.push_back({e,r,history});
    }
public:
    std::deque<Job> pending;
    std::vector<Receipt> done;
    string fault;
    void bind(std::vector<Listener> plan) {
        if(!roots.empty()||!pending.empty()) throw std::logic_error("late binding");
        std::set<string> ids;
        for(auto& r:plan) if(r.id.empty()||!ids.insert(r.id).second||r.produce>=0)
            throw std::invalid_argument("invalid trigger");
        std::sort(plan.begin(),plan.end(),[](auto& a,auto& b){return std::tie(a.priority,a.id)<std::tie(b.priority,b.id);});
        rules=std::move(plan);
    }
    void newWave(){++wave;}
    void push(Signal e) {
        if(rules.empty())return;
        if(auto it=roots.find(e.id);it!=roots.end()){
            auto& a=it->second;
            if(a.parent!=e.parent||a.kind!=e.kind||a.holder!=e.holder||a.source!=e.source||
               a.requested!=e.requested||a.actual!=e.actual||a.instance!=e.instance||a.draws!=e.draws)
                throw std::logic_error("conflicting delivery");
            return;
        }
        if(e.id<1||!fault.empty())throw std::logic_error("invalid root");
        if(e.kind==int(Type::Battle)){
            if(!pending.empty())throw std::logic_error("unfinished prior battle");
            ++battle;wave=1;round=turn=0;terminal=false;dead.clear();spent.clear();
        }
        if(e.kind==int(Type::Round))++round;
        if(e.kind==int(Type::Turn))++turn;
        if(e.kind==int(Type::Death))dead.insert(e.actual);
        if(e.kind==int(Type::End)||e.kind==int(Type::Error))terminal=true;
        e.action=e.parent?e.parent:e.id;e.turn=turn;e.round=round;e.wave=wave;e.battle=battle;
        if(!roots.empty()&&e.id<=roots.rbegin()->first)throw std::logic_error("out of order");
        prefix.emplace(e.id,done.size());roots.emplace(e.id,e);
        children(e,{});
    }
    // Checkpoints are an event prefix and interleaved dispatch cursors. Rebuilding
    // runs no game operations, callbacks or RNG. Only unconsumed jobs may fire.
    void checkpoint(std::ostream& out) const {
        out<<"flow45 "<<rules.size()<<' '<<roots.size()<<' '<<done.size()<<'\n';
        for(auto& r:rules)out<<std::quoted(r.id)<<' '<<r.on<<' '<<r.produce<<' '<<r.priority<<' '<<int(r.scope)<<' '<<r.live<<' '<<r.holder<<'\n';
        for(auto& [id,e]:roots){
            out<<prefix.at(id)<<' '<<e.id<<' '<<e.parent<<' '<<e.kind<<' '<<e.holder<<' '<<e.source<<' '<<e.requested<<' '<<e.actual<<' '<<e.instance<<' '<<e.wave;
            for(auto v:e.draws)out<<' '<<v;
            out<<'\n';
        }
        if(!out||!fault.empty())throw std::logic_error("not clean");
    }
    static Flow restore(std::istream& in){
        Flow f;string magic;size_t nr,n,nd;
        if(!(in>>magic>>nr>>n>>nd)||magic!="flow45")throw std::logic_error("version");
        std::vector<Listener> plan;
        for(size_t i=0;i<nr;++i){
            Listener r;int s;
            if(!(in>>std::quoted(r.id)>>r.on>>r.produce>>r.priority>>s>>r.live>>r.holder)||s<0||s>int(Scope::Battle))throw std::logic_error("listener");
            r.scope=Scope(s);plan.push_back(r);
        }
        f.bind(plan);
        auto replay=[&](size_t stop){
            if(stop>nd||stop<f.done.size())throw std::logic_error("cursor");
            while(f.done.size()<stop)if(!f.step())throw std::logic_error("missing job");
        };
        for(size_t i=0;i<n;++i){
            size_t cursor;Signal e;
            if(!(in>>cursor>>e.id>>e.parent>>e.kind>>e.holder>>e.source>>e.requested>>e.actual>>e.instance>>e.wave))throw std::logic_error("truncated");
            for(auto& v:e.draws)if(!(in>>v))throw std::logic_error("draws");
            replay(cursor);f.wave=e.wave;f.push(e);
        }
        replay(nd);return f;
    }
    bool step(){
        if(!fault.empty())throw std::logic_error(fault);
        if(pending.empty())return false;
        auto j=pending.front();auto e=j.event;auto& r=j.rule;
        if(r.holder)e.holder=r.holder;
        int key=e.id;
        switch(r.scope){
            case Scope::Target: case Scope::Cast:key=e.action;break;
            case Scope::Turn:key=e.turn;break;
            case Scope::Round:key=e.round;break;
            case Scope::Wave:key=e.wave;break;
            case Scope::Battle:key=e.battle;break;
            default:break;
        }
        string result="fired";
        if(r.live && (terminal||dead.count(e.holder)))result=terminal?"ended":"dead";
        else if(std::find(j.path.begin(),j.path.end(),r.id)!=j.path.end()){
            fault="trigger cycle: "+r.id;throw std::logic_error(fault);
        } else if(!spent.emplace(r.id,e.holder,e.battle,key,r.scope==Scope::Target?e.actual:0).second)result="already applied";
        pending.pop_front();
        e.parent=e.id;e.id=--child;e.kind=r.produce;
        if(result=="fired"){
            ++counts[r.id];j.path.push_back(r.id);children(e,j.path);
        }
        done.push_back({e,r.id,result,int(done.size()+1),counts[r.id]});
        return true;
    }
    void drain(){while(step()){}}
};
