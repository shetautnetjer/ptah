#pragma once
#include "adi/inventory.hpp"
#include <functional>
#include <memory>
#include <utility>

namespace adi::ptah {

// One trusted host supplies the complete current graph. Resolve names before
// submission. Missing evidence is represented by observed=0, never by reuse.
struct SourceFact {
    std::string digest;
    std::uint64_t head{}, observed{};
    std::set<std::string> reads;
    bool operator==(const SourceFact&) const = default;
};
using SourceGraph = std::map<std::string, SourceFact>;
using ReceiptTable = std::map<std::string, std::string>;
using InventoryReader = std::function<std::vector<Inventory>()>;

// Canonical bytes for independent producers. Never trust the claimant to pin itself.
[[nodiscard]] Records revision_records(const std::string& scope, const SourceGraph& graph);

struct RevisionUpdate {
    std::string root, delta, coverage;
    std::set<std::string> evaluated, invalidated, deferred;
    std::size_t direct_checks{};
};

class ComponentSession;

class RevisionSession {
public:
    // One owner. Serialize refreshes. The reader must not reenter the session.
    explicit RevisionSession(std::string scope);
    RevisionSession(const RevisionSession&) = delete;
    RevisionSession& operator=(const RevisionSession&) = delete;
    [[nodiscard]] RevisionUpdate refresh(const InventoryPolicy&, const SourceGraph&,
                                         const InventoryReader&, bool full = false);
    // Canonical committed history, never live authority. Restore only into
    // a fresh session with the latest independent, trusted SHA-256 pin.
    [[nodiscard]] std::string checkpoint() const;
    void restore(const std::string& bytes, const std::string& expected_digest);
    // Historical only until a new refresh returns successfully.
    [[nodiscard]] const ReceiptTable& receipts() const noexcept { return receipts_; }
private:
    friend class ComponentSession;
    RevisionUpdate refresh_impl(const InventoryPolicy&, const SourceGraph&, const InventoryReader&,
                                bool, ComponentSession*, bool);
    std::string checkpoint_impl(bool) const;
    void restore_impl(const std::string&, const std::string&, bool);
    std::string scope_, root_{"-"};
    std::uint64_t epoch_{};
    std::set<std::string> authorities_;
    Versions versions_;
    SourceGraph graph_;
    ReceiptTable receipts_;
    std::unique_ptr<VerificationPlan> plan_;
    bool busy_{};
};
// Authority-side helpers. Each authority must capture its own complete graphs.
// For deltas use the prior independently verified coverage receipt, not the table root.
[[nodiscard]] Records component_records(const std::string& scope, const SourceGraph& graph);
[[nodiscard]] Records component_changes(const std::string& scope, const SourceGraph& before,
                                        const SourceGraph& after, const std::string& parent);

// Explicit, separate PTAH-36 stream. Never infer the protocol from untrusted input.
class ComponentSession {
public:
    explicit ComponentSession(std::string scope) : state_(std::move(scope)) {}
    [[nodiscard]] RevisionUpdate refresh(const InventoryPolicy& p, const SourceGraph& g,
                                         const InventoryReader& read, bool full = false) {
        return state_.refresh_impl(p, g, read, full, this, false);
    }
    // Requires a successful full-inventory refresh in this process first.
    [[nodiscard]] RevisionUpdate refresh_delta(const InventoryPolicy& p, const SourceGraph& g,
                                               const InventoryReader& read) {
        return state_.refresh_impl(p, g, read, false, this, true);
    }
    [[nodiscard]] std::string checkpoint() const { return state_.checkpoint_impl(true); }
    void restore(const std::string& bytes, const std::string& expected_digest) {
        state_.restore_impl(bytes, expected_digest, true);
    }
    [[nodiscard]] const ReceiptTable& receipts() const noexcept { return state_.receipts(); }
private:
    friend class RevisionSession;
    RevisionSession state_;
    std::string coverage_;
    Records cache_;
};
} // namespace adi::ptah
