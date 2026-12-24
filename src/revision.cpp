#include "adi/revision.hpp"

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

// Flatten only the affected read sets. Include edges in each leaf digest so
// a rewiring inside a cycle cannot reuse an old receipt with identical reach.
std::string derive(const std::string& id, const SourceGraph& graph, const Report& direct,
                   std::size_t& budget) {
    std::set<std::string> visited{id};
    std::vector<std::string> todo{id};
    while (!todo.empty()) {
        require(budget > 0, "reachability budget");
        --budget;
        auto node = todo.back();
        todo.pop_back();
        auto it = direct.find(node);
        if (it == direct.end() || it->second.verdict != Verdict::verified) return {};
        const auto& reads = graph.at(node).reads;
        require(budget >= reads.size(), "reachability budget");
        budget -= reads.size();
        for (const auto& dep : reads)
            if (visited.insert(dep).second) todo.push_back(dep);
    }
    Sha256 h;
    h.update("ptah33 claim " + id + "\n");
    for (const auto& node : visited) h.update(node + " " + direct.at(node).receipt + "\n");
    return h.hex_digest();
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
        if (cold || dirty.contains(id)) {
            out.evaluated.insert(id);
            auto receipt = derive(id, next, direct.report, budget);
            if (!receipt.empty()) table.emplace(id, std::move(receipt));
        } else if (receipts_.contains(id)) table.emplace(id, receipts_.at(id));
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
