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

enum class Backend { serial, threads, openmp };
inline constexpr unsigned max_workers = 32;

[[nodiscard]] inline constexpr bool openmp_available() noexcept {
#ifdef _OPENMP
    return true;
#else
    return false;
#endif
}

// Experimental ordered batch primitive. Callbacks must be thread-safe, read-only
// and independent; this is not a dependency scheduler, proof or authority gate.
// No output is returned if any callback or worker creation throws. Each task's
// output has a separate element, never a bit-packed vector<bool>.
template<class T, class F>
[[nodiscard]] auto ordered_map(std::span<const T> input, const F& evaluate,
                               unsigned workers, Backend backend = Backend::threads) {
    using R = std::remove_cvref_t<decltype(evaluate(input[0]))>;
    static_assert(!std::is_same_v<R, bool> && !std::is_void_v<R>,
                  "use a byte or result struct");
    if (workers == 0 || workers > max_workers) throw std::invalid_argument("worker bound");
    if (backend != Backend::serial && backend != Backend::threads && backend != Backend::openmp)
        throw std::invalid_argument("unsupported backend");
    if (backend == Backend::openmp && !openmp_available())
        throw std::invalid_argument("OpenMP not enabled");
    std::vector<R> out(input.size());
    if (input.empty()) return out;
    const auto count = static_cast<unsigned>(std::min<std::size_t>(workers, input.size()));
    if (backend == Backend::serial || count == 1) {
        for (std::size_t i=0; i<input.size(); ++i) out[i] = evaluate(input[i]);
        return out;
    }
    std::vector<std::exception_ptr> errors(count);
    const auto chunk = input.size()/count;
    const auto remainder = input.size()%count;
    auto work = [&](unsigned worker) noexcept {
        // Balanced contiguous ranges without multiplying input.size() by worker.
        const auto begin = chunk*worker + std::min<std::size_t>(remainder, worker);
        const auto end = begin + chunk + (worker < remainder ? 1u : 0u);
        try {
            for (auto i=begin; i<end; ++i) out[i] = evaluate(input[i]);
        } catch (...) { errors[worker] = std::current_exception(); }
    };
    if (backend == Backend::threads) {
        // Destruction joins even if a later worker cannot be created.
        std::vector<std::jthread> threads;
        threads.reserve(count);
        for (unsigned i=0; i<count; ++i) threads.emplace_back(work, i);
    } else {
#ifdef _OPENMP
#pragma omp parallel for schedule(static) num_threads(count)
        for (int i=0; i<static_cast<int>(count); ++i) work(static_cast<unsigned>(i));
#endif
    }
    for (const auto& error : errors) if (error) std::rethrow_exception(error);
    return out;
}

} // namespace adi::parallel
