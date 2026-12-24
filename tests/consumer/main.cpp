#include "adi/checkpoint.hpp"
#include "adi/inventory.hpp"
#include "adi/ptah.hpp"
#include "adi/parallel.hpp"
#include <vector>
int main(){
 const adi::ptah::Checkpoint base{1,"r1",{{"protected","value"}}};
 const adi::ptah::Checkpoint replay{3,"r1",base.records};
 if(adi::ptah::check_retention(base,replay,3).receipt.empty()) return 5;
 if(adi::ptah::check_rollback(base,replay,2,3).receipt.empty()) return 6;
 if(!adi::ptah::VerificationPlan({}).refresh({}, {}, 2).report.empty()) return 4;
 if(adi::ptah::hash_records({{"id","test"}},2).size()!=1) return 3;
 const adi::ptah::Checkpoint upgrade{2,"r2",base.records};
 if(adi::ptah::check_retention(base,upgrade,2).verdict!=adi::ptah::Verdict::refuted) return 7;
 if(adi::ptah::check_retention(base,upgrade,2,"r2").receipt.empty()) return 8;
 const std::vector<int> a={1,2,3};
 const auto result=adi::parallel::ordered_map<int>(a,[](int v){return v*2;},2);
 if(adi::ptah::check_coverage({},1,{}).verdict!=adi::ptah::Verdict::deferred) return 2;
 const auto report=adi::ptah::verify({}, {}, {});
 return result==std::vector<int>{2,4,6}&&report.empty()?0:1;
}
