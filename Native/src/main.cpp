#include "battle.hpp"
#include <filesystem>
#include <iostream>

int serve(bool audit);
int measure(int argc,char** argv);
namespace battle { void initialize(const std::filesystem::path& path); }

int wmain(int argc,wchar_t** argv) try {
    using namespace battle;
    std::filesystem::path pack;
    if(argc>2 && std::wstring_view(argv[1])==L"--rules") {
        pack=argv[2];
        if(pack.empty()) return 2;
        argc-=2; argv+=2;
    }
    initialize(pack);
    std::wstring_view mode=(argc>1)?argv[1]:L"";
    if(mode==L"serve" && (argc==2 || (argc==3 && std::wstring_view(argv[2])==L"--audit"))) return serve(argc==3);
    if(mode==L"profile" && argc==2){
        const auto& b=book();
        std::cout<<"bark\tgap\t"<<b.expedition.resolve.barkPerGap<<"\n";
        for(auto& u:b.units)if(!u.hero)std::cout<<"unit\t"<<u.key<<"\t"<<u.maxHp<<"\t"<<u.dodge<<"\n";
        for(auto& e:b.effects)std::cout<<"effect\t"<<e.origin.uid<<"\t"<<e.amount<<"\n";
        for(auto& s:b.scenes)for(auto& e:s.enemies)
            if(e.hp!=hpTicks(b.units.at(e.kind).maxHp))return 4;
        return 0;
    }
    if(mode==L"version" && argc==2) {
        std::cout<<kernel<<" "<<book().data<<" "<<generator<<"\n";
        return 0;
    }
    if(mode==L"hit-check" || mode==L"benchmark" || mode==L"ledger" || mode==L"distribution" || mode==L"cohort") {
        if(argc>4) return 2;
        std::string args[4]; char* raw[4]{};
        for(int i=1;i<argc;++i) {
            for(wchar_t c:std::wstring_view(argv[i])) {
                if(c>127) return 2;
                args[i]+=char(c);
            }
            raw[i]=args[i].data();
        }
        return measure(argc,raw);
    }
    std::cerr<<"Battle.exe [--rules file.json] serve [--audit] | version | hit-check | benchmark N workers | ledger N | cohort FIRST COUNT | distribution N\n";
    return 2;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 3;
}
