#include "adi/revision.hpp"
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

std::string prefix_for(const std::string& scope, std::uint64_t epoch) {
    return "ptah33 " + scope + " " + std::to_string(epoch);
}
std::string table_root(const std::string& prefix, const ReceiptTable& table) {
    Sha256 h;
    h.update(prefix + "\n");
    for (const auto& [id, receipt] : table) h.update(id + " " + receipt + "\n");
    return h.hex_digest();
}

void frame(RevisionUpdate& out, const ReceiptTable& before, const ReceiptTable& after,
           const std::string& scope, std::uint64_t epoch, const std::string& previous) {
    auto prefix = prefix_for(scope, epoch);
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
    auto binding = context(policy);
    auto digests = hash_records(revision_records(scope_, next), 1);
    auto coverage = assess(policy, read(), digests);
    require(coverage.verdict == Verdict::verified, "inventory refused");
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
    require(!busy_ && epoch_, "no committed snapshot or busy");
    require(versions_.size() <= limit, "checkpoint version count");
    std::string out;
    auto field = [&](std::string_view s) { out.append(s); out.push_back('\n'); };
    auto number = [&](std::uint64_t n) { field(std::to_string(n)); };
    field(checkpoint_tag);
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
    require(!busy_ && !epoch_, "restore requires a fresh session");
    require(bytes.size() <= checkpoint_limit && expected_digest.size() == 64 &&
            Sha256::hash_hex(bytes) == expected_digest, "checkpoint pin");
    Fields in{bytes};
    require(in.take() == checkpoint_tag && in.take() == scope_, "checkpoint scope or format");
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
    require(table_root(prefix_for(scope_, next.epoch_), next.receipts_) == next.root_,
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
