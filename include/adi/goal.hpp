#pragma once
#include "adi/sha256.hpp"
#include <array>
#include <string_view>

namespace adi::ptah {

// Provision independently, outside the candidate's writable workspace.
struct GoalPins {
    std::string goal_sha256, source_sha256, executable_sha256;
};

// The host obtains these facts from its own checker and behavior replay.
// A matching file alone cannot attest the checker or the proof context.
struct CheckedBuild {
    std::string_view goal, source, executable, verdict;
    bool checker_succeeded{}, behavior_matched{};
};

struct GoalCheck {
    std::array<unsigned char, 4> flags{};
    [[nodiscard]] bool matched() const noexcept {
        return flags == std::array<unsigned char, 4>{1, 1, 1, 1};
    }
};

[[nodiscard]] inline GoalCheck compare_build(const GoalPins& pins, const CheckedBuild& b) {
    const bool intent = !b.goal.empty() && !b.source.empty()
        && Sha256::hash_hex(b.goal) == pins.goal_sha256
        && Sha256::hash_hex(b.source) == pins.source_sha256;
    const bool artifact = !b.executable.empty()
        && Sha256::hash_hex(b.executable) == pins.executable_sha256;
    const bool evidence = b.checker_succeeded && !b.verdict.empty()
        && b.verdict == b.executable;
    return {{intent, artifact, evidence, b.behavior_matched}};
}
} // namespace adi::ptah
