#pragma once
#include "adi/checkpoint.hpp"

namespace adi::ptah {
// An advisory shortlist decision over a host-pinned inventory. No execution authority.
// Retention receipts stay scoped to individual observations, never to a proposed action.
enum class ChoiceStatus { incomplete, ambiguous, no_match, unique };
struct ReplayChoice {
    ChoiceStatus status{ChoiceStatus::incomplete};
    std::string candidate;
};

[[nodiscard]] inline ReplayChoice choose_replay(
    const Checkpoint& baseline, const std::set<std::string>& required,
    const std::map<std::string,Checkpoint>& options, std::uint64_t epoch) {
    if(required.size()<2 || required.size()!=options.size() || required.contains("")) return {};
    auto ids=[](const Checkpoint& item) {
        std::set<std::string> keys;
        for(const auto& [key,value]:item.records) {
            if(key.empty() || value.empty() || !keys.insert(key).second)
                return std::set<std::string>{};
        }
        return keys;
    };
    auto keys=ids(baseline);
    if(keys.empty() || baseline.registry.empty() || !baseline.epoch || baseline.epoch>=epoch)
        return {};
    std::size_t matches=0;
    std::string candidate;
    for(const auto& name:required) {
        auto it=options.find(name);
        if(it==options.end())return {};
        const auto& observation=it->second;
        if(observation.registry!=baseline.registry || observation.epoch!=epoch ||
           ids(observation)!=keys) return {};
        auto finding=check_retention(baseline,observation,epoch);
        if(finding.verdict==Verdict::deferred) return {};
        if(finding.verdict==Verdict::verified) {
            ++matches;
            candidate=name;
        }
    }
    if(matches>1) return {ChoiceStatus::ambiguous,{}};
    if(!matches) return {ChoiceStatus::no_match,{}};
    return {ChoiceStatus::unique,candidate};
}
} // namespace adi::ptah
