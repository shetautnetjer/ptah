#include "adi/inventory.hpp"
#include "adi/ptah.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace adi;
using namespace adi::ptah;

int checks = 0;
void check(bool ok, const char* desc) {
    if (!ok) throw std::runtime_error(desc);
    ++checks;
}

Observation evidence(const Claim& c, std::uint64_t revision) {
    Observation o;
    o.subject_id = c.key.subject;
    o.permission_scope = c.key.scope;
    o.provenance.source = c.key.source;
    o.provenance.revision = std::to_string(revision);
    o.uncertainty.abstained = false;
    o.fields[c.field] = c.expected;
    return o;
}

void test_incremental() {
    Claim root{"a",{"root","read","ledger"},"value",TypedValue{std::int64_t{7},"items"},{}};
    Claim left=root,right=root,join=root,other=root;
    left.id=left.key.subject="b"; left.requires_verified={"a"};
    right.id=right.key.subject="c"; right.requires_verified={"a"};
    join.id=join.key.subject="d"; join.requires_verified={"b","c"};
    other.id=other.key.subject="e";
    std::vector<Claim> graph{root,left,right,join,other};
    Heads heads;
    std::vector<Observation> obs;
    for(const auto& c:graph){heads[c.key]=Head{2};obs.push_back(evidence(c,2));}
    VerificationPlan plan(graph);
    Report last;
    auto compare=[&](unsigned workers){
        const auto reference=verify(graph,heads,obs);
        const auto u=plan.refresh(heads,obs,workers);
        check(u.report.size()==reference.size(),"all claims returned");
        for(const auto& [id,f]:reference){
            const auto& g=u.report.at(id);
            check(f.verdict==g.verdict && f.reason==g.reason && f.receipt==g.receipt,"reference parity");
        }
        check(u.invalidated==invalidated(last,reference),"invalidation parity");
        last=reference;
        return u.evaluated;
    };
    check(compare(1).size()==5,"initial graph");
    check(compare(4).empty(),"unchanged graph");
    obs[1].fields["value"].data=std::int64_t{8};
    check(compare(4)==std::set<std::string>{"b","d"},"single branch");
    obs[1]=evidence(left,2);
    (void)compare(1);
    auto conflicting=obs[0]; conflicting.fields["value"].data=std::int64_t{9};
    obs.push_back(conflicting);
    check(compare(3).size()==4 && last.at("d").receipt.empty(),"transitive conflict");
    obs.pop_back();
    check(compare(4).size()==4,"restored source");
    heads.erase(root.key);
    check(compare(4).size()==4,"head erased");
    heads[root.key]=Head{2};
    check(compare(1).size()==4,"head restored");
    for(unsigned i=0;i<100;i++){
        auto index=(i*7)%graph.size();
        auto& o=obs[index];
        switch((i/5)%10){
        case 0:o.provenance.content_sha256=std::to_string(i);break;
        case 1:o.settlement_state="pending";break;
        case 2:o.uncertainty.abstained=true;break;
        case 3:o=evidence(graph[index],2);break;
        case 4:o.evidence_kind=EvidenceKind::REMEMBERED;break;
        case 5:o.run_generation.value++;break;
        case 6:o.epoch.value++;break;
        case 7:o.attempt_generation.value++;break;
        case 8:o.provenance.revision="3";break;
        default:o=evidence(graph[index],2);
        }
        (void)compare(1+i%4);
    }
    obs.erase(obs.begin());
    check(compare(2).size()==4,"source deleted");
    bool rejected=false;
    try{(void)plan.refresh(heads,obs,33);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected && compare(2).empty(),"bad budget preserves prior state");
    rejected=false;
    try{VerificationPlan malformed({left,root});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"forward reference rejected");
}

void test_evidence() {
    Claim c{"count", {"asset", "read", "ledger"}, "quantity", TypedValue{std::int64_t{8}, "items"}, {}};
    const auto a = evidence(c, 2);
    const Heads heads{{c.key, Head{2}}};
    auto verdict = [&](const std::vector<Observation>& events) {
        return verify({c}, heads, events).at("count").verdict;
    };
    check(verdict({a}) == Verdict::verified, "measured value");
    check(verdict({a, a}) == Verdict::verified, "repeat observation");
    check(verdict({}) == Verdict::deferred, "missing observation");
    for (auto k : {EvidenceKind::PREDICTION, EvidenceKind::REMEMBERED, static_cast<EvidenceKind>(250)}) {
        auto b = a;
        b.evidence_kind = k;
        check(verdict({b}) == Verdict::deferred, "unverified evidence kind");
        b.fields["quantity"].data = std::int64_t{0};
        check(verdict({a, b}) == Verdict::verified, "prediction cannot overwrite a measurement");
    }
    auto b = a;
    b.evidence_kind = EvidenceKind::VERIFIED_EFFECT;
    check(verdict({b}) == Verdict::verified, "verified effect");
    b.fields["quantity"].data = std::int64_t{9};
    check(verdict({b}) == Verdict::refuted, "counterexample");
    check(verdict({b, a}) == Verdict::deferred, "conflict");
    check(verdict({a, b}) == Verdict::deferred, "reverse conflict");
    b.provenance.revision = "1";
    check(verdict({b, a}) == Verdict::verified, "superseded");
    b.provenance.revision = "3";
    check(verdict({a, b}) == Verdict::deferred, "outdated head");

    auto missing = [&](auto mutate) {
        auto altered = a;
        mutate(altered);
        check(verdict({altered}) == Verdict::deferred, "unsafe witness");
    };
    missing([](auto& o){ o.provenance.source = "other"; });
    missing([](auto& o){ o.subject_id = "sibling"; });
    missing([](auto& o){ o.permission_scope = "write"; });
    missing([](auto& o){ o.run_generation.value++; });
    missing([](auto& o){ o.attempt_generation.value++; });
    missing([](auto& o){ o.epoch.value++; });
    missing([](auto& o){ o.uncertainty.abstained = true; });
    missing([](auto& o){ o.fields.clear(); });
    missing([](auto& o){ o.fields.at("quantity").unit = "bytes"; });
    missing([](auto& o){ o.fields.at("quantity").data = 8.0; });
    missing([](auto& o){ o.fields.at("quantity").data = true; });
    missing([](auto& o){ o.fields.at("quantity").precision++; });
    for (auto bad : {"", "-1", "0", "02", "2x", "18446744073709551616"})
        missing([&](auto& o){ o.provenance.revision = bad; });
    c.expected.data = 8.0;
    missing([](auto& o){ o.fields.at("quantity").data = std::numeric_limits<double>::infinity(); });
}

void test_dependencies() {
    Claim input{"read", {"file", "read", "ledger"}, "settled", TypedValue{true}, {}};
    Claim route{"route", {"job", "compute", "trace"}, "label", TypedValue{std::string("green")}, {"read"}};
    Claim output{"output", {"report", "check", "test"}, "score", TypedValue{0.9, "ratio"}, {"route"}};
    Claim other{"other", {"other", "check", "test"}, "valid", TypedValue{true}, {}};
    const std::vector<Claim> graph{input, route, output, other};
    Heads heads;
    std::vector<Observation> obs;
    for (const auto& c : graph) {
        heads[c.key] = Head{1};
        obs.push_back(evidence(c, 1));
    }
    const auto base = verify(graph, heads, obs);
    for (const auto& c : graph) check(base.at(c.id).verdict == Verdict::verified, "graph verified");
    check(invalidated(base, verify(graph, heads, obs)).empty(), "stable replay");
    const std::set<std::string> changed{"read", "route", "output"};
    heads[input.key].revision = 2;
    auto waiting = verify(graph, heads, obs);
    check(invalidated(base, waiting) == changed, "stale transitive reads");
    check(waiting.at("output").verdict == Verdict::deferred, "transitive gate");
    obs[0] = evidence(input, 2);
    check(invalidated(base, verify(graph, heads, obs)) == changed, "new evidence, same answer");
    obs[0].fields["settled"].data = false;
    auto denied = verify(graph, heads, obs);
    check(denied.at("read").verdict == Verdict::refuted, "explicit revocation");
    check(denied.at("route").verdict == Verdict::deferred, "blocked dependent");
    obs[0] = evidence(input, 1);
    heads[input.key].revision = 1;
    obs[0].provenance.content_sha256 = std::string(64, 'f');
    check(invalidated(base, verify(graph, heads, obs)) == changed, "source change at same revision");
    obs[0] = evidence(input, 1);
    auto switched = graph;
    switched[1].requires_verified = {"other"};
    switched = {input, other, switched[1], output};
    auto updated = verify(switched, heads, obs);
    check(invalidated(base, updated) == std::set<std::string>{"route", "output"}, "updated read set");
    heads.erase(other.key);
    check(verify(switched, heads, obs).at("output").verdict == Verdict::deferred, "new read missing");
    check(verify(graph, heads, obs).at("output").verdict == Verdict::verified, "unrelated branch");
    check(invalidated(base, verify({input}, heads, obs)).size() == 3, "removed claims");
    for (auto bad : std::vector<std::vector<Claim>>{{input, input}, {route}, {route, input}, {output, route}}) {
        bool rejected = false;
        try { (void)verify(bad, heads, obs); } catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "malformed graph");
    }
    input.requires_verified = {"read"};
    bool self_rejected = false;
    try { (void)verify({input}, heads, obs); } catch (const std::invalid_argument&) { self_rejected = true; }
    check(self_rejected, "cycle");
}
}  // namespace

int main() {
    using namespace adi::ptah;
    const std::string h(64,'a'),j(64,'b');
    Coverage inventory{7,{{"alice",h},{"bob",j}}};
    Records records{{"bob",j},{"alice",h}};
    auto pass=check_coverage(inventory,7,records);
    check(pass.verdict==Verdict::verified, "exact set");
    check(check_coverage(inventory,7,{{"alice",h}}).reason=="incomplete_inventory","omission");
    check(check_coverage(inventory,7,{{"alice",h},{"alice",h}}).reason=="duplicate_record","duplicate");
    check(check_coverage(inventory,7,{{"alice",j}}).reason=="record_mismatch","mutation");
    check(check_coverage(inventory,7,{{"alice",h},{"bob",j}}).receipt==pass.receipt,"canonical");
    check(check_coverage(inventory,8,records).receipt.empty(),"stale");
    inventory.epoch=8;
    check(check_coverage(inventory,8,records).receipt!=pass.receipt,"epoch invalidation");
    test_evidence();
    test_incremental();
    InventoryPolicy policy{{"a","b"},inventory,{{"upstream",3}}};
    Records raw{{"alice","yes"},{"bob","yes"}};
    policy.anchor.members.clear();
    for(auto& item:hash_records(raw,1)) policy.anchor.members.emplace(item);
    std::vector<Inventory> views{{"a",policy.anchor,policy.dependencies},{"b",policy.anchor,policy.dependencies}};
    check(inventory_workers(raw)==1,"small automatic batch");
    check(inventory_workers(Records(16,{"x",std::string(262144,'z')}),2)<=2,"bounded automatic batch");
    int reads=0;
    auto changed=checked_evaluation(policy,raw,2,[&]{
        if(++reads==2) for(auto& view:views) ++view.dependencies["upstream"];
        return views;
    },[](const std::string& receipt){return Finding{Verdict::verified,"candidate",receipt};});
    check(changed.reason=="dependency_changed" && changed.receipt.empty(),"mid-evaluation change");
    for(auto& view:views) view.dependencies=policy.dependencies;
    auto before=assess(policy,views,hash_records(raw,1));
    auto same_parallel=assess(policy,views,hash_records(raw,2),2);
    check(before.verdict==same_parallel.verdict && before.receipt==same_parallel.receipt,
          "worker count preserves inventory receipt");
    ++policy.dependencies["upstream"];
    for(auto& view:views) view.dependencies=policy.dependencies;
    auto after=assess(policy,views,hash_records(raw,1),1);
    check(before.verdict==Verdict::verified && after.verdict==Verdict::verified &&
          before.receipt!=after.receipt,"dependency invalidates receipt");
    views[1].records.members.erase("bob");
    check(assess(policy,views,hash_records(raw,1)).verdict==Verdict::deferred,"independent omission");
    test_dependencies();
    std::cout << "PTAH-01 passed " << checks << " checks\n";
}
