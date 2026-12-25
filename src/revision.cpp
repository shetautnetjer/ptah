#include "adi/revision.hpp"
#include <algorithm>
#include <bit>
#include <queue>

namespace adi::ptah {
namespace {
constexpr std::size_t limit = 100000;
void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}
bool symbol(const std::string& x) {
    return !x.empty() && x.size() <= 64 &&
        x.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
        == std::string::npos;
}
std::string context(const InventoryPolicy& policy) {
    std::string text = "ptah33 authorities\n";
    for (const auto& a : policy.authorities) {
        require(symbol(a), "authority");
        text += a + "\n";
    }
    text += "versions:\n";
    for (const auto& [name, version] : policy.dependencies) {
        require(symbol(name) && version, "version");
        text += name + " " + std::to_string(version) + "\n";
    }
    return Sha256::hash_hex(text);
}

std::set<std::string> impacted(const SourceGraph& before, const SourceGraph& after) {
    std::map<std::string, std::vector<std::string>> readers;
    std::set<std::string> dirty;
    for (auto* graph : {&before, &after}) {
        for (const auto& [id, item] : *graph) {
            const auto& other = graph == &before ? after : before;
            auto it = other.find(id);
            if (it == other.end() || it->second != item) dirty.insert(id);
            for (const auto& dep : item.reads) readers[dep].push_back(id);
        }
    }
    std::vector<std::string> todo(dirty.begin(), dirty.end());
    while (!todo.empty()) {
        auto id = todo.back();
        todo.pop_back();
        for (const auto& reader : readers[id])
            if (dirty.insert(reader).second) todo.push_back(reader);
    }
    return dirty;
}

// Group roots in blocks of 64. Condense cycles before propagating root masks,
// keeping the original per-claim digest over the sorted, flat reachable leaves.
// Every graph visit, edge traversal and emitted leaf-hash update is charged.
void spend(std::size_t& budget, std::size_t amount=1) {
    require(amount <= budget, "reachability budget");
    budget -= amount;
}

void derive_many(const SourceGraph& graph, const Report& direct,
                 const std::set<std::string>& evaluated, ReceiptTable& table,
                 std::size_t& budget) {
    if (evaluated.empty()) return;
    const auto n=graph.size();
    std::map<std::string,std::size_t> index;
    std::vector<const std::string*> labels, leaves;
    std::vector<bool> bad(n);
    std::vector<std::vector<std::size_t>> deps(n), readers(n);
    labels.reserve(n); leaves.reserve(n);
    for (const auto& [id, item] : graph) {
        (void)item;
        spend(budget);
        const auto k=labels.size();
        index.emplace(id,k); labels.push_back(&id);
        const auto it=direct.find(id);
        bad[k]=it==direct.end() || it->second.verdict!=Verdict::verified;
        leaves.push_back(bad[k] ? nullptr : &it->second.receipt);
    }
    std::vector<std::size_t> invalid;
    for (const auto& [id, item] : graph) {
        const auto k=index.at(id);
        spend(budget);
        for (const auto& dep : item.reads) {
            spend(budget);
            auto it=index.find(dep);
            if (it==index.end()) { bad[k]=true; continue; }
            deps[k].push_back(it->second);
            readers[it->second].push_back(k);
        }
        if (bad[k]) invalid.push_back(k);
    }
    // Every root reaching a missing or unverified leaf must defer.
    for (std::size_t i=0;i<invalid.size();++i) {
        spend(budget);
        for (const auto r : readers[invalid[i]]) {
            spend(budget);
            if (!bad[r]) { bad[r]=true; invalid.push_back(r); }
        }
    }

    // Iterative Kosaraju: component IDs follow reader->dependency order.
    std::vector<bool> seen(n);
    std::vector<std::size_t> finish;
    finish.reserve(n);
    for (std::size_t k=0;k<n;++k) {
        if (bad[k] || seen[k]) continue;
        seen[k]=true;
        spend(budget);
        std::vector<std::pair<std::size_t,std::size_t>> stack{{k,0}};
        while (!stack.empty()) {
            auto& [u,pos]=stack.back();
            if (pos==deps[u].size()) {
                finish.push_back(u); stack.pop_back(); continue;
            }
            const auto v=deps[u][pos++];
            spend(budget);
            if (!seen[v]) {
                seen[v]=true;
                spend(budget);
                stack.emplace_back(v,0);
            }
        }
    }
    std::vector<std::size_t> component(n,n);
    std::vector<std::vector<std::size_t>> members;
    for (auto it=finish.rbegin();it!=finish.rend();++it) {
        const auto k=*it;
        if (component[k]!=n) continue;
        const auto c=members.size();
        members.emplace_back();
        std::vector<std::size_t> todo{k};
        component[k]=c;
        while (!todo.empty()) {
            const auto u=todo.back(); todo.pop_back();
            spend(budget);
            members[c].push_back(u);
            for (const auto v : readers[u]) {
                spend(budget);
                if (!bad[v] && component[v]==n) {
                    component[v]=c;
                    todo.push_back(v);
                }
            }
        }
    }
    std::vector<std::vector<std::size_t>> dag(members.size());
    for (std::size_t u=0;u<n;++u) {
        if (bad[u]) continue;
        spend(budget);
        for (const auto v : deps[u]) {
            spend(budget);
            const auto a=component[u], b=component[v];
            if (a!=b) {
                require(a<b, "component order");
                dag[a].push_back(b);
            }
        }
    }
    std::vector<std::size_t> roots;
    for (const auto& id : evaluated) {
        spend(budget);
        const auto u=index.at(id);
        if (!bad[u]) roots.push_back(u);
    }
    std::vector<std::uint64_t> masks(members.size());
    for (std::size_t offset=0;offset<roots.size();offset+=64) {
        const auto count=std::min<std::size_t>(64,roots.size()-offset);
        std::array<Sha256,64> hashes;
        std::priority_queue<std::size_t,std::vector<std::size_t>,std::greater<>> pending;
        std::vector<std::size_t> used, reached;
        for (std::size_t bit=0;bit<count;++bit) {
            auto u=roots[offset+bit];
            hashes[bit].update("ptah33 claim "+*labels[u]+"\n");
            auto c=component[u];
            if (!masks[c]) pending.push(c);
            masks[c] |= std::uint64_t{1}<<bit;
        }
        while (!pending.empty()) {
            auto c=pending.top();pending.pop();
            spend(budget);
            used.push_back(c);
            spend(budget,members[c].size());
            reached.insert(reached.end(),members[c].begin(),members[c].end());
            for (auto d : dag[c]) {
                spend(budget);
                if (!masks[d]) pending.push(d);
                masks[d] |= masks[c];
            }
        }
        // Component traversal order is not lexical. Retain exact existing wire
        // hash order by sorting the original map indices of reached leaves.
        std::sort(reached.begin(),reached.end(),[&](auto a, auto b) { spend(budget); return a<b; });
        for (const auto u : reached) {
            auto bits=masks[component[u]];
            const auto line=*labels[u]+" "+*leaves[u]+"\n";
            while (bits) {
                spend(budget);
                const auto k=std::countr_zero(bits);
                hashes[k].update(line);
                bits &= bits-1;
            }
        }
        for (std::size_t bit=0;bit<count;++bit)
            table.emplace(*labels[roots[offset+bit]],hashes[bit].hex_digest());
        for (auto c : used) masks[c]=0;
    }
}

void frame(RevisionUpdate& out, const ReceiptTable& before, const ReceiptTable& after,
           const std::string& scope, std::uint64_t epoch, const std::string& previous) {
    auto prefix = "ptah33 " + scope + " " + std::to_string(epoch);
    Sha256 h;
    h.update(prefix + "\n");
    std::map<std::string, std::string> changes;
    for (const auto& [id, receipt] : after) {
        h.update(id + " " + receipt + "\n");
        if (!before.contains(id) || before.at(id) != receipt)
            changes[id] = "put " + id + " " + receipt + "\n";
    }
    for (const auto& [id, receipt] : before) {
        if (!after.contains(id)) changes[id] = "drop " + id + "\n";
        if (changes.contains(id)) out.invalidated.insert(id);
    }
    require(changes.size() <= limit, "delta too large");
    out.root = h.hex_digest();
    out.delta = prefix + " " + previous + " " + out.root + " " +
                std::to_string(changes.size()) + "\n";
    for (const auto& item : changes) out.delta += item.second;
    out.delta += "end\n";
}
} // namespace

Records revision_records(const std::string& scope, const SourceGraph& graph) {
    require(symbol(scope) && graph.size() <= limit, "scope or graph size");
    Records records{{"@scope", "ptah33 " + scope}};
    for (const auto& [id, fact] : graph) {
        require(symbol(id) && fact.digest.size() == 64 &&
                fact.digest.find_first_not_of("0123456789abcdef") == std::string::npos,
                "invalid source fact");
        std::string data = scope + " " + id + " " + fact.digest + " " +
                           std::to_string(fact.head) + " " + std::to_string(fact.observed);
        for (const auto& read : fact.reads) {
            require(symbol(read), "dependency");
            data += " " + read;
        }
        records.emplace_back(id, std::move(data));
    }
    return records;
}

RevisionSession::RevisionSession(std::string scope) : scope_(std::move(scope)) {
    require(symbol(scope_), "invalid scope");
}

RevisionUpdate RevisionSession::refresh(const InventoryPolicy& supplied, const SourceGraph& graph,
                                         const InventoryReader& read, bool full) {
    require(!busy_, "reentrant refresh");
    busy_ = true;
    struct Reset { bool& busy; ~Reset() { busy = false; } } reset{busy_};
    const auto policy = supplied;
    require(graph.size() <= limit, "graph size");
    std::size_t edges = 1000000;
    for (const auto& row : graph) {
        require(row.second.reads.size() <= edges, "edge budget");
        edges -= row.second.reads.size();
    }
    auto epoch = policy.anchor.epoch;
    require(epoch > epoch_, "stale epoch");
    require(!epoch_ || policy.authorities == authorities_, "authority change");
    for (const auto& [name, old] : versions_)
        require(policy.dependencies.contains(name) && policy.dependencies.at(name) >= old,
                "dependency rollback");
    auto next = graph;
    auto versions = policy.dependencies;
    auto authorities = policy.authorities;
    auto binding = context(policy);
    auto digests = hash_records(revision_records(scope_, next), 1);
    auto coverage = assess(policy, read(), digests);
    require(coverage.verdict == Verdict::verified, "inventory refused");
    bool cold = full || !plan_ || versions != versions_;
    std::set<std::string> dirty;
    if (!cold) dirty = impacted(graph_, next);
    bool rebuild = cold || graph_.size() != next.size();
    Heads heads;
    std::vector<Observation> observations;
    std::vector<Claim> claims;
    for (const auto& [id, digest] : digests) {
        if (id == "@scope") continue;
        auto& f = next.at(id);
        if (!graph_.contains(id)) rebuild = true;
        Key key{id,scope_,binding};
        heads.emplace(key, Head{f.head});
        claims.push_back({id,key,"current",TypedValue{true},{}});
        if (!f.observed) continue;
        Observation o;
        o.subject_id = id;
        o.permission_scope = scope_;
        o.provenance.source = binding;
        o.provenance.content_sha256 = digest;
        o.provenance.revision = std::to_string(f.observed);
        o.uncertainty.abstained = false;
        o.fields["current"] = TypedValue{true};
        observations.push_back(std::move(o));
    }
    // Discard speculative direct caches on failure; committed graph and receipts
    // never change before both inventory reads agree. No cross-session cache.
    auto candidate = rebuild ? std::make_unique<VerificationPlan>(std::move(claims))
                             : std::move(plan_);
    auto direct = candidate->refresh(heads, observations);
    RevisionUpdate out;
    out.direct_checks = direct.evaluated.size();
    out.coverage = coverage.receipt;
    ReceiptTable table;
    std::size_t budget = 16000000;
    for (const auto& item : next) {
        const auto& id = item.first;
        if (cold || dirty.contains(id)) out.evaluated.insert(id);
        else if (receipts_.contains(id)) table.emplace(id, receipts_.at(id));
    }
    derive_many(next,direct.report,out.evaluated,table,budget);
    for (const auto& [id, item] : next) {
        (void)item;
        if (!table.contains(id)) out.deferred.insert(id);
    }
    frame(out, receipts_, table, scope_, epoch, root_);
    auto root = out.root;
    auto after = assess(policy, read(), digests);
    require(after.verdict == Verdict::verified && after.receipt == coverage.receipt,
            "changed inventory");
    plan_.swap(candidate);
    graph_.swap(next);
    versions_.swap(versions);
    authorities_.swap(authorities);
    receipts_.swap(table);
    root_.swap(root);
    epoch_ = epoch;
    return out;
}
} // namespace adi::ptah
