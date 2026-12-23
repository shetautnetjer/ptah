#pragma once

#include <algorithm>
#include <cstddef>
#include <exception>
#include <span>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

namespace adi::parallel {
inline constexpr unsigned max_workers = 32;

namespace detail {
// Common ordered worker core. Executor must finish all callbacks before return.
// This header has no OpenMP-dependent definitions.
template<class T, class F, class Execute>
[[nodiscard]] auto ordered_batch(std::span<const T> input, const F& evaluate,
                                 unsigned workers, const Execute& execute) {
    using R = std::remove_cvref_t<decltype(evaluate(input[0]))>;
    static_assert(!std::is_same_v<R, bool> && !std::is_void_v<R>,
                  "use a byte or result struct");
    if (!workers || workers > max_workers) throw std::invalid_argument("worker bound");
    std::vector<R> out(input.size());
    if (input.empty()) return out;
    const auto count = static_cast<unsigned>(std::min<std::size_t>(workers, input.size()));
    if (count == 1) {
        for (std::size_t i=0; i<input.size(); ++i) out[i] = evaluate(input[i]);
        return out;
    }
    std::vector<std::exception_ptr> errors(count);
    const auto chunk = input.size()/count;
    const auto remainder = input.size()%count;
    auto work = [&](unsigned worker) noexcept {
        const auto begin = chunk*worker + std::min<std::size_t>(remainder, worker);
        const auto end = begin + chunk + (worker < remainder ? 1u : 0u);
        try {
            for (auto i=begin; i<end; ++i) out[i] = evaluate(input[i]);
        } catch (...) { errors[worker] = std::current_exception(); }
    };
    execute(work, count);
    for (const auto& error : errors) if (error) std::rethrow_exception(error);
    return out;
}
} // namespace detail

// Portable bounded worker batch. No OpenMP compile-flag dependence.
template<class T, class F>
[[nodiscard]] auto ordered_thread_map(std::span<const T> input, const F& evaluate,
                                      unsigned workers) {
    return detail::ordered_batch(input, evaluate, workers, [](const auto& work, unsigned count) {
        std::vector<std::jthread> threads;
        threads.reserve(count);
        for (unsigned i=0; i<count; ++i) threads.emplace_back(work, i);
    });
}
} // namespace adi::parallel
