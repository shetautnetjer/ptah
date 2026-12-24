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

// Additions and a new registry are allowed. Every protected ID must still match.
[[nodiscard]] Finding check_retention(const Checkpoint& baseline, const Checkpoint& candidate,
                                      std::uint64_t current_epoch);

// After the host has restored the registry, require an exact replay in a new epoch.
// Neither function mutates state. Only a verified result has a receipt.
[[nodiscard]] Finding check_rollback(const Checkpoint& baseline, const Checkpoint& restored,
                                     std::uint64_t trial_epoch, std::uint64_t current_epoch);

} // namespace adi::ptah
