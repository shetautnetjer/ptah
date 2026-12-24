#pragma once

#include "adi/ptah.hpp"

namespace adi::ptah {

// Host-supplied observations. Each record is (stable ID, canonical bytes).
// Pin the trusted baseline outside the candidate and collect a fresh replay.
struct Checkpoint {
    std::uint64_t epoch{};
    std::string registry;
    Records records;
};

// Exact set of observed dependency IDs. Unknown states never earn a receipt.
[[nodiscard]] Finding check_watch(const Checkpoint& baseline, const Checkpoint& replay,
                                  std::uint64_t current_epoch);

// Additions are allowed. The registry must match the baseline by default.
[[nodiscard]] Finding check_retention(const Checkpoint& baseline, const Checkpoint& candidate,
                                      std::uint64_t current_epoch);

// For an upgrade the host must independently pin the intended registry.
[[nodiscard]] Finding check_retention(const Checkpoint& baseline, const Checkpoint& candidate,
                                      std::uint64_t current_epoch,
                                      const std::string& expected_registry);

// After the host has restored the registry, require an exact replay in a new epoch.
// Neither function mutates state. Only a verified result has a receipt.
[[nodiscard]] Finding check_rollback(const Checkpoint& baseline, const Checkpoint& restored,
                                     std::uint64_t trial_epoch, std::uint64_t current_epoch);

} // namespace adi::ptah
