#pragma once

#include "adi/json.hpp"
#include "adi/types.hpp"

#include <map>
#include <string>
#include <vector>

namespace adi {

struct Observation {
    RunGeneration run_generation{1};
    AttemptGeneration attempt_generation{1};
    Epoch epoch{1};
    EvidenceKind evidence_kind{EvidenceKind::DIRECT_OBSERVATION};
    std::string view_kind{"native"};
    std::string subject_id{};
    std::string surface_label{};
    std::string settlement_state{"settled"};  // "settled" | "pending" | "failed"
    std::string permission_scope{};
    std::string effect_kind{};
    std::map<std::string, TypedValue> fields{};
    Uncertainty uncertainty{};
    Provenance provenance{};

    [[nodiscard]] JsonValue to_json() const;
    [[nodiscard]] static std::optional<Observation> from_json(const JsonValue& val, std::string* err = nullptr);
};

struct CompareDiscrepancy {
    std::string code{};
    std::string field{};
    std::string detail{};
    bool critical{false};

    [[nodiscard]] JsonValue to_json() const;
};

struct CompareResult {
    bool equivalent{true};
    bool false_visual_equivalence{false};
    bool hidden_state_drift{false};
    bool delayed_settlement{false};
    bool external_disturbance{false};
    bool requires_deliberation{false};
    std::vector<CompareDiscrepancy> discrepancies{};
    std::string summary{};

    [[nodiscard]] JsonValue to_json() const;
};

struct AuthorityRequest {
    std::string action_id{};
    BudgetOutcome budget_outcome{BudgetOutcome::UNKNOWN};
    EvidenceKind evidence_kind{EvidenceKind::PREDICTION};
    bool requires_verified_effect{false};
    bool has_human_or_policy_grant{false};
    RunGeneration run_generation{1};
    Epoch epoch{1};

    [[nodiscard]] static std::optional<AuthorityRequest> from_json(const JsonValue& val, std::string* err = nullptr);
};

struct AuthorityDecision {
    bool allowed{false};
    BudgetOutcome budget_outcome{BudgetOutcome::UNKNOWN};
    EvidenceKind evidence_kind{EvidenceKind::PREDICTION};
    std::string reason_code{};
    std::string detail{};

    [[nodiscard]] JsonValue to_json() const;
};

enum class ComputeOp : std::uint8_t {
    ADD = 0,
    SUB = 1,
    MUL = 2,
    MEAN = 3,
    DELTA = 4,
    SHA256 = 5,
};

struct ComputeRequest {
    ComputeOp op{ComputeOp::ADD};
    std::vector<TypedValue> operands{};
    std::string text_input{};

    [[nodiscard]] static std::optional<ComputeRequest> from_json(const JsonValue& val, std::string* err = nullptr);
};

struct ComputeResult {
    bool ok{false};
    TypedValue value{};
    std::string sha256_hex{};
    std::string error_code{};
    std::string detail{};

    [[nodiscard]] JsonValue to_json() const;
};

struct VerifyRequest {
    std::string action_id{};
    std::map<std::string, TypedValue> expected_effects{};
    Observation post_action_observation{};
    bool allow_pending{false};

    [[nodiscard]] static std::optional<VerifyRequest> from_json(const JsonValue& val, std::string* err = nullptr);
};

struct VerifyResult {
    bool verified{false};
    bool pending{false};
    std::string status{};  // "verified" | "pending" | "mismatch" | "failed"
    std::vector<std::string> mismatches{};
    std::string receipt_sha256{};

    [[nodiscard]] JsonValue to_json() const;
};

class CognitiveOperators {
public:
    // Ingests structured state or adi-env JSON snapshot into a typed Observation with SHA-256 provenance.
    [[nodiscard]] static Observation observe(
        const JsonValue& snapshot,
        RunGeneration run_gen = RunGeneration{1},
        AttemptGeneration attempt_gen = AttemptGeneration{1},
        Epoch epoch = Epoch{1});

    // Compares two observations (e.g., surface projection vs native state, or baseline vs post-disturbance).
    [[nodiscard]] static CompareResult compare(
        const Observation& baseline_or_surface,
        const Observation& native_or_current);

    // Deterministic fail-closed authority gate.
    [[nodiscard]] static AuthorityDecision authorize(const AuthorityRequest& req);

    // Deterministic math/stats/SHA-256 with strict unit validation.
    [[nodiscard]] static ComputeResult compute(const ComputeRequest& req);

    // Reconciles claimed/predicted action effect against independently observed post-action native state.
    [[nodiscard]] static VerifyResult verify(const VerifyRequest& req);
};

}  // namespace adi
