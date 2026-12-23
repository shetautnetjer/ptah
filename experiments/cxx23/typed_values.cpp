#include <array>
#include <cstdint>
#include <expected>
#include <limits>
#include <mdspan>
#include <stdexcept>

enum class Fault { overflow, out_of_bounds };
using I = std::int64_t;
std::expected<I, Fault> checked_add(I a, I b) {
    if ((b > 0 && a > std::numeric_limits<I>::max() - b) ||
        (b < 0 && a < std::numeric_limits<I>::min() - b))
        return std::unexpected(Fault::overflow);
    return a+b;
}

template<class View>
std::expected<I, Fault> checked_cell(View view, std::size_t r, std::size_t c) {
    if (r >= view.extent(0) || c >= view.extent(1))
        return std::unexpected(Fault::out_of_bounds);
    return view[r,c];
}

int main() {
    const auto good = checked_add(9, 9);
    const auto overflow = checked_add(std::numeric_limits<I>::max(), 1);
    const auto underflow = checked_add(std::numeric_limits<I>::min(), -1);
    if (!good || *good != 18 || overflow || overflow.error()!=Fault::overflow ||
        underflow || underflow.error()!=Fault::overflow) return 1;
    std::array<I,6> values{1,2,3,4,5,6};
    std::mdspan<I, std::dextents<std::size_t,2>> view(values.data(),2,3);
    const auto cell = checked_cell(view,1,2);
    const auto bad = checked_cell(view,2,0);
    if(!cell || *cell!=6 || bad || bad.error()!=Fault::out_of_bounds) return 2;
    return 0;
}
