# Ptah

**An agent-native language and evidence runtime, built on C++20.** Experimental v0.1.0 development baseline, not production-ready.

Ptah expresses typed observations, checked computations, and explicit evidence obligations. A candidate can emit a value or defer; the host owns authoritative source identity, snapshot authenticity, scope, current revision and the output contract. A hash or successful proof does not grant authority to act.

## Build and try

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure --no-tests=error
build/ptah --check examples/budget.ptah
build/ptah --run examples/budget.ptah examples/current.snapshot --contract examples/host.contract
```

The independently supplied current fixture yields integer 18; replacing it with `examples/stale.snapshot` defers and yields no value. These are synthetic examples, not proof of actual world state.

- [Language and host contracts](docs/ptah-language.md)
- [Native typed evidence and legacy verifier](docs/ptah.md)
- [Bounded parallel library](docs/parallel.md) (`Ptah::parallel`, optional OpenMP)
- [Source provenance](PROVENANCE.md)
- [Experimental toolchain tiers and owned binary verification](docs/toolchain-roadmap.md)
- [Research reports](https://github.com/shetautnetjer/cognitive-harness-research)
- [Research website](https://shetautnetjer.org)

## Project direction

Ptah is a standalone language/toolchain project. It uses a portable C++ core and additive library interface. The existing Cognitive SDK continues to own integration; LANG-01 is a separate replay research project. This snapshot preserves ABI namespace `adi::` for compatibility; do not link both duplicate libraries into a single process until the SDK adapter transition is reviewed. Upstream SDK drafts #6 and #7 are not represented as merged or silently replaced.

The initial language is bounded, read-only and interpreted after parsing and type-checking. General compiler safety, source authentication, effects, heterogeneous graphs, persistent pools and CUDA execution are research directions, not shipped language capabilities. Prior isolated CPU/CUDA evidence is linked through research reports; no general performance guarantee. Use case-specific capacity and worker budgets.

Builds, installed package consumers, branch checks and packaging are checked by GitHub Actions. Only reviewed tagged assets may be promoted; the initial project version is an experimental baseline, not a stable release. Existing license and restrictions are preserved verbatim in [LICENSE](LICENSE).

### Contract 3 and the agent SDK

Run `ptah --capabilities` and see [inventory checks, dependency revalidation and worker selection](docs/inventories.md). A host must pin the authority set independently. Older contract versions retain their existing behavior.

### Comparing checkpoints

[PTAH-18](docs/checkpoints.md) adds `require_equal` to host contract 3 and
two native checks to `Ptah::core`. The host retains control of the baseline,
executes any restore and supplies fresh observations for verification.

### Repeated verification

[Incremental SDK verification](docs/incremental.md) rechecks changed keys and downstream claims in a fixed graph. The reference verify function remains available.

[Checkpoint language instructions and read-only Git audit](docs/language-checkpoints.md)
cover native retention and rollback claims, format 1 and verification replay.

[Commit evidence and verified-input search](docs/commit-evidence.md) describes
read-only host tools for open pull requests, literal search and pinned SQLite snapshots.

[Native search and change impact](docs/native-trace.md) explains how to
index committed text, trace stale evidence to its known consumers and
select tests through the C++ library or optional libgit2 CLI.

[PTAH-22 discovery](docs/discovery.md) records native caller reads and
uses compiler inputs and per-test LLVM coverage to prioritize CTest reruns.

[PTAH-23 runtime dependency benchmark](benchmarks/dynamic/README.md)
compares native selection, observed file reads, full fallback and full
replay on three pinned C projects.

[PTAH-24 conditional dependencies](benchmarks/conditional/README.md)
tests failed file lookups, environment switches and the value of deeper
investigation with a checkpointed Boros policy in shadow evaluation.

### PTAH-25 dependency observations

Use a leading `watch stable` and `emit stable` in a ptah 1 program with
`ptah --run program snapshot --watch baseline replay CURRENT same`.
The installed C++ equivalent is `adi::ptah::check_watch`. Supply identical
ID sets with format 1 text records such as `record config text s:file:absent`
or `record flag text s:env:v<DIGEST>` (64 lowercase hex digits).
Pin the registry including the conditional probe plan outside the candidate.
Compare fresh host observations only. Unknown, incomplete or stale input
withholds the receipt. A known state change requires investigation.
The guard cannot detect a dependency omitted from both captures or authenticate
inputs. Do not use it to skip mandatory checks. Never export secret values.

A missing or extra inventory row changes coverage and yields deferred.
To report file creation or deletion, keep its ID and supply an explicit
absent state on one side and a version digest on the other. That transition
is refuted. Both outcomes withhold a receipt and require investigation.

For C++ hosts coordinating agent worktrees, see [pinned workspace indexes](docs/workspace.md).

See [persistent search and deterministic simulation](docs/persistence.md)
for the optional SQLite-backed host library and bounded schedule explorer.

See [bounded replay choice](docs/replay-choice.md) for comparing candidate behavior against captured observations.

[PTAH-33](docs/revision.md) adds resident checks over changing source graphs with versioned receipt updates.

[PTAH-34](docs/revision.md#ptah-34--restarting-a-session) preserves
historical receipts across restarts with an externally pinned checkpoint.
Require fresh coverage before reuse.

## PTAH-35 · review candidate

The installed adi/goal.hpp compares original goal bytes, source including
the contract and the entire executable against trusted host pins. Require
byte agreement with the verifier verdict and successful host checks.
The host controls toolchain provenance, freshness and input bounds.
This comparator cannot validate a proof or authorize execution by itself.
