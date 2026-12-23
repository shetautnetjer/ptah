#include "adi/inventory.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace adi::ptah;
int main() {
    using clock=std::chrono::steady_clock;
    std::cout<<"count,bytes,workers,round,milliseconds\n";
    for(unsigned n:{8u,1024u}){
        Records raw;
        InventoryPolicy policy{}; policy.anchor.epoch=4; policy.authorities={"west","east"}; policy.dependencies.emplace("dataset",42);
        unsigned width=n==8?128:8192;
        for(unsigned j=0;j<n;j++){
            raw.emplace_back(std::to_string(j),std::string(width,char('a'+j%26)));
        }
        for(const auto& entry:hash_records(raw,1)) policy.anchor.members.emplace(entry);
        std::vector<Inventory> views{{"west",policy.anchor,policy.dependencies},{"east",policy.anchor,policy.dependencies}};
        std::string reference;
        std::vector<unsigned> levels{1,2,4,8,16,32,0};
        for(int round=-1;round<7;round++){
            std::rotate(levels.begin(),levels.begin()+1,levels.end());
            for(auto w:levels){
                auto begin=clock::now();
                auto answer=checked_evaluation(policy,raw,w?w:inventory_workers(raw),[&]() -> const auto& {return views;},
                    [](const std::string& id){return Finding{Verdict::verified,"test",id};});
                double ms=std::chrono::duration<double,std::milli>(clock::now()-begin).count();
                if(reference.empty()) reference=answer.receipt;
                if(answer.verdict!=Verdict::verified || answer.receipt!=reference || reference.empty())
                    throw std::runtime_error("result mismatch");
                if(round>=0) std::cout<<n<<","<<width<<","<<w<<","<<round<<","<<ms<<"\n";
            }
        }
    }
}