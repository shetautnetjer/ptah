# Rechecking a fixed claim graph

Link Ptah::core and include adi/ptah.hpp. Use a fresh VerificationPlan for each graph and trust boundary. The constructor validates topological order, duplicate IDs and references using the same rules as verify.

    adi::ptah::VerificationPlan plan(claims);
    auto first = plan.refresh(heads, observations);
    auto next = plan.refresh(updated_heads, complete_observations, 4);
    // Read next.report, next.evaluated and next.invalidated.

Supply a complete immutable snapshot on every call. Pass one to 32 workers. The plan indexes evidence by key, fingerprints the fields consumed by the verifier, and reevaluates changed keys and their downstream claims. It runs independent claims at each depth together with the macro-neutral C++ thread batch (not OpenMP inside the core). Reuse the same instance between calls. The caller must serialize calls on that instance. A failed refresh does not commit a partially updated report.

Evaluated means checked again, even if the receipt stayed identical. Invalidated means an earlier nonempty receipt changed or disappeared. A missing observation or head can defer an entire chain. Always read the new verdict. Rebuild the plan if a claim, expected value, graph edge or trust boundary changes.

This API keeps a report and fingerprints in process. It still scans the supplied snapshot and returns a full report. It does not establish source authenticity, detect omissions shared by every source, replace contract 3, issue permissions or perform atomic release. An independent host must validate coverage, dependencies and current versions. Do not transfer cached decisions between tenants.

## Measuring work

Build benchmarks/incremental.cpp against Ptah::core in release mode. The comparator checks four-deep independent chains against verify, cold indexed refresh and warm refresh. It checks every receipt, reason and verdict. Cold timings exclude plan construction. Columns are in microseconds. Thread creation and indexing can cost more than rechecking small graphs. Start with one worker for sparse updates and measure wide graphs before increasing it.
