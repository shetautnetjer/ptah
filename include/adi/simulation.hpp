#pragma once
#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>
namespace adi::ptah {
// Explore all interleavings preserving each actor's program order.
// Replay must initialize its own state. Return false to stop on a witness.
template<class Replay>
bool simulate(const std::vector<unsigned>& counts, std::size_t budget, Replay replay) {
    std::vector<unsigned> steps;
    for (std::size_t i=0;i<counts.size();++i) {
        if(counts.size()>64 || counts[i]>256-steps.size()) throw std::length_error("simulation bounds");
        steps.insert(steps.end(),counts[i],static_cast<unsigned>(i));
    }
    do {
        if(!budget) throw std::length_error("incomplete exploration");
        --budget;
        if(!replay(static_cast<const std::vector<unsigned>&>(steps))) return false;
    } while(std::next_permutation(steps.begin(),steps.end()));
    return true;
}
}
