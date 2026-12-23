#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace adi {

struct RunGeneration {
    std::uint64_t value{1};

    [[nodiscard]] constexpr RunGeneration next() const noexcept {
        return RunGeneration{value + 1};
    }

    constexpr auto operator<=>(const RunGeneration&) const noexcept = default;
};

struct AttemptGeneration {
    std::uint64_t value{1};

    [[nodiscard]] constexpr AttemptGeneration next() const noexcept {
        return AttemptGeneration{value + 1};
    }

    constexpr auto operator<=>(const AttemptGeneration&) const noexcept = default;
};

struct Epoch {
    std::uint64_t value{1};

    [[nodiscard]] constexpr Epoch next() const noexcept {
        return Epoch{value + 1};
    }

    constexpr auto operator<=>(const Epoch&) const noexcept = default;
};

enum class BudgetOutcome : std::uint8_t {
    ALLOW = 0,
    DENY = 1,
    UNKNOWN = 2,
};

[[nodiscard]] constexpr bool is_allowed(BudgetOutcome outcome) noexcept {
    // Fail-closed: UNKNOWN and DENY never evaluate as allowed.
    return outcome == BudgetOutcome::ALLOW;
}

[[nodiscard]] constexpr const char* to_string(BudgetOutcome outcome) noexcept {
    switch (outcome) {
        case BudgetOutcome::ALLOW:
            return "ALLOW";
        case BudgetOutcome::DENY:
            return "DENY";
        case BudgetOutcome::UNKNOWN:
            return "UNKNOWN";
    }
    return "UNKNOWN";
}

enum class EvidenceKind : std::uint8_t {
    DIRECT_OBSERVATION = 0,
    PREDICTION = 1,
    REMEMBERED = 2,
    VERIFIED_EFFECT = 3,
};

[[nodiscard]] constexpr const char* to_string(EvidenceKind kind) noexcept {
    switch (kind) {
        case EvidenceKind::DIRECT_OBSERVATION:
            return "DIRECT_OBSERVATION";
        case EvidenceKind::PREDICTION:
            return "PREDICTION";
        case EvidenceKind::REMEMBERED:
            return "REMEMBERED";
        case EvidenceKind::VERIFIED_EFFECT:
            return "VERIFIED_EFFECT";
    }
    return "UNKNOWN";
}

struct Uncertainty {
    bool calibrated{false};
    bool abstained{true};
    double confidence{0.0};
    std::string reason{};
};

struct TypedValue {
    using Storage = std::variant<double, std::int64_t, std::string, bool>;

    Storage data{false};
    std::string unit{"unitless"};
    int precision{6};

    [[nodiscard]] bool is_numeric() const noexcept {
        return std::holds_alternative<double>(data) || std::holds_alternative<std::int64_t>(data);
    }

    [[nodiscard]] double as_double() const noexcept {
        if (const auto* d = std::get_if<double>(&data)) {
            return *d;
        }
        if (const auto* i = std::get_if<std::int64_t>(&data)) {
            return static_cast<double>(*i);
        }
        if (const auto* b = std::get_if<bool>(&data)) {
            return *b ? 1.0 : 0.0;
        }
        return 0.0;
    }

    bool operator==(const TypedValue& other) const = default;
};

struct Provenance {
    std::string source{};
    std::string revision{};
    std::string timestamp_utc{};
    std::string content_sha256{};
};

}  // namespace adi
