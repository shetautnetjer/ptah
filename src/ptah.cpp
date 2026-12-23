#include "adi/ptah.hpp"
#include "adi/sha256.hpp"

#include <bit>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace adi::ptah {
namespace {

bool valid(const TypedValue& v) {
    const auto* fp = std::get_if<double>(&v.data);
    return !v.unit.empty() && (!fp || std::isfinite(*fp));
}

// Length-prefix all values. Preserve integer and floating point types and exact bits.
struct Witness {
    Sha256 hash;
    void add(const std::string& s) {
        hash.update(std::to_string(s.size()) + "#");
        hash.update(s);
    }
    void add(const TypedValue& value) {
        add(std::to_string(value.data.index()));
        add(value.unit);
        add(std::to_string(value.precision));
        if (auto s = std::get_if<std::string>(&value.data)) add(*s);
        else if (auto i = std::get_if<std::int64_t>(&value.data)) add(std::to_string(*i));
        else if (auto d = std::get_if<double>(&value.data)) add(std::to_string(std::bit_cast<std::uint64_t>(*d)));
        else add(std::get<bool>(value.data) ? "1" : "0");
    }
};

Finding defer(const std::string& reason) {
    return {Verdict::deferred, reason, {}};
}

Finding inspect(const Claim& claim, const Head& head, const Report& prior,
                const std::vector<Observation>& observations) {
    if (!head.revision) return defer("unknown_head");
    Witness witness;
    witness.add("ptah-01/v1");
    witness.add(claim.id);
    witness.add(claim.key.subject);
    witness.add(claim.key.scope);
    witness.add(claim.key.source);
    witness.add(claim.field);
    witness.add(claim.expected);
    witness.add(std::to_string(head.revision));
    witness.add(std::to_string(head.run.value));
    witness.add(std::to_string(head.attempt.value));
    witness.add(std::to_string(head.epoch.value));
    for (const auto& id : claim.requires_verified) {
        const auto& dep = prior.at(id);
        if (dep.verdict != Verdict::verified) return defer("unverified_dependency");
        witness.add(id);
        witness.add(dep.receipt);
    }
    const TypedValue* seen = nullptr;
    std::string identity;
    for (const auto& o : observations) {
        const auto& p = o.provenance;
        if (o.subject_id != claim.key.subject || o.permission_scope != claim.key.scope ||
            p.source != claim.key.source || o.run_generation != head.run ||
            o.attempt_generation != head.attempt || o.epoch != head.epoch) continue;
        if (o.evidence_kind != EvidenceKind::DIRECT_OBSERVATION &&
            o.evidence_kind != EvidenceKind::VERIFIED_EFFECT) continue;
        std::uint64_t rev{};
        const auto& s = p.revision;
        auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), rev);
        if (ec != std::errc{} || end != s.data() + s.size() || !rev || s.front() == '0')
            return defer("invalid_revision");
        if (rev < head.revision) continue;
        if (rev > head.revision) return defer("head_outdated");
        if (o.settlement_state != "settled" || o.uncertainty.abstained) return defer("unsettled");
        auto it = o.fields.find(claim.field);
        if (it == o.fields.end()) return defer("missing_field");
        const auto& v = it->second;
        if (!valid(v) || v.data.index() != claim.expected.data.index() ||
            v.unit != claim.expected.unit || v.precision != claim.expected.precision)
            return defer("schema_mismatch");
        Witness proof;
        proof.add(to_string(o.evidence_kind));
        proof.add(p.content_sha256);
        proof.add(v);
        auto digest = proof.hash.hex_digest();
        if (seen && identity != digest) return defer("conflict");
        seen = &v;
        identity = digest;
    }
    if (!seen) return defer("missing_evidence");
    witness.add(identity);
    const bool match = *seen == claim.expected;
    return {match ? Verdict::verified : Verdict::refuted,
            match ? "match" : "counterexample", witness.hash.hex_digest()};
}

}  // namespace

Finding check_coverage(const Coverage& authority, std::uint64_t current,
                       const Records& records) {
    if (!current || !authority.epoch || authority.members.empty())
        return defer("unknown_coverage");
    if (authority.epoch != current) return defer("stale_inventory");
    std::set<std::string> seen;
    for (const auto& [id, digest] : records) {
        if (id.empty() || !seen.insert(id).second) return defer("duplicate_record");
        auto it = authority.members.find(id);
        if (it == authority.members.end()) return defer("unexpected_record");
        if (digest.size() != 64 || digest.find_first_not_of("0123456789abcdef") != std::string::npos ||
            digest != it->second) return defer("record_mismatch");
    }
    if (seen.size() != authority.members.size()) return defer("incomplete_inventory");
    Witness receipt;
    receipt.add("ptah-15/coverage/v1");
    receipt.add(std::to_string(current));
    for (const auto& [id, digest] : authority.members) {
        receipt.add(id);
        receipt.add(digest);
    }
    return {Verdict::verified, "complete_inventory", receipt.hash.hex_digest()};
}

Report verify(const std::vector<Claim>& claims, const Heads& heads,
              const std::vector<Observation>& observations) {
    Report result;
    for (const auto& c : claims) {
        if (c.id.empty() || result.contains(c.id) || c.key.subject.empty() ||
            c.key.source.empty() || c.key.scope.empty() || c.field.empty() || !valid(c.expected))
            throw std::invalid_argument("malformed or duplicate claim");
        std::set<std::string> required;
        for (const auto& id : c.requires_verified) {
            if (!result.contains(id) || !required.insert(id).second)
                throw std::invalid_argument("missing, forward or duplicate dependency");
        }
        auto it = heads.find(c.key);
        result.emplace(c.id, it == heads.end() ? defer("unknown_head")
                                               : inspect(c, it->second, result, observations));
    }
    return result;
}

std::set<std::string> invalidated(const Report& before, const Report& after) {
    std::set<std::string> stale;
    for (const auto& [id, old] : before) {
        auto it = after.find(id);
        if (!old.receipt.empty() && (it == after.end() || old.receipt != it->second.receipt))
            stale.insert(id);
    }
    return stale;
}

}  // namespace adi::ptah
