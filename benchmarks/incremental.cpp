#include "adi/ptah.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace adi;
using namespace adi::ptah;
using Clock=std::chrono::steady_clock;
int main() {
    std::cout<<"chains,workers,changed,iteration,reference_us,cold_us,warm_us,evaluated\n";
    for(const int width:{16,512}) {
        std::vector<Claim> claims;
        std::vector<Observation> obs;
        Heads heads;
        for(int i=0;i<4*width;++i) {
            std::string id=std::to_string(i);
            Claim c{id,{id,"read","ledger"},"value",TypedValue{std::int64_t{1},"items"},{}};
            if(i>=width) c.requires_verified.push_back(std::to_string(i-width));
            Observation o;
            o.subject_id=id; o.permission_scope="read"; o.provenance.source="ledger";
            o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=c.expected;
            heads.emplace(c.key,Head{1});obs.push_back(o);claims.push_back(c);
        }
        for(unsigned workers:{1u,4u,8u}) for(int changed:{0,1,width}){
            VerificationPlan plan(claims);
            (void)plan.refresh(heads,obs,workers);
            for(int j=0;j<9;++j){
                for(int i=0;i<changed;++i)obs[i].provenance.content_sha256=std::to_string(j+100*workers+1000*changed);
                VerificationPlan cold(claims);
                auto a=Clock::now();
                auto reference=verify(claims,heads,obs);
                auto b=Clock::now();
                auto full=cold.refresh(heads,obs,workers);
                auto c=Clock::now();
                auto delta=plan.refresh(heads,obs,workers);
                auto d=Clock::now();
                for(auto& [id,f]:reference){
                    for(const Update* u:{&full,&delta}){
                        const auto& actual=u->report.at(id);
                        if(f.receipt!=actual.receipt || f.reason!=actual.reason || f.verdict!=actual.verdict)
                            throw std::runtime_error("receipt parity failed");
                    }
                }
                if(delta.evaluated.size()!=static_cast<std::size_t>(4*changed))
                    throw std::runtime_error("dirty count");
                auto us=[](auto t){return std::chrono::duration<double,std::micro>(t).count();};
                std::cout<<width<<","<<workers<<","<<changed<<","<<j<<","<<us(b-a)<<","<<us(c-b)<<","<<us(d-c)<<","<<delta.evaluated.size()<<"\n";
            }
        }
    }
}
