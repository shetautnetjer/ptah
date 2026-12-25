#pragma once
#include "adi/inventory.hpp"
#include <functional>
#include <memory>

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
    std::string scope_, root_{"-"};
    std::uint64_t epoch_{};
    std::set<std::string> authorities_;
    Versions versions_;
    SourceGraph graph_;
    ReceiptTable receipts_;
    std::unique_ptr<VerificationPlan> plan_;
    bool busy_{};
};
} // namespace adi::ptah
