# Provenance

Initial source is a selective, non-destructive snapshot from the public [Cognitive SDK](https://github.com/shetautnetjer/cognitive-sdk), with exact Git revisions and no copied private Git history. Original SDK derived from ADI; original public SDK attribution and license remain intact.

- Base native verifier, JSON/operators/types/hash, original CLI/tests/adapter/docs and exact LICENSE: [911d597a](https://github.com/shetautnetjer/cognitive-sdk/tree/911d597a80200547acb2dbdc88bb0f66d3dc1ad3).
- Bounded language frontend and contract tests/doc: [SDK draft #6](https://github.com/shetautnetjer/cognitive-sdk/pull/6), head [f4653661](https://github.com/shetautnetjer/cognitive-sdk/tree/f46536614e3ca285a7c58807fb5163f95c7f38ee).
- Ordered multicore API, tests, benchmark and doc: [SDK draft #7](https://github.com/shetautnetjer/cognitive-sdk/pull/7), head [e8126dfe](https://github.com/shetautnetjer/cognitive-sdk/tree/e8126dfe955f4368edc0561353355db17ebccd10). Adapted documentation target names to Ptah::core/parallel and build library name only.
- Packaging, consumer smoke, examples, project records and CI are standalone additions. No raw local traces, private source or model weights are published. Existing SDK draft status remains independent.

PTAH-18 brings the contract 3 equality clause from the AYA-EVOLVE pilot into
the standalone CLI. The native checkpoint API and synthetic regression tests
cover retention and host-driven rollback. See the [published research](https://github.com/shetautnetjer/cognitive-harness-research/pull/34).

PTAH-19 extends PTAH-18's checkpoint comparison. Public-shaped fixtures
and a synthetic benchmark are built locally. No private replay data is
included. The optional merge audit queries Git and GitHub read-only.

PTAH-20 extends the read-only PTAH-19 pilot. Repository history supplies
commit identities and path references for an optional offline experiment.
Only source and synthetic controls are included. The host supplies trusted
pins and authenticated access to GitHub. No model checkpoints are packaged.

PTAH-21 uses two historical Ptah revisions and a synthetic example consumer.
No private use ledger is distributed. The native tests create a local
temporary Git repository and never contact a remote.

PTAH-22 uses local compiler depfiles, per-test LLVM profiles and a C++
journal over host-supplied snapshots. The historical baseline is d4dea85.
The isolated mode mutation is a synthetic control. Keep raw profiles,
JUnit reports, host identities and local traces outside the source tree.

PTAH-23 downloads three pinned upstream releases for local testing only.
The harness and synthetic cases are original. Upstream source, binaries,
JUnit results and runtime traces stay outside this repository.

PTAH-24 uses the PTAH-23 pinned source and local build inputs. Relinked
test binaries, decision weights, run logs and checkpoint receipts stay
private. The source tree contains the adapter and controlled fixtures.

PTAH-25 promotes observed file and environment state comparison from the conditional pilot. No learned decisions in the verifier.

## PTAH-27

Original host API, documentation and tests built on the existing Ptah literal index. The two-actor model and real writer race use standard C++20 only. No external project sources, private traces, model data or benchmarks are packaged.

## PTAH-28

Original C++20 headers and tests. SQLite3 is linked externally for the persistence test. No third-party repository contents, source indexes or agent traces ship here.

## PTAH-29

Original C++20 adapter over check_retention with controlled regression tests. No learned weights or external examples packaged.

## Persistent search query reuse

Original C++20 host implementation and synthetic regressions. Uses the
existing optional SQLite dependency. No source corpus ships with the change.

PTAH-33 adds original revision session code over the existing inventory and
native verification APIs. The SDK consumer lives in its own process.
No external project code, traces or weights were imported.

PTAH-34 extends the PTAH-33 C++ session with an original checkpoint codec
and synthetic native and installed consumer tests. No external source
snapshot, saved receipt table or host data ships with the library.

PTAH-35 adds original header-only comparison and synthetic regression
cases. No third-party executables or training records included.
