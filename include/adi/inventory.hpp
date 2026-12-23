#pragma once
#include "adi/ptah.hpp"
#include "adi/thread_batch.hpp"
#include "adi/sha256.hpp"

namespace adi::ptah {
using Versions = std::map<std::string,std::uint64_t>;
struct Inventory {
    std::string authority;
    Coverage records;
    Versions dependencies;
};
struct InventoryPolicy {
    std::set<std::string> authorities;
    Coverage anchor;
    Versions dependencies;
};

// Conservative starting policy. The host can choose a lower cap or a fixed count.
inline unsigned inventory_workers(const Records& raw, unsigned cap=parallel::max_workers) {
    if (!cap || cap>parallel::max_workers) throw std::invalid_argument("worker cap");
    constexpr std::size_t grain=256*1024;
    std::size_t bytes=0;
    for (const auto& item:raw) {
        bytes+=std::min(item.second.size(),grain*cap-bytes);
        if(bytes>=grain*cap) break;
    }
    auto available=std::max(1u,std::thread::hardware_concurrency());
    return static_cast<unsigned>(std::max<std::size_t>(1,
        std::min<std::size_t>({cap,available,raw.size(),bytes/grain})));
}

// Hash the submitted bytes, never a caller's assertion about their digest.
inline Records hash_records(const Records& raw, unsigned workers) {
    return parallel::ordered_thread_map<Records::value_type>(raw, [](const auto& item) {
        return std::make_pair(item.first, Sha256::hash_hex(item.second));
    }, workers);
}

// Host pins authority identities, snapshot contents and monotonic dependency versions.
// A verified result here establishes coverage only, never truth or permission.
inline Finding assess(const InventoryPolicy& policy, const std::vector<Inventory>& views,
                      const Records& digests, unsigned workers=1) {
    auto stop=[](std::string reason){return Finding{Verdict::deferred,reason,{}};};
    if (policy.authorities.size()<2 || policy.authorities.size()>32 ||
        views.size()!=policy.authorities.size()) return stop("missing_authority");
    if (policy.dependencies.empty()) return stop("unknown_dependencies");
    std::set<std::string> seen;
    for (const auto& v:views) {
        if (v.authority.empty() || !policy.authorities.contains(v.authority) ||
            !seen.insert(v.authority).second) return stop("authority_mismatch");
        if (!v.records.epoch) return stop("authority_unavailable");
        if (v.dependencies!=policy.dependencies) return stop("dependency_changed");
    }
    const auto anchor=check_coverage(policy.anchor,policy.anchor.epoch,digests);
    if (anchor.verdict!=Verdict::verified) return anchor;
    auto findings=parallel::ordered_thread_map<Inventory>(views,[&](const Inventory& v){
        return check_coverage(v.records,policy.anchor.epoch,digests);
    },workers);
    for (const auto& f:findings)
        if (f.verdict!=Verdict::verified) return stop("authority_"+f.reason);
    Sha256 receipt;
    auto add=[&](const std::string& x){receipt.update(std::to_string(x.size())+"#"+x);};
    add("ptah-16/v1"); add(anchor.receipt); add(std::to_string(seen.size()));
    for(const auto& a:seen) add(a);
    for(const auto& [key,version]:policy.dependencies) {
        if(key.empty() || !version) return stop("unknown_dependencies");
        add(key); add(std::to_string(version));
    }
    return {Verdict::verified,"inventory_agreement",receipt.hex_digest()};
}

// The caller owns immutable inputs. Read must return a fresh snapshot on each call.
// Compute is pure: its output stays private until revalidation succeeds.
template<class Read, class Compute>
[[nodiscard]] Finding checked_evaluation(const InventoryPolicy& policy, const Records& raw,
                                          unsigned workers, Read read, Compute compute) {
    const auto digests=hash_records(raw,workers);
    auto before=assess(policy,read(),digests,workers);
    if(before.verdict!=Verdict::verified) return before;
    auto candidate=compute(before.receipt);
    auto after=assess(policy,read(),digests,workers);
    if(after.verdict!=Verdict::verified) return after;
    if(before.receipt!=after.receipt) return {Verdict::deferred,"inventory_changed",{}};
    if(candidate.verdict==Verdict::deferred) return {Verdict::deferred,candidate.reason,{}};
    if(candidate.receipt.empty()) return {Verdict::deferred,"missing_candidate_receipt",{}};
    candidate.receipt=Sha256::hash_hex("ptah-16/result/"+before.receipt+
        std::to_string(static_cast<int>(candidate.verdict))+"/"+candidate.receipt);
    return candidate;
}
} // namespace adi::ptah
