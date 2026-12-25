#include "adi/revision.hpp"
#include <algorithm>
#include <bit>
#include <queue>

#include <charconv>
#include <string_view>

namespace adi::ptah {
namespace {
constexpr std::size_t limit = 100000;
constexpr std::size_t edge_limit = 1000000;
bool digest_hex(const std::string& value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
}
void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}
bool symbol(const std::string& x) {
    return !x.empty() && x.size() <= 64 &&
        x.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
        == std::string::npos;
}
std::string context(const InventoryPolicy& policy, bool components) {
    std::string text = components ? "ptah36 authorities\n" : "ptah33 authorities\n";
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
                 std::size_t& budget, bool components) {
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
    if (components) {
        // Rebuild canonical member order in one pass over the source map indices.
        // Do not serialize transient component numbers or traversal order.
        for (auto& group : members) {
            spend(budget);
            group.clear();
        }
        std::vector<bool> dirty(members.size());
        for (std::size_t u=0; u<n; ++u) {
            spend(budget);
            if (bad[u]) continue;
            const auto c=component[u];
            members[c].push_back(u);
            if (evaluated.contains(*labels[u])) dirty[c]=true;
        }
        // Kosaraju numbered dependencies last. Commit them first, then reuse
        // the target's claim at every incoming edge. Direct witnesses already
        // bind full read sets, including edges within a cycle.
        for (std::size_t end=members.size(); end>0; --end) {
            spend(budget);
            const auto c=end-1;
            if (!dirty[c]) continue;
            Sha256 group;
            group.update("ptah36 component v1\n");
            for (const auto u:members[c]) {
                spend(budget);
                require(evaluated.contains(*labels[u]),"partial component");
                group.update("member "+*labels[u]+" "+*leaves[u]+"\n");
                for (const auto v:deps[u]) {
                    spend(budget);
                    if (component[v]==c) continue;
                    require(!bad[v] && component[v]>c,"component order");
                    auto target=table.find(*labels[v]);
                    require(target!=table.end(),"uncommitted child");
                    spend(budget);
                    group.update("read "+*labels[v]+" "+target->second+"\n");
                }
            }
            spend(budget);
            const auto digest=group.hex_digest();
            for (const auto u:members[c]) {
                spend(budget);
                const auto& id=*labels[u];
                require(table.emplace(id,Sha256::hash_hex("ptah36 claim v1 "+id+" "+digest+"\n")).second,
                        "duplicate claim");
            }
        }
        return;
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

std::string prefix_for(const std::string& scope, std::uint64_t epoch, bool components) {
    return (components ? "ptah36 " : "ptah33 ") + scope + " " + std::to_string(epoch);
}
std::string table_root(const std::string& prefix, const ReceiptTable& table) {
    Sha256 h;
    h.update(prefix + "\n");
    for (const auto& [id, receipt] : table) h.update(id + " " + receipt + "\n");
    return h.hex_digest();
}

void frame(RevisionUpdate& out, const ReceiptTable& before, const ReceiptTable& after,
           const std::string& scope, std::uint64_t epoch, const std::string& previous,
           bool components) {
    auto prefix = prefix_for(scope, epoch, components);
    std::map<std::string, std::string> changes;
    for (const auto& [id, receipt] : after) {
        if (!before.contains(id) || before.at(id) != receipt)
            changes[id] = "put " + id + " " + receipt + "\n";
    }
    for (const auto& [id, receipt] : before) {
        if (!after.contains(id)) changes[id] = "drop " + id + "\n";
        if (changes.contains(id)) out.invalidated.insert(id);
    }
    require(changes.size() <= limit, "delta too large");
    out.root = table_root(prefix, after);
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
        require(symbol(id) && digest_hex(fact.digest),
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

Records component_records(const std::string& scope, const SourceGraph& graph) {
    auto records = revision_records(scope, graph);
    records.front().second = "ptah36 " + scope;
    return records;
}

Records component_changes(const std::string& scope, const SourceGraph& before,
                          const SourceGraph& after, const std::string& parent) {
    require(digest_hex(parent) && before.size() <= limit && after.size() <= limit,
            "invalid inventory parent or size");
    SourceGraph changed;
    for (const auto& [id, fact] : after) {
        auto old = before.find(id);
        if (old == before.end() || old->second != fact) changed.emplace(id, fact);
    }
    // A put has the identical direct observation digest as full replay.
    // A removal cannot be confused with a valid scope-prefixed source record.
    auto records = component_records(scope, changed);
    records.emplace_back("@parent", "ptah37 " + scope + " " + parent + " " +
                         std::to_string(after.size()));
    for (const auto& [id, fact] : before) {
        (void)fact;
        if (!after.contains(id)) {
            require(symbol(id), "removed source");
            records.emplace_back(id, "-");
        }
    }
    require(records.size() <= limit + 2, "inventory delta too large");
    return records;
}

RevisionSession::RevisionSession(std::string scope) : scope_(std::move(scope)) {
    require(symbol(scope_), "invalid scope");
}

RevisionUpdate RevisionSession::refresh(const InventoryPolicy& supplied, const SourceGraph& graph,
                                         const InventoryReader& read, bool full) {
    return refresh_impl(supplied, graph, read, full, nullptr, false);
}

RevisionUpdate RevisionSession::refresh_impl(const InventoryPolicy& supplied, const SourceGraph& graph,
                                              const InventoryReader& read, bool full,
                                              ComponentSession* stream, bool delta) {
    require(!busy_, "reentrant refresh");
    require(!delta || (stream && !stream->coverage_.empty()), "full inventory required");
    busy_ = true;
    struct Reset { bool& busy; ~Reset() { busy = false; } } reset{busy_};
    const auto policy = supplied;
    require(graph.size() <= limit, "graph size");
    std::size_t edges = edge_limit;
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
    auto binding = context(policy, stream != nullptr);
    auto inventory = hash_records(delta ? component_changes(scope_, graph_, next, stream->coverage_)
                                       : stream ? component_records(scope_, next)
                                                : revision_records(scope_, next), 1);
    auto coverage = assess(policy, read(), inventory);
    require(coverage.verdict == Verdict::verified, "inventory refused");
    // Only reuse byte-identical source facts from the last committed inventory.
    // The anchor and both reads must match the complete locally derived change set.
    Records expanded;
    if (delta) {
        expanded.reserve(next.size());
        auto prior = stream->cache_.begin();
        // Full inventories start with metadata, even before digit-prefixed IDs.
        // Expanded delta caches already contain only graph members.
        if (prior != stream->cache_.end() && prior->first == "@scope") ++prior;
        for (const auto& [id, fact] : next) {
            auto old = graph_.find(id);
            if (old != graph_.end() && old->second == fact) {
                while (prior != stream->cache_.end() && prior->first < id) ++prior;
                require(prior != stream->cache_.end() && prior->first == id, "inventory cache");
                expanded.push_back(*prior);
            } else {
                expanded.emplace_back(id, policy.anchor.members.at(id));
            }
        }
    }
    auto& digests = delta ? expanded : inventory;
    // Restored or failed direct plans are rebuilt from current facts.
    // Only a committed historical snapshot can seed closure reuse.
    bool cold = full || !epoch_ || versions != versions_;
    std::set<std::string> dirty;
    if (!cold) dirty = impacted(graph_, next);
    bool rebuild = cold || !plan_ || graph_.size() != next.size();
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
    // never change before both inventory reads agree. Direct plans stay process-local.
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
    derive_many(next,direct.report,out.evaluated,table,budget,stream != nullptr);
    for (const auto& [id, item] : next) {
        (void)item;
        if (!table.contains(id)) out.deferred.insert(id);
    }
    frame(out, receipts_, table, scope_, epoch, root_, stream != nullptr);
    auto root = out.root;
    auto after = assess(policy, read(), inventory);
    require(after.verdict == Verdict::verified && after.receipt == coverage.receipt,
            "changed inventory");
    if (stream) {
        stream->coverage_.swap(coverage.receipt);
        stream->cache_.swap(digests);
    }
    plan_.swap(candidate);
    graph_.swap(next);
    versions_.swap(versions);
    authorities_.swap(authorities);
    receipts_.swap(table);
    root_.swap(root);
    epoch_ = epoch;
    return out;
}
namespace {
constexpr std::size_t checkpoint_limit = 128 * 1024 * 1024;
constexpr std::string_view checkpoint_tag = "ptah34-v1";

// One bounded ASCII field per line. Reject noncanonical forms rather than
// normalizing duplicate keys, alternate numbers or trailing data.
struct Fields {
    std::string_view rest;
    std::string take() {
        auto n = rest.substr(0, 65).find('\n');
        require(n != std::string_view::npos && n != 0, "checkpoint field");
        std::string s(rest.substr(0, n));
        rest.remove_prefix(n + 1);
        return s;
    }
    std::uint64_t number() {
        auto s = take();
        std::uint64_t n{};
        auto end = s.data() + s.size();
        auto result = std::from_chars(s.data(), end, n);
        require(result.ec == std::errc{} && result.ptr == end &&
                (s.size() == 1 || s.front() != '0'), "checkpoint number");
        return n;
    }
    std::size_t count(std::size_t max) {
        auto n = number();
        require(n <= max, "checkpoint count");
        return static_cast<std::size_t>(n);
    }
    std::string key(const std::string& prior) {
        auto id = take();
        require(symbol(id) && id > prior, "checkpoint order");
        return id;
    }
};
} // namespace

std::string RevisionSession::checkpoint() const {
    return checkpoint_impl(false);
}

std::string RevisionSession::checkpoint_impl(bool components) const {
    require(!busy_ && epoch_, "no committed snapshot or busy");
    require(versions_.size() <= limit, "checkpoint version count");
    std::string out;
    auto field = [&](std::string_view s) { out.append(s); out.push_back('\n'); };
    auto number = [&](std::uint64_t n) { field(std::to_string(n)); };
    field(components ? "ptah36-v1" : checkpoint_tag);
    field(scope_);
    number(epoch_);
    field(root_);
    number(authorities_.size());
    for (const auto& id : authorities_) field(id);
    number(versions_.size());
    for (const auto& [name, value] : versions_) {
        field(name);
        number(value);
    }
    number(graph_.size());
    for (const auto& [id, fact] : graph_) {
        field(id);
        field(fact.digest);
        number(fact.head);
        number(fact.observed);
        auto it = receipts_.find(id);
        if (it == receipts_.end()) field("-");
        else field(it->second);
        number(fact.reads.size());
        for (const auto& dep : fact.reads) field(dep);
    }
    require(out.size() <= checkpoint_limit, "checkpoint length");
    return out;
}

void RevisionSession::restore(const std::string& bytes, const std::string& expected_digest) {
    restore_impl(bytes, expected_digest, false);
}

void RevisionSession::restore_impl(const std::string& bytes, const std::string& expected_digest,
                                   bool components) {
    require(!busy_ && !epoch_, "restore requires a fresh session");
    require(bytes.size() <= checkpoint_limit && expected_digest.size() == 64 &&
            Sha256::hash_hex(bytes) == expected_digest, "checkpoint pin");
    Fields in{bytes};
    require(in.take() == (components ? "ptah36-v1" : checkpoint_tag) && in.take() == scope_, "checkpoint scope or format");
    RevisionSession next(scope_);
    next.epoch_ = in.number();
    next.root_ = in.take();
    require(next.epoch_ && digest_hex(next.root_), "checkpoint epoch or root");
    auto authorities = in.count(32);
    require(authorities >= 2, "checkpoint authorities");
    std::string last;
    for (std::size_t i = 0; i < authorities; ++i) {
        last = in.key(last);
        next.authorities_.insert(last);
    }
    auto versions = in.count(limit);
    require(versions, "checkpoint versions");
    last.clear();
    for (std::size_t i = 0; i < versions; ++i) {
        last = in.key(last);
        auto value = in.number();
        require(value, "checkpoint version");
        next.versions_.emplace(last, value);
    }
    auto files = in.count(limit);
    std::size_t edges = edge_limit;
    last.clear();
    for (std::size_t i = 0; i < files; ++i) {
        last = in.key(last);
        auto& fact = next.graph_[last];
        fact.digest = in.take();
        require(digest_hex(fact.digest), "checkpoint digest");
        fact.head = in.number();
        fact.observed = in.number();
        auto receipt = in.take();
        if (receipt != "-") {
            require(digest_hex(receipt) && fact.head && fact.head == fact.observed,
                    "checkpoint receipt");
            next.receipts_.emplace(last, std::move(receipt));
        }
        auto reads = in.count(edges);
        edges -= reads;
        std::string previous;
        for (std::size_t j = 0; j < reads; ++j) {
            previous = in.key(previous);
            fact.reads.insert(previous);
        }
    }
    require(in.rest.empty(), "checkpoint suffix");
    for (const auto& [id, fact] : next.graph_) {
        if (!next.receipts_.contains(id)) continue;
        for (const auto& dep : fact.reads)
            require(next.receipts_.contains(dep), "checkpoint missing dependency");
    }
    require(table_root(prefix_for(scope_, next.epoch_, components), next.receipts_) == next.root_,
            "checkpoint table root");

    // Never deserialize executable state or manufacture live coverage. Only
    // the host-pinned historical graph and receipts survive the restart.
    graph_.swap(next.graph_);
    receipts_.swap(next.receipts_);
    authorities_.swap(next.authorities_);
    versions_.swap(next.versions_);
    root_.swap(next.root_);
    epoch_ = next.epoch_;
}
} // namespace adi::ptah
