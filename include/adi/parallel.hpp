#pragma once

#include "adi/thread_batch.hpp"

namespace adi::parallel {

enum class Backend { serial, threads, openmp };

// The legacy OpenMP entry points are per-translation-unit facilities.
// Keep internal linkage: independent translation units may select different
// backends, but never use these in shared external inline definitions with
// mixed flags. The compiled core and SDK use thread_batch.hpp instead.
[[nodiscard]] static inline constexpr bool openmp_available() noexcept {
#ifdef _OPENMP
    return true;
#else
    return false;
#endif
}

// Experimental ordered batch primitive. Callbacks must be thread-safe, read-only
// and independent; this is not a dependency scheduler, proof or authority gate.
// No output is returned if any callback or worker creation throws.
template<class T, class F>
[[nodiscard]] static auto ordered_map(std::span<const T> input, const F& evaluate,
                               unsigned workers, Backend backend = Backend::threads) {
    if (!workers || workers > max_workers) throw std::invalid_argument("worker bound");
    if (backend == Backend::serial) return ordered_thread_map(input, evaluate, 1);
    if (backend == Backend::threads) return ordered_thread_map(input, evaluate, workers);
    if (backend != Backend::openmp) throw std::invalid_argument("unsupported backend");
    if (!openmp_available()) throw std::invalid_argument("OpenMP not enabled");
    return detail::ordered_batch(input, evaluate, workers, [](const auto& work, unsigned count) {
#ifdef _OPENMP
#pragma omp parallel for schedule(static) num_threads(count)
        for (int i=0; i<static_cast<int>(count); ++i) work(static_cast<unsigned>(i));
#else
        (void)work;
        (void)count;
#endif
    });
}
} // namespace adi::parallel
