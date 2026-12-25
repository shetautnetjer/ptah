#include "adi/revision.hpp"
#include "adi/replay_choice.hpp"
#include "adi/workspace.hpp"
#include "adi/simulation.hpp"
#ifdef TEST_PERSISTENT
#include "adi/persistent.hpp"
#endif
#include "adi/trace.hpp"
#include "adi/checkpoint.hpp"
#include "adi/inventory.hpp"
#include "adi/ptah.hpp"
#include "adi/parallel.hpp"
#include <vector>
int main(){
 adi::ptah::RevisionSession session("installed");
 if(!session.receipts().empty()) return 33;
 {
    using namespace adi::ptah;
    InventoryPolicy p{{"host","review"},{1,{}},{{"format",1}}};
    for (const auto& [id,h] : hash_records(revision_records("installed",{}),1))
        p.anchor.members.emplace(id,h);
    auto read = [&] { return std::vector<Inventory>{{"host",p.anchor,p.dependencies},
                                                   {"review",p.anchor,p.dependencies}}; };
    (void)session.refresh(p,{},read);
    const auto bytes = session.checkpoint();
    RevisionSession restart("installed");
    restart.restore(bytes,adi::Sha256::hash_hex(bytes));
    ++p.anchor.epoch;
    if (restart.refresh(p,{},read).coverage.empty()) return 34;
 }
 const adi::ptah::Documents docs{{"doc",{"a needle"}}};
 int orders=0;
 if(!adi::ptah::simulate({1,1},2,[&](const auto&){ ++orders; return true; }) || orders!=2) return 14;
#ifdef TEST_PERSISTENT
 adi::ptah::PersistentIndex db(":memory:");
 if(!db.replace({"sample","main"},"","r1",docs) ||
    db.find({"sample","main"},"r1","needle").size()!=1) return 15;
#endif
 adi::ptah::WorkspaceIndex work;
 auto pinned=work.publish({"sample","main"},{},"r1",docs);
 if(!pinned || pinned->find("needle").matches.size()!=1) return 13;
 if(adi::ptah::LiteralIndex(docs).find("needle").size()!=1) return 9;
 const std::vector<adi::ptah::Fact> facts{{"file","doc",{},{},{}}};
 if(!adi::ptah::trace_changes(docs,{},facts).invalidated.contains("file")) return 10;
 const adi::ptah::Checkpoint watched{1,"r1",{{"file","text s:file:absent"}}};
 const adi::ptah::Checkpoint same{2,"r1",watched.records};
 if(adi::ptah::choose_replay(watched,{"a","b"},{{"a",same},{"b",same}},2).status!=adi::ptah::ChoiceStatus::ambiguous) return 16;
 if(adi::ptah::check_watch(watched,same,2).receipt.empty()) return 11;
 if(!adi::ptah::check_watch(watched,{2,"r1",{{"file","text s:env:absent"}}},2).receipt.empty()) return 12;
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
