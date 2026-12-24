// Fixed graph. Each group has a trace root and protected outcome children.
// Optional file: one whitespace-separated stable ID and value per line, roots first.
#include "adi/ptah.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace adi;
using namespace adi::ptah;
using Clock=std::chrono::steady_clock;
using Rows=std::vector<std::pair<std::string,std::string>>;

Rows fixture(int argc,char** argv) {
    Rows rows;
    if(argc==1){
        for(int i=0;i<304;++i){
            auto id="case"+std::to_string(i);
            rows.emplace_back(id+".trace","trace"+std::to_string(i));
            for(int j=0;j<18;++j)
                rows.emplace_back(id+"."+std::to_string(j),std::to_string(i*18+j));
        }
    }else{
        std::ifstream in(argv[1]);
        std::string id,value;
        while(in>>id){
            if(!(in>>value)) throw std::runtime_error("missing value");
            rows.emplace_back(id,value);
        }
        if(!in.eof()) throw std::runtime_error("read");
    }
    if(rows.empty()) throw std::runtime_error("no records");
    return rows;
}
void parity(const Report& a,const Report& b) {
    if(a.size()!=b.size()) throw std::runtime_error("size");
    for(auto& [id,f]:a){
        const auto& g=b.at(id);
        if(f.receipt!=g.receipt || f.verdict!=g.verdict || f.reason!=g.reason)
            throw std::runtime_error("result differs");
    }
}
int main(int argc,char** argv) try {
    std::vector<Claim> claims;
    Heads heads;
    std::vector<Observation> initial;
    std::set<std::string> known;
    for(auto& [id,value]:fixture(argc,argv)){
        Claim c{id,{id,"read","host"},"value",TypedValue{value},{}};
        const auto dot=id.rfind('.');
        if(dot==std::string::npos || dot==0 || dot+1==id.size())
            throw std::runtime_error("expected GROUP.trace or GROUP.FIELD");
        if(!known.insert(id).second) throw std::runtime_error("duplicate claim");
        auto root=id.substr(0,dot)+".trace";
        if(!known.contains(root)) throw std::runtime_error("expected GROUP.trace before child");
        if(root!=id) c.requires_verified.push_back(root);
        claims.push_back(c);
        heads.emplace(c.key, Head{1});
        Observation o;
        o.subject_id=id;
        o.permission_scope="read";
        o.provenance.source="host";
        o.provenance.revision="1";
        o.uncertainty.abstained=false;
        o.fields["value"]=c.expected;
        initial.push_back(o);
    }
    if(!claims.front().id.ends_with(".trace")) throw std::runtime_error("expected trace");
    VerificationPlan warm(claims);
    auto previous=warm.refresh(heads,initial).report;
    if(std::any_of(previous.begin(),previous.end(),[](auto& p){return p.second.receipt.empty();}))
        throw std::runtime_error("baseline");
    std::cout<<"cycle,scenario,claims,full_ms,indexed_ms,incremental_ms,evaluated,invalidated\n";
    // One untimed-for-report conditioning cycle, then twelve balanced repeats.
    for(int cycle=-1;cycle<12;++cycle){
        auto obs=initial;
        auto refresh=[&](const std::string& scenario,int phase){
            Report full;
            Update indexed,delta;
            std::array<double,3> ms{};
            VerificationPlan cold(claims);
            for(int j=0;j<3;++j){
                int mode=(j+cycle+phase+3)%3;
                auto start=Clock::now();
                if(mode==0) full=verify(claims,heads,obs);
                else if(mode==1) indexed=cold.refresh(heads,obs);
                else delta=warm.refresh(heads,obs);
                ms[mode]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            }
            parity(full,indexed.report);
            parity(full,delta.report);
            if(delta.invalidated!=invalidated(previous,full) || indexed.evaluated.size()!=claims.size())
                throw std::runtime_error("invalidation");
            bool fail=scenario=="fault" || scenario=="missing";
            if((full.at(claims.front().id).verdict==Verdict::verified)==fail)
                throw std::runtime_error("unexpected root");
            if(scenario=="unchanged" && !delta.evaluated.empty()) throw std::runtime_error("cache miss");
            if(scenario=="all" && delta.evaluated.size()!=claims.size()) throw std::runtime_error("stale cache");
            previous=std::move(full);
            if(cycle>=0) std::cout<<cycle<<","<<scenario<<","<<claims.size()<<","<<ms[0]<<","
                <<ms[1]<<","<<ms[2]<<","<<delta.evaluated.size()<<","<<delta.invalidated.size()<<"\n";
        };
        refresh("unchanged",0);
        obs.front().fields["value"]=TypedValue{std::string("changed-evidence")};
        refresh("fault",1);
        obs.erase(obs.begin());
        refresh("missing",2);
        obs=initial;
        refresh("restored",3);
        for(auto& o:obs) o.provenance.content_sha256="fresh";
        refresh("all",4);
        obs=initial;
        refresh("all_restored",5);
    }
} catch(const std::exception& error) {
    std::cerr<<"Replay unavailable: "<<error.what()<<"\n";
    return 1;
}
