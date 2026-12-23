# Experimental multicore batch library

PTAH-10 proposes `Ptah::parallel`, a header-only C++20 ordered batch primitive. It requires only standard C++ threads by default. An independent job can run the existing `adi::ptah::verify` (dependency order stays within that job), a checked operation graph, or another pure evaluator. It is neither a proof engine nor a parallel dependency scheduler.

```cmake
find_package(Ptah REQUIRED)
target_link_libraries(my_agent PRIVATE Ptah::core Ptah::parallel)
```

```cpp
#include "adi/parallel.hpp"
#include <vector>
std::vector<int> samples{1, 2, 3};
auto results = adi::parallel::ordered_map<int>(
    samples, [](int x) { return x * 2; }, 2,
    adi::parallel::Backend::threads);
```

Use immutable independent inputs and a thread-safe const callable. The results have input order and are private until all workers finish. Empty and small batches are handled. Worker counts must be 1 through 32; explicit unsupported backends reject. Callback/result-assignment exceptions and standard-thread creation exceptions propagate without returning partial results. An OpenMP runtime resource failure may terminate instead of throwing; this API cannot recover from runtime termination. The result type must be default-constructible and assignable and must not introduce shared mutation. This does not undo effects; callbacks must not perform external effects. No automatic thread selection, shared mutable graph/evidence, cross-snapshot cache, effect authority, arbitrary C++ memory safety, or persistent pool is provided.

OpenMP is optional, explicit and compiled in by the consumer. Link `OpenMP::OpenMP_CXX` and use `Backend::openmp` from a translation unit compiled with OpenMP. The legacy entry points have per-translation-unit internal linkage; use the macro-neutral thread batch for shared external inline definitions rather than mixing flags in those definitions. `openmp_available()` reports whether the compilation enables it, not whether all requested workers are available. The no-OpenMP target rejects it rather than silently selecting another backend. Use serial mode for tiny jobs or when worker resources are constrained.

## Local evidence

On a 16-core/32-thread AMD Ryzen 9 9950X3D, compute batches using the separately qualified PTAH-09 synthetic checked graph (3 depths × 2 input mixes × 3 sizes) compared serial, standard threads and OpenMP with explicit 2/4/8/16/32 workers. All 18 workloads and 11 backend/count arms matched the independent Python data, five measured repetitions after warm-up, randomized order, including allocation/join but excluding fixture loading and comparison. Depth 48, clean 131,072: serial 31.5466 ms; OpenMP 32 workers 1.62782 ms (~19.38×). Depth 2 mixed 128: serial best. Workload and machine specific, no general speed claim.

The self-contained `benchmarks/ptah_parallel.cpp` exercises actual original Ptah independent snapshot jobs (two dependent claims per job, including stale/conflict/refuted/deferred). Complete ordered verdict/reason/receipt equality across all modes; 16,384 jobs serial 20.0953 ms, standard threads 32 workers 1.73945 ms (~11.55×), OpenMP 16 workers 2.05399 ms and 32 workers 2.24096 ms. More threads are not always faster. No cross-job graph dependencies.

Build example from root after a Release SDK build:
```sh
c++ -O3 -std=c++20 -pthread -fopenmp -I include benchmarks/ptah_parallel.cpp build/libptah_core.a -o /tmp/ptah-parallel-bench
/tmp/ptah-parallel-bench
```
Omit `-fopenmp` if unavailable; benchmark then includes serial and standard threads only. Use a caller-approved worker budget to avoid oversubscription. Future research: persistent bounded worker pool vs fresh threads, CPU affinity/NUMA, SIMD, heterogeneous graph topology, calibrated backend routing and CUDA transfer accounting. The compiled replay candidate is still research; this patch adds only the reusable batch primitive.

GCC Release CTest 5/5 with optional OpenMP present, Clang Debug ASan/UBSan 4/4 without OpenMP, original installed CLI 43 + 12 + 6 checks, installed native CMake consumer passed. Review and exact hosted CI required before merging. Changes do not remove or change existing core/CLI behavior; package now exposes an additive parallel target and standard Threads dependency.
