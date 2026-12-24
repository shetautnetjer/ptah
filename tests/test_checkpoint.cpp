#include "adi/checkpoint.hpp"

#include <algorithm>
#include <stdexcept>

using namespace adi::ptah;

static std::string verified(const Finding& f) {
    if (f.verdict != Verdict::verified || f.receipt.size() != 64)
        throw std::runtime_error("expected receipt: " + f.reason);
    return f.receipt;
}

static void blocked(const Finding& f, Verdict verdict, const std::string& reason) {
    if (f.verdict != verdict || !f.receipt.empty() || f.reason != reason)
        throw std::runtime_error("expected " + reason + ", got " + f.reason);
}

static void different(const std::string& a, const std::string& b) {
    if (a == b) throw std::runtime_error("receipt did not bind changed input");
}

int main() {
    const Checkpoint pinned{1, "registry", {{"cfg", "text s:file:absent"}}};
    Checkpoint actual{2, pinned.registry, pinned.records};
    different(verified(check_watch(pinned, actual, 2)),
              verified(check_retention(pinned, actual, 2)));
    actual.records.emplace_back("extra", "text s:env:absent");
    blocked(check_watch(pinned, actual, 2), Verdict::deferred, "incomplete_watch");
    actual.records.erase(actual.records.begin());
    blocked(check_watch(pinned, actual, 2), Verdict::deferred, "missing_record");
    actual.records = {{"cfg", "text s:file:v" + std::string(64, 'a')}};
    blocked(check_watch(pinned, actual, 2), Verdict::refuted, "behavior_changed");

    // Synthetic AYA-EVOLVE shapes. Retain each hold and each output by identity.
    const Checkpoint base{1, "original", {{"case-A/hold","true"}, {"case-B/value","blue"}}};
    Checkpoint next{2, "original", base.records};
    next.records.emplace_back("case-C/value", "extra");
    const auto kept = verified(check_retention(base, next, 2));
    auto upgraded = next;
    upgraded.registry = "expanded";
    blocked(check_retention(base, upgraded, 2), Verdict::refuted, "registry_mismatch");
    blocked(check_retention(base, upgraded, 2, "other"), Verdict::refuted, "registry_mismatch");
    blocked(check_retention(base, upgraded, 2, ""), Verdict::deferred, "invalid_checkpoint");
    different(kept, verified(check_retention(base, upgraded, 2, "expanded")));
    upgraded.records[0].second = "false";
    blocked(check_retention(base, upgraded, 2, "expanded"), Verdict::refuted, "behavior_changed");
    auto bad = next;
    bad.records[0].second = "false";
    blocked(check_retention(base, bad, 2), Verdict::refuted, "behavior_changed");
    bad = next;
    bad.records[1].first = "substitute";
    blocked(check_retention(base, bad, 2), Verdict::deferred, "missing_record");
    bad = next;
    bad.records.push_back(bad.records.front());
    blocked(check_retention(base, bad, 2), Verdict::deferred, "invalid_checkpoint");
    bad = next;
    bad.records.back().second = "modified";
    different(kept, verified(check_retention(base, bad, 2)));
    blocked(check_retention(base, next, 3), Verdict::deferred, "stale_checkpoint");
    blocked(check_retention(base, base, 1), Verdict::deferred, "stale_checkpoint");
    for (const auto& malformed : std::vector<Checkpoint>{
             {1,"r",{}}, {1,"",base.records}, {1,"r",{{"","x"}}},
             {1,"r",{{"a",""}}}, {1,"r",{{"a","b"},{"a","c"}}}}) {
        blocked(check_retention(malformed, next, 2), Verdict::deferred, "invalid_checkpoint");
    }
    Checkpoint restored{4, base.registry, base.records};
    const auto exact = verified(check_rollback(base, restored, 2, 4));
    different(exact, verified(check_retention(base, restored, 4)));
    different(exact, verified(check_rollback(base, restored, 3, 4)));
    std::reverse(restored.records.begin(), restored.records.end());
    if (verified(check_rollback(base, restored, 2, 4)) != exact)
        throw std::runtime_error("record order affected receipt");
    for (auto trial : {0,1,4,5})
        blocked(check_rollback(base, restored, trial, 4), Verdict::deferred, "stale_checkpoint");
    blocked(check_rollback(base, restored, 2, 5), Verdict::deferred, "stale_checkpoint");
    bad = restored;
    bad.registry = "still-expanded";
    blocked(check_rollback(base, bad, 2, 4), Verdict::refuted, "registry_mismatch");
    bad = restored;
    bad.records.emplace_back("residue","old trial");
    blocked(check_rollback(base, bad, 2, 4), Verdict::refuted, "unexpected_record");
    restored.records[0].second += std::string("\0x", 2);
    blocked(check_rollback(base, restored, 2, 4), Verdict::refuted, "behavior_changed");
    // Same number of successes, different protected case. Aggregate totals cannot pass.
    Checkpoint a{1,"r",{{"A","pass"},{"B","fail"}}};
    Checkpoint b{3,"r",{{"A","fail"},{"B","pass"}}};
    blocked(check_rollback(a,b,2,3), Verdict::refuted, "behavior_changed");
}
