#include "adi/checkpoint.hpp"
#include "adi/sha256.hpp"

#include <optional>
#include <string_view>

namespace adi::ptah {
namespace {
using Index = std::map<std::string_view, std::string_view>;

bool index_records(const Checkpoint& state, Index& out) {
    if (state.registry.empty() || state.records.empty()) return false;
    for (const auto& [id, bytes] : state.records) {
        if (id.empty() || bytes.empty() || !out.emplace(id, bytes).second) return false;
    }
    return true;
}

void append(Sha256& hash, std::string_view value) {
    hash.update(std::to_string(value.size()));
    hash.update("#");
    hash.update(value);
}

void bind_state(Sha256& hash, const Checkpoint& state, const Index& items) {
    append(hash, std::to_string(state.epoch));
    append(hash, state.registry);
    append(hash, std::to_string(items.size()));
    for (const auto& [id, bytes] : items) {
        append(hash, id);
        append(hash, bytes);
    }
}

Finding compare(const Checkpoint& baseline, const Checkpoint& replay,
                std::optional<std::uint64_t> trial, std::uint64_t current,
                const std::string& expected_registry, bool watch = false) {
    if (!baseline.epoch || baseline.epoch >= current || replay.epoch != current ||
        (trial && (*trial <= baseline.epoch || *trial >= current))) {
        return {Verdict::deferred, "stale_checkpoint", {}};
    }
    Index pinned, observed;
    if (expected_registry.empty() || !index_records(baseline, pinned) || !index_records(replay, observed))
        return {Verdict::deferred, "invalid_checkpoint", {}};
    if (watch) {
        auto valid = [](const Index& records) {
            for (const auto& entry : records) {
                auto state = entry.second;
                if (state.starts_with("text s:file:")) state.remove_prefix(12);
                else if (state.starts_with("text s:env:")) state.remove_prefix(11);
                else return false;
                if (state != "absent" && (state.size() != 65 || state[0] != 'v' ||
                    state.find_first_not_of("0123456789abcdef", 1) != std::string_view::npos))
                    return false;
            }
            return true;
        };
        if (pinned.size() != observed.size() || !valid(pinned) || !valid(observed))
            return {Verdict::deferred, "incomplete_watch", {}};
    }
    if (expected_registry != replay.registry)
        return {Verdict::refuted, "registry_mismatch", {}};
    for (const auto& [id, expected] : pinned) {
        const auto found = observed.find(id);
        if (found == observed.end()) return {Verdict::deferred, "missing_record", {}};
        if (found->second != expected) return {Verdict::refuted, "behavior_changed", {}};
    }
    if (trial && observed.size() != pinned.size())
        return {Verdict::refuted, "unexpected_record", {}};

    Sha256 hash;
    append(hash, watch ? "ptah/watch/v1" : trial ? "ptah/rollback/v1" : "ptah/retention/v1");
    if (trial) append(hash, std::to_string(*trial));
    bind_state(hash, baseline, pinned);
    bind_state(hash, replay, observed);
    return {Verdict::verified, watch ? "unchanged" : trial ? "restored" : "retained", hash.hex_digest()};
}
} // namespace

Finding check_watch(const Checkpoint& baseline, const Checkpoint& replay,
                    std::uint64_t current_epoch) {
    return compare(baseline, replay, std::nullopt, current_epoch, baseline.registry, true);
}

Finding check_retention(const Checkpoint& baseline, const Checkpoint& candidate,
                        std::uint64_t current_epoch) {
    return check_retention(baseline, candidate, current_epoch, baseline.registry);
}

Finding check_retention(const Checkpoint& baseline, const Checkpoint& candidate,
                        std::uint64_t current_epoch, const std::string& expected_registry) {
    return compare(baseline, candidate, std::nullopt, current_epoch, expected_registry);
}

Finding check_rollback(const Checkpoint& baseline, const Checkpoint& restored,
                       std::uint64_t trial_epoch, std::uint64_t current_epoch) {
    return compare(baseline, restored, trial_epoch, current_epoch, baseline.registry);
}
} // namespace adi::ptah
