#include "adi/parallel.hpp"
#include "adi/ptah.hpp"
#include <atomic>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
using namespace adi;
struct Guard { std::atomic<int>& active; explicit Guard(std::atomic<int>& a):active(a){++active;} ~Guard(){--active;} };
struct AssignmentResult{
    int value{};
    AssignmentResult()=default;
    explicit AssignmentResult(int v):value(v){}
    AssignmentResult(const AssignmentResult&)=default;
    AssignmentResult(AssignmentResult&&)=default;
    AssignmentResult& operator=(AssignmentResult&& other){
        if(other.value==77)throw std::runtime_error("assignment fixture");
        value=other.value;return *this;
    }
};
void require(bool b,const char* what){if(!b)throw std::runtime_error(what);}
int main(){
    using adi::parallel::Backend;
    std::vector<int> xs(1027);std::iota(xs.begin(),xs.end(),0);
    auto reference=parallel::ordered_map<int>(xs,[](int x){return x*3;},1,Backend::serial);
    for(auto backend:{Backend::threads,Backend::openmp}) {
        if(backend==Backend::openmp&&!parallel::openmp_available()) continue;
        for (unsigned workers:{1u,2u,3u,8u,32u}) {
            auto actual=parallel::ordered_map<int>(xs,[](int x){return x*3;},workers,backend);
            require(actual==reference,"ordered results");
            std::atomic<int> entries{0};
            auto all=parallel::ordered_map<int>(xs,[&](int x){++entries;return x;},workers,backend);
            require(all==xs&&entries==int(xs.size()),"exactly once");
        }
        bool failed=false;
        std::atomic<int> active{0};std::vector<int> sentinel{314};
        try{sentinel=parallel::ordered_map<int>(xs,[&](int x){Guard g(active);if(x==77)throw std::runtime_error("fixture");return x;},8,backend);}
        catch(const std::runtime_error&){failed=true;}
        require(failed&&active==0&&sentinel==std::vector<int>{314},"worker exception joins and no partial destination");
        failed=false;std::vector<AssignmentResult> target(1);target[0].value=314;
        try{target=parallel::ordered_map<int>(xs,[](int x){return AssignmentResult(x);},8,backend);}
        catch(const std::runtime_error&){failed=true;}
        require(failed&&target.size()==1&&target[0].value==314,"result assignment exception no partial destination");
    }
    auto empty=parallel::ordered_map<int>({},[](int x){return x;},32,Backend::threads);require(empty.empty(),"empty batch");
    auto single=parallel::ordered_map<int>(std::span<const int>(xs).first(1),[](int x){return x+8;},32,Backend::threads);require(single==std::vector<int>{8},"small batch");
    bool rejected=false;try{(void)parallel::ordered_map<int>(xs,[](int x){return x;},0,Backend::threads);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"zero worker bound");
    rejected=false;try{(void)parallel::ordered_map<int>(xs,[](int x){return x;},33,Backend::threads);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"excess workers");
    if(!parallel::openmp_available()){
        rejected=false;try{(void)parallel::ordered_map<int>(xs,[](int x){return x;},8,Backend::openmp);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"unavailable backend");
    }
    rejected=false;try{(void)parallel::ordered_map<int>(xs,[](int x){if(x==77)throw std::runtime_error("fixture");return x;},8,Backend::threads);}catch(const std::runtime_error&){rejected=true;}require(rejected,"worker error not returned as successful batch");
    // Real legacy Ptah, one independent job per trusted snapshot, internal dependency graph remains serial.
    std::vector<int> ids(128);std::iota(ids.begin(),ids.end(),0);
    auto verify_one=[](int i){
        ptah::Key key{"subject","read","source"};
        ptah::Claim claim{"c",key,"value",TypedValue{int64_t(i),"count",0},{}};
        ptah::Claim dep{"d",key,"value",TypedValue{int64_t(i),"count",0},{"c"}};
        ptah::Heads heads{{key,ptah::Head{2}}};
        Observation obs;
        obs.subject_id=key.subject;obs.permission_scope=key.scope;obs.provenance.source=key.source;
        obs.provenance.revision=i%4==1?"1":"2";obs.uncertainty.abstained=false;
        obs.fields["value"]=TypedValue{int64_t(i+(i%4==2)),"count",0};
        std::vector<Observation> observations{obs};
        if(i%4==3){auto different=obs;different.fields["value"].data=int64_t(i+1);observations.push_back(different);}
        auto result=ptah::verify({claim,dep},heads,observations);
        std::string all;
        for(auto id:{"c","d"}){const auto& item=result.at(id);all+=std::to_string(static_cast<int>(item.verdict))+":"+item.reason+":"+item.receipt+"|";}
        return all;
    };
    auto scalar=parallel::ordered_map<int>(ids,verify_one,1,Backend::serial);
    auto threaded=parallel::ordered_map<int>(ids,verify_one,8,Backend::threads);
    require(scalar==threaded&&scalar[0]!=scalar[1]&&scalar[1]!=scalar[2]&&scalar[2]!=scalar[3],"legacy verifier receipt parity");
    if(parallel::openmp_available())require(scalar==parallel::ordered_map<int>(ids,verify_one,8,Backend::openmp),"legacy OpenMP receipt parity");
    std::cout<<"parallel ordered and error-isolation tests passed\n";
}
