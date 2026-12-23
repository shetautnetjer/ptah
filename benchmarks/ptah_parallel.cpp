#include "adi/parallel.hpp"
#include "adi/ptah.hpp"
#ifdef _OPENMP
#include <omp.h>
#endif
#include <chrono>
#include <iostream>
#include <numeric>
#include <random>
#include <map>
using namespace adi;
using parallel::Backend;
using Clock=std::chrono::steady_clock;
struct Fixture{std::vector<ptah::Claim> claims;ptah::Heads heads;std::vector<Observation> observations;};
Fixture fixture(int i){
 ptah::Key k{"asset","read","ledger"};ptah::Claim a{"a",k,"value",TypedValue{int64_t(i),"count",0},{}};
 ptah::Claim b{"b",k,"value",TypedValue{int64_t(i),"count",0},{"a"}};
 Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision=(i%4==1?"1":"2");o.uncertainty.abstained=false;o.fields["value"]=TypedValue{int64_t(i+(i%4==2)),"count",0};
 Fixture f{{a,b},{{k,ptah::Head{2}}},{o}};if(i%4==3){o.fields["value"].data=int64_t(i+1);f.observations.push_back(o);}return f;
}
struct Result{std::string a,b; bool operator==(const Result&)const=default;};
Result one(const Fixture& f){auto r=ptah::verify(f.claims,f.heads,f.observations);auto str=[](const ptah::Finding& x){return std::to_string(static_cast<int>(x.verdict))+":"+x.reason+":"+x.receipt;};return {str(r.at("a")),str(r.at("b"))};}
int main(){
#ifdef _OPENMP
 omp_set_dynamic(0);
#endif
 std::mt19937 rng(1011);
 for(size_t n:{128u,4096u,16384u}){
 std::vector<Fixture> in;in.reserve(n);for(size_t i=0;i<n;i++)in.push_back(fixture(int(i)));
 auto ref=parallel::ordered_map<Fixture>(in,one,1,Backend::serial);
 std::vector<std::pair<Backend,unsigned>> arms={{Backend::serial,1}};for(unsigned w:{2u,4u,8u,16u,32u}){arms.push_back({Backend::threads,w});if(parallel::openmp_available())arms.push_back({Backend::openmp,w});}
 std::map<std::pair<Backend,unsigned>,std::vector<double>> times;
 for(int k=0;k<6;k++){std::shuffle(arms.begin(),arms.end(),rng);for(auto arm:arms){auto t=Clock::now();auto got=parallel::ordered_map<Fixture>(in,one,arm.second,arm.first);auto e=Clock::now();if(got!=ref)return 3;if(k)times[arm].push_back(std::chrono::duration<double,std::milli>(e-t).count());}}
 for(auto [arm,values]:times){std::sort(values.begin(),values.end());std::cout<<n<<" "<<static_cast<int>(arm.first)<<" "<<arm.second<<" "<<values[2]<<"\n";}
 }
}
