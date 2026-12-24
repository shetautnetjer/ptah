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
int main() {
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
    auto old = pin(g,epoch+1);
    rejected([&]{ (void)s.refresh(old,g,reader(old)); });
    g.clear();
    check(compare(2).invalidated.size()==4 && s.receipts().empty());
}
