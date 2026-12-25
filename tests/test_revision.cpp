#include "adi/goal.hpp"
#include <string_view>
#include "adi/revision.hpp"
using namespace adi::ptah;

static void check(bool ok) {
    if (!ok) throw std::runtime_error("revision mismatch");
}
template<class F> void rejected(F f) {
    try { f(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("expected rejection");
}
static InventoryPolicy pin(const SourceGraph& g, unsigned epoch, unsigned version=1) {
    InventoryPolicy p{{"host","review"},{epoch,{}},{{"schema",version}}};
    for (const auto& [id,h] : hash_records(revision_records("scope", g),1))
        p.anchor.members.emplace(id,h);
    return p;
}
static auto reader(const InventoryPolicy& p) {
    return [p]() {
        return std::vector<Inventory>{{"host",p.anchor,p.dependencies},
                                      {"review",p.anchor,p.dependencies}};
    };
}
static SourceGraph chain(unsigned count, bool independent=false) {
    SourceGraph g;
    std::string prior;
    for (unsigned i=0;i<count;++i) {
        auto id="n"+std::to_string(100000+i);
        SourceFact fact{std::string(64,'a'),1,1,{}};
        if (i && !independent) fact.reads.insert(prior);
        g.emplace(id,std::move(fact));
        prior=id;
    }
    return g;
}
static void budget_regression() {
    auto large=chain(5000);
    RevisionSession accepted("scope");
    auto p=pin(large,1);
    auto result=accepted.refresh(p,large,reader(p));
    check(result.deferred.empty() && accepted.receipts().size()==5000);

    auto small=chain(2);
    RevisionSession bounded("scope");
    auto first=pin(small,1);
    (void)bounded.refresh(first,small,reader(first));
    const auto saved=bounded.receipts();
    const auto snapshot=bounded.checkpoint();
    auto over=chain(6000);
    auto limit=pin(over,2);
    bool exhausted=false;
    try { (void)bounded.refresh(limit,over,reader(limit)); }
    catch (const std::invalid_argument& error) { exhausted=std::string(error.what())=="reachability budget"; }
    check(exhausted && bounded.receipts()==saved && bounded.checkpoint()==snapshot);
    auto recovery=pin(small,2);
    check(bounded.refresh(recovery,small,reader(recovery)).deferred.empty());
    check(bounded.receipts()==saved);

    // Same reachability, different internal edges must still invalidate.
    SourceGraph cycle{{"a",{std::string(64,'a'),1,1,{"b"}}},
                      {"b",{std::string(64,'b'),1,1,{"c"}}},
                      {"c",{std::string(64,'c'),1,1,{"a"}}}};
    RevisionSession rewired("scope");
    auto c1=pin(cycle,1);
    check(rewired.refresh(c1,cycle,reader(c1)).deferred.empty());
    cycle.at("a").reads={"c"};cycle.at("c").reads={"b"};cycle.at("b").reads={"a"};
    auto c2=pin(cycle,2);
    check(rewired.refresh(c2,cycle,reader(c2)).invalidated.size()==3);
    auto sparse=chain(10000,true);
    auto sparse_pin=pin(sparse,1);
    RevisionSession isolated("scope");
    check(isolated.refresh(sparse_pin,sparse,reader(sparse_pin)).deferred.empty());
    check(isolated.receipts().size()==10000);
}

static void test_restart() {
    SourceGraph g{{"a",{std::string(64,'a'),1,1,{}}},
                  {"b",{std::string(64,'b'),1,1,{"a"}}},
                  {"c",{std::string(64,'c'),1,1,{"b"}}},
                  {"d",{std::string(64,'d'),1,1,{}}},
                  {"e",{std::string(64,'e'),1,0,{"absent"}}}};
    RevisionSession live("scope"), resumed("scope");
    rejected([&]{ (void)live.checkpoint(); });
    const auto p = pin(g, 10, 2);
    const auto first = live.refresh(p, g, reader(p));
    const auto data = live.checkpoint();
    const auto seal = adi::Sha256::hash_hex(data);
    rejected([&]{ resumed.restore(data, ""); });
    rejected([&]{ resumed.restore(data + "x", seal); });
    rejected([&]{ RevisionSession("other").restore(data, seal); });
    // Exercise the decoder independently of the pin check.
    auto malformed = [&](const std::string& bad) {
        rejected([&]{ resumed.restore(bad, adi::Sha256::hash_hex(bad)); });
        check(resumed.receipts().empty());
    };
    for (std::size_t n = 0; n < data.size(); ++n) malformed(data.substr(0,n));
    malformed(data + "\n");
    auto replace = [&](const std::string& old, const std::string& value) {
        auto bad = data;
        bad.replace(bad.find(old), old.size(), value);
        malformed(bad);
    };
    replace("ptah34-v1", "ptah34-v2");
    replace("\n10\n", "\n010\n");
    replace("\n10\n", "\n18446744073709551616\n");
    replace("\n10\n", "\n0\n");
    replace(first.root, std::string(64,'0'));
    replace(live.receipts().at("c"), std::string(64,'f'));
    replace("host\nreview", "host\nhost");
    replace("host\nreview", "review\nhost");
    replace("host\nreview", "host\n" + std::string(65,'z'));
    replace("schema\n2\n5\n", "schema\n0\n5\n");
    replace("schema\n2\n5\n", "schema\n2\n100001\n");
    replace("\n1\nabsent\n", "\n1000001\nabsent\n");
    replace("\n1\nabsent\n", "\n2\nabsent\nabsent\n");
    replace(std::string(64,'a'), std::string(64,'A'));
    replace("\n1\n1\n", "\n1\n0\n");
    resumed.restore(data, seal);
    check(resumed.checkpoint() == data && resumed.receipts() == live.receipts());
    rejected([&]{ resumed.restore(data, seal); });
    rejected([&]{ (void)resumed.refresh(p,g,reader(p)); });
    auto rollback = pin(g,11,1);
    rejected([&]{ (void)resumed.refresh(rollback,g,reader(rollback)); });
    auto changed = pin(g,11,2);
    changed.authorities.insert("another");
    rejected([&]{ (void)resumed.refresh(changed,g,[&]{
        auto views=reader(changed)();
        views.push_back({"another",changed.anchor,changed.dependencies});
        return views;
    }); });
    g.at("a").digest = std::string(64,'9');
    auto q = pin(g,11,2);
    int calls = 0;
    rejected([&]{ (void)resumed.refresh(q,g,[&]{
        auto views = reader(q)();
        if (++calls == 2) views[0].records.epoch--;
        return views;
    }); });
    check(calls == 2 && resumed.checkpoint() == data);
    auto result = resumed.refresh(q,g,[&]{
        rejected([&]{ (void)resumed.checkpoint(); });
        return reader(q)();
    });
    auto baseline = live.refresh(q,g,reader(q),true);
    check(result.root == baseline.root && result.delta == baseline.delta &&
          result.coverage == baseline.coverage && result.deferred == baseline.deferred &&
          result.invalidated == baseline.invalidated && resumed.checkpoint() == live.checkpoint());
    check(result.evaluated == std::set<std::string>{"a","b","c"} &&
          result.direct_checks == g.size() && result.deferred.contains("e"));
    RevisionSession again("scope");
    auto second = resumed.checkpoint();
    rejected([&]{ again.restore(data,adi::Sha256::hash_hex(second)); });
    again.restore(second,adi::Sha256::hash_hex(second));
    q = pin(g,12,2);
    check(again.refresh(q,g,reader(q)).evaluated.empty());
    q = pin(g,13,3);
    check(again.refresh(q,g,reader(q)).evaluated.size() == g.size());
    g.clear();
    q = pin(g,14,3);
    check(again.refresh(q,g,reader(q)).invalidated.size() == 4);
    auto empty = again.checkpoint();
    RevisionSession fresh("scope");
    fresh.restore(empty,adi::Sha256::hash_hex(empty));
    check(fresh.checkpoint() == empty);
}

static void test_goal() {
    using adi::Sha256;
    const std::string elf("x\0y", 3);
    GoalPins pins{Sha256::hash_hex("original"), Sha256::hash_hex("contract"),
                  Sha256::hash_hex(elf)};
    CheckedBuild b{"original","contract",elf,elf,true,true};
    constexpr GoalCheck blank;
    static_assert(blank.flags == std::array<unsigned char,4>{0,0,0,0});
    GoalCheck unissued;
    check(!unissued.matched());
    check(compare_build(pins,b).matched());
    auto edit = b;
    edit.goal = "replacement";
    check(!compare_build(pins,edit).matched());
    edit = b;
    edit.source = "alternate";
    check(!compare_build(pins,edit).matched());
    edit.executable = edit.verdict = "replacement";
    check(!compare_build(pins,edit).matched());
    edit = b;
    edit.executable = edit.verdict = "x";
    check(!compare_build(pins,edit).matched());
    edit = b;
    edit.verdict = "other";
    check(!compare_build(pins,edit).matched());
    edit = b;
    edit.checker_succeeded = false;
    check(!compare_build(pins,edit).matched());
    edit = b;
    edit.behavior_matched = false;
    check(!compare_build(pins,edit).matched());
    check(!compare_build({},b).matched());
}

static InventoryPolicy component_pin(const Records& records, unsigned epoch, unsigned version=1) {
    InventoryPolicy p{{"host","review"},{epoch,{}},{{"schema",version}}};
    for (const auto& item : hash_records(records, 1)) p.anchor.members.insert(item);
    return p;
}

static void component_regression() {
    {
        auto digits = chain(1);
        digits.emplace("0", digits.begin()->second);
        ComponentSession mixed("scope");
        auto init = component_pin(component_records("scope", digits), 1);
        auto parent = mixed.refresh(init, digits, reader(init)).coverage;
        for (unsigned epoch = 2; epoch <= 3; ++epoch) {
            auto same = component_pin(component_changes("scope", digits, digits, parent), epoch);
            auto result = mixed.refresh_delta(same, digits, reader(same));
            check(result.invalidated.empty() && mixed.receipts().size() == 2);
            parent = result.coverage;
        }
    }
    auto g = chain(6000);
    auto p = component_pin(component_records("scope",g),1);
    ComponentSession s("scope"), reference("scope");
    rejected([&]{ (void)s.refresh_delta(p,g,reader(p)); });
    auto baseline = s.refresh(p,g,reader(p));
    check(baseline.deferred.empty() && s.receipts().size()==6000);
    check(baseline.delta.starts_with("ptah36 scope 1 "));
    check(reference.refresh(p,g,reader(p),true).delta==baseline.delta);
    auto saved = s.checkpoint();
    const auto seal = adi::Sha256::hash_hex(saved);
    RevisionSession legacy("scope");
    rejected([&]{ legacy.restore(saved,seal); });
    auto one = chain(1);
    auto old = pin(one,1);
    (void)legacy.refresh(old,one,reader(old));
    ComponentSession restarted("scope");
    const auto legacy_bytes = legacy.checkpoint();
    rejected([&]{ restarted.restore(legacy_bytes,adi::Sha256::hash_hex(legacy_bytes)); });
    restarted.restore(saved,seal);

    auto b = g;
    b.begin()->second.digest=std::string(64,'b');
    auto q = component_pin(component_changes("scope",g,b,baseline.coverage),2);
    check(q.anchor.members.size()==3);
    rejected([&]{ (void)restarted.refresh_delta(q,b,reader(q)); });
    auto wrong = component_pin(component_changes("scope",g,b,std::string(64,'0')),2);
    rejected([&]{ (void)s.refresh_delta(wrong,b,reader(wrong)); });
    auto omitted = q;
    omitted.anchor.members.erase(b.begin()->first);
    rejected([&]{ (void)s.refresh_delta(omitted,b,reader(omitted)); });
    auto missing = b;
    missing.rbegin()->second.observed=0;
    rejected([&]{ (void)s.refresh_delta(q,missing,reader(q)); });
    int calls=0;
    rejected([&]{ (void)s.refresh_delta(q,b,[&]{
        auto views=reader(q)();
        if (++calls==2) views.back().records.members.erase("@parent");
        return views;
    }); });
    check(calls==2 && s.checkpoint()==saved);
    auto next = s.refresh_delta(q,b,reader(q));
    auto full = component_pin(component_records("scope",b),2);
    check(next.invalidated.size()==6000 && next.delta==reference.refresh(full,b,reader(full),true).delta);
    check(restarted.refresh(full,b,reader(full)).delta==next.delta);
    check(s.checkpoint()==reference.checkpoint() && restarted.checkpoint()==s.checkpoint());
    rejected([&]{ (void)s.refresh_delta(q,b,reader(q)); });

    // Cycle formation, an internal edit, lost evidence, removal and recovery.
    auto parent=next.coverage;
    for (unsigned epoch=3; epoch<=10; ++epoch) {
        auto before=b;
        if (epoch==3) b.begin()->second.reads.insert(b.rbegin()->first);
        if (epoch==4) b.begin()->second.reads.insert("n100001");
        if (epoch==5) b.begin()->second.observed=0;
        if (epoch==6) b.erase(b.begin());
        if (epoch==7) b.insert(*g.begin());
        if (epoch==9) b.clear();
        auto version=epoch>=8 ? 2u : 1u;
        auto delta=component_pin(component_changes("scope",before,b,parent),epoch,version);
        if (epoch==6) {
            auto lost=delta;
            lost.anchor.members.erase("n100000");
            rejected([&]{ (void)s.refresh_delta(lost,b,reader(lost)); });
        }
        auto expected=component_pin(component_records("scope",b),epoch,version);
        auto x=s.refresh_delta(delta,b,reader(delta));
        auto y=reference.refresh(expected,b,reader(expected),true);
        check(x.root==y.root && x.delta==y.delta && x.deferred==y.deferred &&
              x.invalidated==y.invalidated && s.checkpoint()==reference.checkpoint());
        if (epoch==4 || epoch==8) check(x.invalidated.size()==6000);
        if (epoch==5 || epoch==6) check(x.deferred.size()==b.size());
        parent=x.coverage;
    }
}


int main() {
    component_regression();
    test_goal();
    test_restart();
    SourceGraph g{{"a",{std::string(64,'a'),1,1,{}}},
                  {"b",{std::string(64,'b'),1,1,{"a"}}},
                  {"c",{std::string(64,'c'),1,1,{"b"}}},
                  {"d",{std::string(64,'d'),1,1,{}}}};
    RevisionSession s("scope"), reference("scope");
    unsigned epoch=0;
    auto compare = [&](unsigned version=1){
        auto p = pin(g,++epoch,version);
        auto r = s.refresh(p,g,reader(p));
        auto full = reference.refresh(p,g,reader(p),true);
        check(r.root==full.root && r.delta==full.delta && r.invalidated==full.invalidated &&
              r.deferred==full.deferred && s.receipts()==reference.receipts());
        return r;
    };
    auto first = compare();
    check(first.direct_checks==4 && s.receipts().size()==4 && !first.coverage.empty());
    auto same = compare();
    check(same.direct_checks==0 && same.evaluated.empty() && same.root!=first.root);
    g.at("a").digest = std::string(64,'1');
    auto changed = compare();
    check(changed.direct_checks==1 && changed.invalidated==std::set<std::string>{"a","b","c"});
    g.at("b").reads = {"d"};
    check(compare().invalidated==std::set<std::string>{"b","c"});
    g.at("d").reads.insert("c");
    check(compare().evaluated.size()==3);
    g.at("d").head=2;
    check(compare().deferred.size()==3);
    g.at("d").observed=2;
    check(compare().deferred.empty());
    auto d = g.extract("d");
    check(compare().deferred.size()==2);
    g.insert(std::move(d));
    check(compare().deferred.empty());
    auto saved = s.receipts();
    auto policy = pin(g,epoch+1);
    auto bad = policy;
    bad.anchor.epoch--;
    rejected([&]{ (void)s.refresh(bad,g,reader(bad)); });
    auto swapped = policy;
    rejected([&]{ (void)s.refresh(swapped,g,[&]{
        swapped.anchor.epoch = epoch+5;
        return reader(swapped)();
    }); });
    int calls=0;
    rejected([&]{ (void)s.refresh(policy,g,[&]{
        auto views=reader(policy)();
        if (++calls==2) views[1].dependencies["schema"]++;
        return views;
    }); });
    check(calls==2 && s.receipts()==saved);
    rejected([&]{ (void)s.refresh(policy,g,[&]{
        (void)s.refresh(policy,g,reader(policy)); return reader(policy)();
    }); });
    auto altered=g;
    altered.at("a").reads.insert("b");
    rejected([&]{ (void)s.refresh(policy,altered,reader(policy)); });
    rejected([&]{ (void)s.refresh(policy,g,reader(bad)); });
    check(s.receipts()==saved && compare().invalidated.empty());
    check(compare(2).invalidated.size()==4);
    const auto committed = s.checkpoint();
    auto refuse = [&](const InventoryPolicy& proposal, std::string_view reason) {
        int reads = 0;
        try {
            (void)s.refresh(proposal, g, [&] {
                ++reads;
                return reader(proposal)();
            });
        } catch (const std::invalid_argument& ex) {
            check(reason == ex.what() && reads == 0 && s.checkpoint() == committed);
            return;
        }
        throw std::runtime_error("accepted rollback");
    };
    refuse(pin(g, epoch-1, 2), "stale epoch");
    refuse(pin(g, epoch, 2), "stale epoch");
    refuse(pin(g, epoch+1, 1), "dependency rollback");
    // A refusal must not consume the next epoch or poison the warm cache.
    check(compare(2).invalidated.empty() && s.checkpoint() == reference.checkpoint());
    g.clear();
    check(compare(2).invalidated.size()==4 && s.receipts().empty());
    budget_regression();
}
