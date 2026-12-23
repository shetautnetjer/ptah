#include "adi/thread_batch.hpp"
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

VerificationPlan::VerificationPlan(std::vector<Claim> claims):claims_(std::move(claims)) {
    // Reuse the reference graph validator. Empty heads cannot release a claim.
    (void)verify(claims_, {}, {});
    std::map<std::string,std::size_t> depth;
    for (std::size_t i=0; i<claims_.size(); ++i) {
        const Claim& c=claims_[i];
        std::size_t level=0;
        for(const auto& dep:c.requires_verified) level=std::max(level,depth.at(dep)+1);
        depth.emplace(c.id,level);
        if(levels_.size()<=level) levels_.resize(level+1);
        levels_[level].push_back(i);
    }
}

namespace {
// Conservative cache key for every input consumed by inspect. Observation
// order matters for the first deferral reason. Preserve exact typed bits.
std::string fingerprint(const Head* head,const std::vector<Observation>& group) {
    if(!head) return "unknown_head";
    Witness w;
    w.add("ptah-17/v1");
    w.add(std::to_string(head->revision));
    w.add(std::to_string(head->run.value));
    w.add(std::to_string(head->attempt.value));
    w.add(std::to_string(head->epoch.value));
    for(const auto& o:group) {
        w.add(std::to_string(o.run_generation.value));
        w.add(std::to_string(o.attempt_generation.value));
        w.add(std::to_string(o.epoch.value));
        w.add(std::to_string(static_cast<int>(o.evidence_kind)));
        w.add(o.provenance.revision);
        w.add(o.provenance.content_sha256);
        w.add(o.settlement_state);
        w.add(o.uncertainty.abstained?"1":"0");
        w.add(std::to_string(o.fields.size()));
        for(const auto& [field,value]:o.fields) { w.add(field); w.add(value); }
    }
    return w.hash.hex_digest();
}
}

Update VerificationPlan::refresh(const Heads& heads,const std::vector<Observation>& observations,
                                 unsigned workers) {
    if(!workers || workers>parallel::max_workers) throw std::invalid_argument("worker bound");
    std::map<Key,std::vector<Observation>> groups;
    for(const auto& c:claims_) groups.try_emplace(c.key);
    for(const auto& o:observations) {
        auto it=groups.find({o.subject_id,o.permission_scope,o.provenance.source});
        if(it!=groups.end()) it->second.push_back(o);
    }
    const auto& evidence=groups;
    std::map<Key,std::string> fresh;
    std::set<Key> changed;
    for(const auto& [k,group]:evidence) {
        auto h=heads.find(k);
        auto digest=fingerprint(h==heads.end()?nullptr:&h->second,group);
        auto old=fingerprints_.find(k);
        if(old==fingerprints_.end() || old->second!=digest) changed.insert(k);
        fresh.emplace(k,std::move(digest));
    }
    Update next;
    for(const auto& level:levels_) {
        std::vector<std::size_t> dirty;
        for(auto i:level) {
            const auto& c=claims_[i];
            if(changed.contains(c.key) || !previous_.contains(c.id) ||
               std::any_of(c.requires_verified.begin(),c.requires_verified.end(),
                           [&](const auto& id){return next.evaluated.contains(id);})) {
                dirty.push_back(i);
                next.evaluated.insert(c.id);
            } else next.report.emplace(c.id,previous_.at(c.id));
        }
        if(dirty.empty()) continue;
        auto values=parallel::ordered_thread_map<std::size_t>(dirty,[&](std::size_t i){
            const auto& c=claims_[i];
            auto h=heads.find(c.key);
            return h==heads.end()?defer("unknown_head")
                :inspect(c,h->second,next.report,evidence.at(c.key));
        },workers);
        for(std::size_t j=0;j<dirty.size();++j)
            next.report.emplace(claims_[dirty[j]].id,std::move(values[j]));
    }
    next.invalidated=invalidated(previous_,next.report);
    auto committed=next.report;
    previous_.swap(committed);
    fingerprints_.swap(fresh);
    return next;
}

}  // namespace adi::ptah
