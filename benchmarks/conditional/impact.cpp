// Feed versioned runtime observations through the native Ptah graph.
// A known absence is itself evidence. An unobserved key remains a gap.
#include "adi/trace.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
bool valid(const std::string &s) {
    return s == "absent" || (s.size() == 65 && s.front() == 'v' &&
        s.find_first_not_of("0123456789abcdef", 1) == std::string::npos);
}
}

int main() try {
    using namespace adi::ptah;
    unsigned index = 0, size = 0;
    while (std::cin >> std::ws && !std::cin.eof()) {
        if (!(std::cin >> size) || !size || size > 4096)
            throw std::invalid_argument("invalid observation count");
        Documents before, after;
        std::vector<Fact> facts;
        for (unsigned i = 0; i < size; ++i) {
            std::string key, kind, a, b;
            if (!(std::cin >> key >> kind >> a >> b) || !valid(a) || !valid(b) ||
                kind.size() != 1 || kind.find_first_of("RMUELX") == std::string::npos ||
                before.contains(key))
                throw std::invalid_argument("invalid or duplicate observation");
            if (((kind == "M" || kind == "U") && a != "absent") ||
                ((kind == "R" || kind == "E") && a == "absent"))
                throw std::invalid_argument("inconsistent prior state");
            before.emplace(key, Document{a});
            after.emplace(key, Document{b});
            if (kind != "X")
                facts.push_back({key, key, {}, {}, {kind == "R" ? "direct" : "probe"}});
        }
        if (facts.empty()) {
            // No monitored call in this invocation. Withhold selective authority.
            std::cout << index++ << " 0 0 1 0\n";
            continue;
        }
        auto impact = trace_changes(before, after, facts);
        std::cout << index++ << ' ' << impact.rerun.contains("direct") << ' '
                  << impact.rerun.contains("probe") << ' ' << (!impact.unmapped.empty() || !impact.uncovered.empty())
                  << ' ' << impact.invalidated.size() << '\n';
    }
    return index && std::cin.eof() && std::cout.flush() ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
