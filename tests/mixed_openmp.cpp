#include "adi/parallel.hpp"

#include <stdexcept>
#include <vector>

struct Twice {
    int operator()(int value) const { return value * 2; }
};

#ifdef _OPENMP
extern bool disabled_path();
int main() {
    auto (*volatile available)() noexcept = &adi::parallel::openmp_available;
    if (!available() || !disabled_path()) return 1;
    const std::vector<int> inputs{2,3,4,5};
    const auto result = adi::parallel::ordered_map<int>(
        inputs, Twice{}, 2, adi::parallel::Backend::openmp);
    return result == std::vector<int>{4,6,8,10} ? 0 : 2;
}
#else
bool disabled_path() {
    auto (*volatile available)() noexcept = &adi::parallel::openmp_available;
    if (available()) return false;
    const std::vector<int> inputs{2,3,4,5};
    try {
        (void)adi::parallel::ordered_map<int>(
            inputs, Twice{}, 2, adi::parallel::Backend::openmp);
    } catch (const std::invalid_argument&) { return true; }
    return false;
}
#endif
