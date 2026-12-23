#pragma once

#include "adi/operators.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace adi::ptah {

// The caller supplies a trusted snapshot, scoped to a single authority per key.
struct Key {
    std::string subject, scope, source;
    auto operator<=>(const Key&) const = default;
};

struct Head {
    std::uint64_t revision{0}; // positive decimal within this authority, zero means unknown
    RunGeneration run{};
    AttemptGeneration attempt{};
    Epoch epoch{};
};

struct Claim {
    std::string id;
    Key key;
    std::string field;
    TypedValue expected;
    std::vector<std::string> requires_verified;
};

enum class Verdict { verified, refuted, deferred };

struct Finding {
    Verdict verdict{Verdict::deferred};
    std::string reason;
    std::string receipt; // empty for deferred claims
};

using Heads = std::map<Key, Head>;
// The host owns the inventory and independently supplies the current epoch.
struct Coverage {
    std::uint64_t epoch{};
    std::map<std::string, std::string> members;
};
using Records = std::vector<std::pair<std::string, std::string>>;
[[nodiscard]] Finding check_coverage(const Coverage&, std::uint64_t current_epoch,
                                     const Records& presented);

using Report = std::map<std::string, Finding>;

// Claims must be in dependency order. Reject malformed graphs with invalid_argument.
// Verification never performs a side effect or grants execution authority.
[[nodiscard]] Report verify(const std::vector<Claim>& claims, const Heads& heads,
                            const std::vector<Observation>& observations);

// A fixed, validated graph. Each call takes a complete immutable snapshot.
// One owner per plan. Independent ready claims can use bounded worker threads.
struct Update {
    Report report;
    std::set<std::string> evaluated;
    std::set<std::string> invalidated;
};

class VerificationPlan {
public:
    explicit VerificationPlan(std::vector<Claim> claims);
    [[nodiscard]] Update refresh(const Heads&, const std::vector<Observation>&,
                                 unsigned workers=1);
private:
    std::vector<Claim> claims_;
    std::vector<std::vector<std::size_t>> levels_;
    std::map<Key,std::string> fingerprints_;
    Report previous_;
};

// Recheck every time. Never reuse an old outcome if evidence or dependencies changed.
[[nodiscard]] std::set<std::string> invalidated(const Report& before, const Report& after);

}  // namespace adi::ptah
