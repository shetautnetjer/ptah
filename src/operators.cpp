#include "adi/operators.hpp"
#include "adi/sha256.hpp"

#include <cmath>
#include <numeric>
#include <sstream>

namespace adi {

namespace {

JsonValue typed_value_to_json(const TypedValue& tv) {
    JsonObject obj;
    if (const auto* d = std::get_if<double>(&tv.data)) {
        obj["type"] = JsonValue("double");
        obj["value"] = JsonValue(*d);
    } else if (const auto* i = std::get_if<std::int64_t>(&tv.data)) {
        obj["type"] = JsonValue("int");
        obj["value"] = JsonValue(*i);
    } else if (const auto* s = std::get_if<std::string>(&tv.data)) {
        obj["type"] = JsonValue("string");
        obj["value"] = JsonValue(*s);
    } else if (const auto* b = std::get_if<bool>(&tv.data)) {
        obj["type"] = JsonValue("bool");
        obj["value"] = JsonValue(*b);
    }
    obj["unit"] = JsonValue(tv.unit);
    obj["precision"] = JsonValue(tv.precision);
    return JsonValue(std::move(obj));
}

std::optional<TypedValue> typed_value_from_json(const JsonValue& v) {
    if (const auto* obj = v.as_object()) {
        if (obj->contains("value")) {
            TypedValue tv;
            tv.unit = v.get_string("unit", "unitless");
            tv.precision = static_cast<int>(v.get_int("precision", 6));
            const auto* inner = v.get("value");
            const std::string t = v.get_string("type", "");
            if (t == "double" || (t.empty() && inner->is_double())) {
                if (auto d = inner->as_double()) {
                    tv.data = *d;
                    return tv;
                }
            } else if (t == "int" || (t.empty() && inner->is_int())) {
                if (auto i = inner->as_int()) {
                    tv.data = *i;
                    return tv;
                }
            } else if (t == "bool" || (t.empty() && inner->is_bool())) {
                if (auto b = inner->as_bool()) {
                    tv.data = *b;
                    return tv;
                }
            } else if (t == "string" || (t.empty() && inner->is_string())) {
                if (const auto* s = inner->as_string()) {
                    tv.data = *s;
                    return tv;
                }
            }
        }
    }
    // Shorthand scalar conversion
    TypedValue tv;
    if (auto b = v.as_bool()) {
        tv.data = *b;
        return tv;
    }
    if (auto i = v.as_int()) {
        tv.data = *i;
        return tv;
    }
    if (auto d = v.as_double()) {
        tv.data = *d;
        return tv;
    }
    if (const auto* s = v.as_string()) {
        tv.data = *s;
        return tv;
    }
    return std::nullopt;
}

bool typed_values_equal(const TypedValue& a, const TypedValue& b) {
    if (a.unit != b.unit) return false;
    if (a.is_numeric() && b.is_numeric()) {
        return std::fabs(a.as_double() - b.as_double()) <= 1e-9;
    }
    return a.data == b.data;
}

BudgetOutcome parse_budget_outcome(std::string_view s) {
    if (s == "ALLOW" || s == "allow") return BudgetOutcome::ALLOW;
    if (s == "DENY" || s == "deny") return BudgetOutcome::DENY;
    return BudgetOutcome::UNKNOWN;
}

EvidenceKind parse_evidence_kind(std::string_view s) {
    if (s == "DIRECT_OBSERVATION" || s == "direct_observation") return EvidenceKind::DIRECT_OBSERVATION;
    if (s == "VERIFIED_EFFECT" || s == "verified_effect") return EvidenceKind::VERIFIED_EFFECT;
    if (s == "REMEMBERED" || s == "remembered") return EvidenceKind::REMEMBERED;
    return EvidenceKind::PREDICTION;
}

}  // namespace

JsonValue Observation::to_json() const {
    JsonObject obj;
    obj["run_generation"] = JsonValue(run_generation.value);
    obj["attempt_generation"] = JsonValue(attempt_generation.value);
    obj["epoch"] = JsonValue(epoch.value);
    obj["evidence_kind"] = JsonValue(std::string(to_string(evidence_kind)));
    obj["view_kind"] = JsonValue(view_kind);
    obj["subject_id"] = JsonValue(subject_id);
    obj["surface_label"] = JsonValue(surface_label);
    obj["settlement_state"] = JsonValue(settlement_state);
    obj["permission_scope"] = JsonValue(permission_scope);
    obj["effect_kind"] = JsonValue(effect_kind);

    JsonObject fields_obj;
    for (const auto& [k, v] : fields) {
        fields_obj[k] = typed_value_to_json(v);
    }
    obj["fields"] = JsonValue(std::move(fields_obj));

    JsonObject unc;
    unc["calibrated"] = JsonValue(uncertainty.calibrated);
    unc["abstained"] = JsonValue(uncertainty.abstained);
    unc["confidence"] = JsonValue(uncertainty.confidence);
    unc["reason"] = JsonValue(uncertainty.reason);
    obj["uncertainty"] = JsonValue(std::move(unc));

    JsonObject prov;
    prov["source"] = JsonValue(provenance.source);
    prov["revision"] = JsonValue(provenance.revision);
    prov["timestamp_utc"] = JsonValue(provenance.timestamp_utc);
    prov["content_sha256"] = JsonValue(provenance.content_sha256);
    obj["provenance"] = JsonValue(std::move(prov));
    return JsonValue(std::move(obj));
}

std::optional<Observation> Observation::from_json(const JsonValue& val, std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "observation must be a JSON object";
        return std::nullopt;
    }
    Observation obs;
    obs.run_generation.value = static_cast<std::uint64_t>(val.get_int("run_generation", 1));
    obs.attempt_generation.value = static_cast<std::uint64_t>(val.get_int("attempt_generation", 1));
    obs.epoch.value = static_cast<std::uint64_t>(val.get_int("epoch", 1));
    obs.evidence_kind = parse_evidence_kind(val.get_string("evidence_kind", "DIRECT_OBSERVATION"));
    obs.view_kind = val.get_string("view_kind", "native");
    obs.subject_id = val.get_string("subject_id", "unknown");
    obs.surface_label = val.get_string("surface_label", "");
    obs.settlement_state = val.get_string("settlement_state", "settled");
    obs.permission_scope = val.get_string("permission_scope", "");
    obs.effect_kind = val.get_string("effect_kind", "");

    if (const auto* f = val.get("fields")) {
        if (const auto* fobj = f->as_object()) {
            for (const auto& [k, v] : *fobj) {
                if (auto tv = typed_value_from_json(v)) {
                    obs.fields[k] = std::move(*tv);
                }
            }
        }
    }
    if (const auto* u = val.get("uncertainty")) {
        obs.uncertainty.calibrated = u->get_bool("calibrated", true);
        obs.uncertainty.abstained = u->get_bool("abstained", false);
        obs.uncertainty.confidence = u->get_double("confidence", 1.0);
        obs.uncertainty.reason = u->get_string("reason", "");
    } else {
        obs.uncertainty.calibrated = true;
        obs.uncertainty.abstained = false;
        obs.uncertainty.confidence = 1.0;
    }
    if (const auto* p = val.get("provenance")) {
        obs.provenance.source = p->get_string("source", "unknown");
        obs.provenance.revision = p->get_string("revision", "1");
        obs.provenance.timestamp_utc = p->get_string("timestamp_utc", "");
        obs.provenance.content_sha256 = p->get_string("content_sha256", "");
    }
    if (obs.provenance.content_sha256.empty()) {
        obs.provenance.content_sha256 = Sha256::hash_hex(val.dump());
    }
    return obs;
}

JsonValue CompareDiscrepancy::to_json() const {
    JsonObject obj;
    obj["code"] = JsonValue(code);
    obj["field"] = JsonValue(field);
    obj["detail"] = JsonValue(detail);
    obj["critical"] = JsonValue(critical);
    return JsonValue(std::move(obj));
}

JsonValue CompareResult::to_json() const {
    JsonObject obj;
    obj["equivalent"] = JsonValue(equivalent);
    obj["false_visual_equivalence"] = JsonValue(false_visual_equivalence);
    obj["hidden_state_drift"] = JsonValue(hidden_state_drift);
    obj["delayed_settlement"] = JsonValue(delayed_settlement);
    obj["external_disturbance"] = JsonValue(external_disturbance);
    obj["requires_deliberation"] = JsonValue(requires_deliberation);
    obj["summary"] = JsonValue(summary);

    JsonArray arr;
    for (const auto& d : discrepancies) {
        arr.push_back(d.to_json());
    }
    obj["discrepancies"] = JsonValue(std::move(arr));
    return JsonValue(std::move(obj));
}

std::optional<AuthorityRequest> AuthorityRequest::from_json(const JsonValue& val, std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "authority request must be a JSON object";
        return std::nullopt;
    }
    AuthorityRequest req;
    req.action_id = val.get_string("action_id", "unnamed_action");
    req.budget_outcome = parse_budget_outcome(val.get_string("budget_outcome", "UNKNOWN"));
    req.evidence_kind = parse_evidence_kind(val.get_string("evidence_kind", "PREDICTION"));
    req.requires_verified_effect = val.get_bool("requires_verified_effect", false);
    req.has_human_or_policy_grant = val.get_bool("has_human_or_policy_grant", false);
    req.run_generation.value = static_cast<std::uint64_t>(val.get_int("run_generation", 1));
    req.epoch.value = static_cast<std::uint64_t>(val.get_int("epoch", 1));
    return req;
}

JsonValue AuthorityDecision::to_json() const {
    JsonObject obj;
    obj["allowed"] = JsonValue(allowed);
    obj["budget_outcome"] = JsonValue(std::string(to_string(budget_outcome)));
    obj["evidence_kind"] = JsonValue(std::string(to_string(evidence_kind)));
    obj["reason_code"] = JsonValue(reason_code);
    obj["detail"] = JsonValue(detail);
    return JsonValue(std::move(obj));
}

std::optional<ComputeRequest> ComputeRequest::from_json(const JsonValue& val, std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "compute request must be a JSON object";
        return std::nullopt;
    }
    ComputeRequest req;
    const std::string op = val.get_string("op", "add");
    if (op == "add") req.op = ComputeOp::ADD;
    else if (op == "sub") req.op = ComputeOp::SUB;
    else if (op == "mul") req.op = ComputeOp::MUL;
    else if (op == "mean") req.op = ComputeOp::MEAN;
    else if (op == "delta") req.op = ComputeOp::DELTA;
    else if (op == "sha256") req.op = ComputeOp::SHA256;
    else {
        if (err) *err = "unsupported compute op: " + op;
        return std::nullopt;
    }

    req.text_input = val.get_string("text_input", "");
    if (const auto* arr_v = val.get("operands")) {
        if (const auto* arr = arr_v->as_array()) {
            for (const auto& item : *arr) {
                if (auto tv = typed_value_from_json(item)) {
                    req.operands.push_back(std::move(*tv));
                } else {
                    if (err) *err = "invalid operand in compute request";
                    return std::nullopt;
                }
            }
        }
    }
    return req;
}

JsonValue ComputeResult::to_json() const {
    JsonObject obj;
    obj["ok"] = JsonValue(ok);
    obj["value"] = typed_value_to_json(value);
    obj["sha256_hex"] = JsonValue(sha256_hex);
    obj["error_code"] = JsonValue(error_code);
    obj["detail"] = JsonValue(detail);
    return JsonValue(std::move(obj));
}

std::optional<VerifyRequest> VerifyRequest::from_json(const JsonValue& val, std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "verify request must be a JSON object";
        return std::nullopt;
    }
    VerifyRequest req;
    req.action_id = val.get_string("action_id", "unknown_action");
    req.allow_pending = val.get_bool("allow_pending", false);
    if (const auto* exp = val.get("expected_effects")) {
        if (const auto* eobj = exp->as_object()) {
            for (const auto& [k, v] : *eobj) {
                if (auto tv = typed_value_from_json(v)) {
                    req.expected_effects[k] = std::move(*tv);
                }
            }
        }
    }
    if (const auto* obs_v = val.get("post_action_observation")) {
        auto obs = Observation::from_json(*obs_v, err);
        if (!obs) return std::nullopt;
        req.post_action_observation = std::move(*obs);
    } else {
        if (err) *err = "missing post_action_observation";
        return std::nullopt;
    }
    return req;
}

JsonValue VerifyResult::to_json() const {
    JsonObject obj;
    obj["verified"] = JsonValue(verified);
    obj["pending"] = JsonValue(pending);
    obj["status"] = JsonValue(status);
    obj["receipt_sha256"] = JsonValue(receipt_sha256);
    JsonArray arr;
    for (const auto& m : mismatches) {
        arr.push_back(JsonValue(m));
    }
    obj["mismatches"] = JsonValue(std::move(arr));
    return JsonValue(std::move(obj));
}

Observation CognitiveOperators::observe(
    const JsonValue& snapshot,
    RunGeneration run_gen,
    AttemptGeneration attempt_gen,
    Epoch epoch) {
    Observation obs;
    obs.run_generation = run_gen;
    obs.attempt_generation = attempt_gen;
    obs.epoch = epoch;
    obs.evidence_kind = EvidenceKind::DIRECT_OBSERVATION;
    obs.view_kind = snapshot.get_string("view_kind", "native");
    obs.subject_id = snapshot.get_string("subject_id", snapshot.get_string("hostname", "adi-env"));
    obs.surface_label = snapshot.get_string("surface_label", obs.subject_id);
    obs.settlement_state = snapshot.get_string("settlement_state", "settled");
    obs.permission_scope = snapshot.get_string("permission_scope", "");
    obs.effect_kind = snapshot.get_string("effect_kind", "");

    // Support direct `fields` map or `adi-env` style snapshot fields.
    if (const auto* f = snapshot.get("fields")) {
        if (const auto* fobj = f->as_object()) {
            for (const auto& [k, v] : *fobj) {
                if (auto tv = typed_value_from_json(v)) {
                    obs.fields[k] = std::move(*tv);
                }
            }
        }
    }
    if (const auto* obj = snapshot.as_object()) {
        for (const auto& [k, v] : *obj) {
            if (k == "fields" || k == "provenance" || k == "uncertainty" ||
                k == "view_kind" || k == "subject_id" || k == "surface_label" ||
                k == "settlement_state" || k == "permission_scope" || k == "effect_kind") {
                continue;
            }
            if (v.is_bool() || v.is_int() || v.is_double() || v.is_string()) {
                if (auto tv = typed_value_from_json(v)) {
                    obs.fields.try_emplace(k, std::move(*tv));
                }
            }
        }
    }

    obs.uncertainty.calibrated = true;
    obs.uncertainty.abstained = (obs.settlement_state == "pending");
    obs.uncertainty.confidence = (obs.view_kind == "surface") ? 0.5 : 1.0;
    if (obs.uncertainty.abstained) {
        obs.uncertainty.reason = "settlement_pending";
    }

    obs.provenance.source = snapshot.get_string("source", "adi-env");
    obs.provenance.revision = snapshot.get_string(
        "revision",
        std::to_string(snapshot.get_int("epoch", static_cast<std::int64_t>(epoch.value))));
    obs.provenance.timestamp_utc = snapshot.get_string("timestamp_utc", "2026-12-15T00:00:00Z");
    obs.provenance.content_sha256 = Sha256::hash_hex(snapshot.dump());
    return obs;
}

CompareResult CognitiveOperators::compare(
    const Observation& baseline_or_surface,
    const Observation& native_or_current) {
    CompareResult res;

    // 1. Delayed settlement detection
    if (native_or_current.settlement_state == "pending" ||
        baseline_or_surface.settlement_state != native_or_current.settlement_state) {
        if (native_or_current.settlement_state == "pending") {
            res.delayed_settlement = true;
            res.requires_deliberation = true;
            res.discrepancies.push_back(CompareDiscrepancy{
                "delayed_settlement",
                "settlement_state",
                "native state is pending settlement; do not treat pre-settlement state as final",
                true,
            });
        }
    }

    // 2. False visual equivalence: identical surface label, different underlying permission/effect/state
    if (!baseline_or_surface.surface_label.empty() &&
        baseline_or_surface.surface_label == native_or_current.surface_label) {
        if (baseline_or_surface.permission_scope != native_or_current.permission_scope ||
            baseline_or_surface.effect_kind != native_or_current.effect_kind) {
            res.false_visual_equivalence = true;
            res.requires_deliberation = true;
            res.discrepancies.push_back(CompareDiscrepancy{
                "false_visual_equivalence",
                "permission_scope/effect_kind",
                "identical surface_label '" + native_or_current.surface_label +
                    "' masks different underlying permission_scope or effect_kind",
                true,
            });
        }
    }

    // 3. Revision / version drift & hidden state drift
    if (!baseline_or_surface.provenance.revision.empty() &&
        !native_or_current.provenance.revision.empty() &&
        baseline_or_surface.provenance.revision != native_or_current.provenance.revision) {
        res.hidden_state_drift = true;
        res.discrepancies.push_back(CompareDiscrepancy{
            "version_drift",
            "provenance.revision",
            "revision changed from " + baseline_or_surface.provenance.revision +
                " to " + native_or_current.provenance.revision,
            false,
        });
    }

    // 4. Field-level comparison (detect hidden nuisance / disturbance / silent mutation)
    for (const auto& [k, v] : native_or_current.fields) {
        const auto it = baseline_or_surface.fields.find(k);
        if (it == baseline_or_surface.fields.end()) {
            // Surface views omit hidden native fields; flag if nuisance/disturbance or critical state
            if (k.find("disturbance") != std::string::npos ||
                k.find("nuisance") != std::string::npos ||
                k.find("fault") != std::string::npos) {
                res.external_disturbance = true;
                res.requires_deliberation = true;
                res.discrepancies.push_back(CompareDiscrepancy{
                    "external_disturbance",
                    k,
                    "hidden native disturbance field absent from baseline/surface view",
                    true,
                });
            } else if (baseline_or_surface.view_kind == "surface" &&
                       native_or_current.view_kind == "native") {
                res.hidden_state_drift = true;
                res.discrepancies.push_back(CompareDiscrepancy{
                    "hidden_native_field",
                    k,
                    "native state exposes field omitted from surface projection",
                    false,
                });
            }
            continue;
        }
        if (!typed_values_equal(it->second, v)) {
            if (k.find("disturbance") != std::string::npos ||
                k.find("nuisance") != std::string::npos) {
                res.external_disturbance = true;
                res.requires_deliberation = true;
            } else {
                res.hidden_state_drift = true;
            }
            res.discrepancies.push_back(CompareDiscrepancy{
                "field_mismatch",
                k,
                "field value or unit differs between compared observations",
                true,
            });
        }
    }

    if (res.false_visual_equivalence || res.external_disturbance || res.delayed_settlement ||
        !res.discrepancies.empty()) {
        res.equivalent = false;
    }

    if (res.equivalent) {
        res.summary = "observations are equivalent";
    } else {
        std::ostringstream oss;
        oss << "detected " << res.discrepancies.size() << " discrepancy(ies)";
        if (res.false_visual_equivalence) oss << " [false_visual_equivalence]";
        if (res.external_disturbance) oss << " [external_disturbance]";
        if (res.delayed_settlement) oss << " [delayed_settlement]";
        if (res.hidden_state_drift) oss << " [hidden_state_drift]";
        res.summary = oss.str();
    }
    return res;
}

AuthorityDecision CognitiveOperators::authorize(const AuthorityRequest& req) {
    AuthorityDecision decision;
    decision.budget_outcome = req.budget_outcome;
    decision.evidence_kind = req.evidence_kind;

    // 1. Prediction NEVER grants authority.
    if (req.evidence_kind == EvidenceKind::PREDICTION) {
        decision.allowed = false;
        decision.reason_code = "prediction_cannot_grant_authority";
        decision.detail = "EvidenceKind::PREDICTION is strictly non-authoritative";
        return decision;
    }

    // 2. Fail-closed budget gate: UNKNOWN and DENY are never allowed.
    if (!is_allowed(req.budget_outcome)) {
        decision.allowed = false;
        decision.reason_code = (req.budget_outcome == BudgetOutcome::UNKNOWN)
                                   ? "budget_unknown_fail_closed"
                                   : "budget_denied";
        decision.detail = std::string("BudgetOutcome::") + to_string(req.budget_outcome) +
                          " is not BudgetOutcome::ALLOW";
        return decision;
    }

    // 3. Verified-effect requirement check.
    if (req.requires_verified_effect &&
        req.evidence_kind != EvidenceKind::VERIFIED_EFFECT &&
        !req.has_human_or_policy_grant) {
        decision.allowed = false;
        decision.reason_code = "verified_effect_required";
        decision.detail = "action requires VERIFIED_EFFECT or explicit policy grant";
        return decision;
    }

    decision.allowed = true;
    decision.reason_code = "authorized";
    decision.detail = "BudgetOutcome::ALLOW with non-predictive evidence";
    return decision;
}

ComputeResult CognitiveOperators::compute(const ComputeRequest& req) {
    ComputeResult res;
    if (req.op == ComputeOp::SHA256) {
        res.ok = true;
        res.sha256_hex = Sha256::hash_hex(req.text_input);
        res.value = TypedValue{res.sha256_hex, "hex_sha256", 64};
        res.detail = "sha256 computed";
        return res;
    }

    if (req.operands.empty()) {
        res.ok = false;
        res.error_code = "empty_operands";
        res.detail = "compute requires at least one operand";
        return res;
    }

    const std::string& expected_unit = req.operands.front().unit;
    for (std::size_t i = 0; i < req.operands.size(); ++i) {
        if (!req.operands[i].is_numeric()) {
            res.ok = false;
            res.error_code = "non_numeric_operand";
            res.detail = "arithmetic compute requires numeric operands";
            return res;
        }
        if (req.op != ComputeOp::MUL && req.operands[i].unit != expected_unit) {
            res.ok = false;
            res.error_code = "unit_mismatch";
            res.detail = "unit mismatch: expected '" + expected_unit + "' but got '" +
                         req.operands[i].unit + "'";
            return res;
        }
    }

    double out = 0.0;
    std::string out_unit = expected_unit;
    switch (req.op) {
        case ComputeOp::ADD: {
            for (const auto& op : req.operands) out += op.as_double();
            break;
        }
        case ComputeOp::SUB: {
            out = req.operands[0].as_double();
            for (std::size_t i = 1; i < req.operands.size(); ++i) out -= req.operands[i].as_double();
            break;
        }
        case ComputeOp::MUL: {
            out = 1.0;
            for (const auto& op : req.operands) out *= op.as_double();
            if (req.operands.size() == 2 && req.operands[0].unit != req.operands[1].unit) {
                out_unit = req.operands[0].unit + "*" + req.operands[1].unit;
            }
            break;
        }
        case ComputeOp::MEAN: {
            double sum = 0.0;
            for (const auto& op : req.operands) sum += op.as_double();
            out = sum / static_cast<double>(req.operands.size());
            break;
        }
        case ComputeOp::DELTA: {
            if (req.operands.size() != 2) {
                res.ok = false;
                res.error_code = "delta_requires_two_operands";
                res.detail = "delta requires exactly 2 operands";
                return res;
            }
            out = req.operands[1].as_double() - req.operands[0].as_double();
            break;
        }
        case ComputeOp::SHA256:
            break;
    }

    res.ok = true;
    res.value = TypedValue{out, out_unit, 6};
    res.sha256_hex = Sha256::hash_hex(typed_value_to_json(res.value).dump());
    res.detail = "ok";
    return res;
}

VerifyResult CognitiveOperators::verify(const VerifyRequest& req) {
    VerifyResult res;
    res.receipt_sha256 = req.post_action_observation.provenance.content_sha256;

    if (req.post_action_observation.settlement_state == "failed") {
        res.verified = false;
        res.status = "failed";
        res.mismatches.push_back("post_action_observation reported settlement_state=failed");
        return res;
    }

    if (req.post_action_observation.settlement_state == "pending" && !req.allow_pending) {
        res.verified = false;
        res.pending = true;
        res.status = "pending";
        res.mismatches.push_back("post_action_observation is still pending settlement");
        return res;
    }

    for (const auto& [k, expected_val] : req.expected_effects) {
        const auto it = req.post_action_observation.fields.find(k);
        if (it == req.post_action_observation.fields.end()) {
            res.mismatches.push_back("missing expected field: " + k);
            continue;
        }
        if (!typed_values_equal(expected_val, it->second)) {
            res.mismatches.push_back("field mismatch on: " + k);
        }
    }

    if (res.mismatches.empty()) {
        res.verified = true;
        res.status = "verified";
    } else {
        res.verified = false;
        res.status = "mismatch";
    }
    return res;
}

}  // namespace adi
