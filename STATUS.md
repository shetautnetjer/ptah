# Status

## Foundation status: shared project-record freshness gate

- Purpose: Require the canonical Foundation checker in the existing records job so substantive PR changes need a new or revised structured status entry, preserving existing record requirements and native verification gates.
- Evidence: The proposed read-only policy checkout is pinned to cognitive-sdk [945979e](https://github.com/shetautnetjer/cognitive-sdk/commit/945979ea62515861883ba5fb7d825488b5bfa9bd); the repository checkout retains exact PR parent validation, fixtures run from a separate policy checkout, and candidate CI remains pending review.
- Next action: Verify the exact-hosted candidate, inspect checks and independent fixtures, then promote only after independent review and current required CI; this gate does not establish semantic accuracy or release readiness.

## Current verified state · 2026-12-27 UTC

Owner: Aya; maintainer: Khamani. [PTAH-37 promotion #26](https://github.com/shetautnetjer/ptah/pull/26) merged on December 25 into main [54e5058](https://github.com/shetautnetjer/ptah/commit/54e5058be73e7a4284036b1c9c962ca900908c4e). At this source audit, edge [8b8601e](https://github.com/shetautnetjer/ptah/commit/8b8601ea5ca129543a8b338a102fc802690bcafc) has identical file contents and is one promotion commit behind. The exact main [Actions run](https://github.com/shetautnetjer/ptah/actions/runs/51758585442) passed all five jobs: records, GCC native, Clang sanitizers, package consumer and clean-merge.

- [v0.1.0-alpha.2](https://github.com/shetautnetjer/ptah/releases/tag/v0.1.0-alpha.2) is the published experimental release at [49b46c2](https://github.com/shetautnetjer/ptah/commit/49b46c22e40bbf5b3db8c068e8fadf86eaccf746). The audited main contains seven newer commits; source integration and CI do not make those changes part of that package.
- The updated [revision API](docs/revision.md) retains legacy PTAH-33 and adds opt-in component receipts and change inventories. It requires trusted host capture, independent pins, full inventory on restore, and current scope/coverage; it is not proof of arbitrary program correctness or authority to act. No production switch, broad memory-safety or release claim is made.
- Next: qualify a candidate package from the exact selected source revision, including native, sanitizer, checksum and installed-consumer evidence; maintainer release acceptance remains separate. The historical notes below retain their original scope and test status.

## Historical foundation record · 2026-12-23 UTC

Owner Aya; maintainer Khamani. Standalone baseline imports already-public tested SDK verifier and two reviewed candidate branches (see PROVENANCE.md). Existing upstream branches and histories are untouched. This is a candidate standalone project, not a production release.

Acceptance: native GCC and Clang sanitizer full tests, explicit OpenMP in GCC, installed CMake consumer and CLI examples, guarded Actions and clean main/edge. Record exact current GitHub jobs before promoting future changes. Next: source authentication and receipt envelopes; persistent bounded workers, realistic CPU/CUDA measurements, verified C++ interop; integration adapter review. No general memory safety or effect authority.

## Bootstrap receipt

Initial source commit [965ba154](https://github.com/shetautnetjer/ptah/tree/965ba15400eba6aa152bf04c0e9ed3b2ecdafdc9): local GCC/OpenMP 6/6, Clang ASan/UBSan 5/5, extracted CPack package and standalone installed CMake consumer pass. Packaged legacy CLI 43+12+6 cases, language 11 and contract 6 test groups green. Current synthetic example yields 18; stale example defers/null.

GitHub Actions [main](https://github.com/shetautnetjer/ptah/actions/runs/51288274270) and [edge](https://github.com/shetautnetjer/ptah/actions/runs/51288274986) each completed all five actual jobs (records, gcc-native, clang-sanitizers, package-consumer, ptah-clean-merge), including packaged consumer and checksum artifacts. Ruleset 30304343 effective on main only, strict PR-only, five Actions contexts and no bypass, blocks direct pushes, deletion and force-push. Edge is writable integration with CI, not protected production. Independent review verified imported file blobs and exact license, packaging and semantics boundaries. No stable release or SDK adapter switch.

## December 23 · integration and PTAH-17 review

Main 63fcf865 includes PRs 2, 3 and 4. Their compiler probes, controlled debugger fixtures and authenticated witness experiment remain opt-in. Review work extends the SDK with strict inventories (PTAH-15/16) and fixed-graph incremental verification (PTAH-17). See docs/inventories.md and docs/incremental.md. Candidate only. No production switch.

Local GCC/OpenMP 6 of 6, Clang ASan/UBSan 5 of 5, installed CLI and C++ consumer passed. The synthetic comparison checked 162 timing rows against full verification. Next verify hosted checks on the review revision and independently review cache input coverage. Persistent storage, authenticated authority refresh and atomic commit remain outside this change.

Prepublication follow-up: independent review found the core and inventory SDK importing a legacy header with OpenMP-dependent definitions. Kept shared ordered worker code in a macro-neutral thread header; optional OpenMP remains in the consumer-facing backend. A compiler dependency regression failed before repair and passes on GCC and Clang after it. GCC/OpenMP 7/7, Clang ASan/UBSan 6/6, installed C++20 consumer and CLI passed locally. Repeated synthetic benchmarks matched all 162 incremental and 98 inventory comparisons. For 2,048 claims and one root change with one worker, reference 5.76 ms, indexed 4.41 ms, incremental 2.35 ms (four reevaluated). For 1,024 8-KiB inventory records, 23.57 ms at one worker versus 3.04 ms at 32. These are local workload medians, not end-to-end or general speed guarantees. Hosted CI and independent final review required.

Hosted initial review follow-up: all seven PR jobs passed, but independent mixed-flag regression reproduced the remaining legacy OpenMP linkage issue (exit 1 before repair). The per-translation-unit OpenMP entry points now have internal linkage; both macro-enabled and macro-disabled paths pass in one linked executable. Direct compile-negative controls verify bool/void rejection in both ordered APIs through the shared helper. Epoch renewal asserts exact verified/match and nonempty changed receipt; dependency-version change is isolated from worker-count parity. Local GCC/OpenMP now 8/8, Clang ASan/UBSan 6/6, installed CLI/consumer passed. New exact hosted checks required; no universal mixed-inline or OpenMP resource-safety claim.

## PTAH-18 · 2026-12-23
Aya prepared [typed equality and checkpoint verification](docs/checkpoints.md)
against d621e97. Local GCC/OpenMP passed 9/9 and Clang ASan/UBSan passed 7/7.
The extracted archive's contract tests, separate CMake consumer and documented
example passed. See the native and package commands in .github/workflows/ci.yml.
The AYA-EVOLVE regression fixtures in tests/test_checkpoint.cpp and
tests/require_equal.py are synthetic. Negative controls include a lost hold,
a changed reference, a substituted record, a stale epoch and registry residue.
Review the hosted checks on the current PR head. Future work includes host
integration and collection of independently authenticated observations.
No release or production switch.

PR #6 review follow-up adds tests for default registry enforcement, empty
or incorrect pins and explicit upgrades through the installed interface.

## PTAH-19 · local candidate · 2026-12-23
Owner Aya for Khamani. Separate installed programs passed the bridge tests,
including a swapped-output control. Native tests passed in the initial GCC
build. Recheck from a clean archive with CTest and the installed bridge.
See the README for the new protocol and limits. No release or deployment.

## PTAH-20 · 2026-12-23
Owner Aya for Khamani. An open-PR pilot exercised Ptah PR #7 and withheld
a stale test merge. Offline controls cover scope changes, untrusted seals,
failed checks, byte drift and typed SQLite rows. The optional Boros pilot
tied both simple baselines. Review the independent holdout before expanding
the experiment. No production policy is enabled. See docs/commit-evidence.md.

## PTAH-21 · Integration candidate · 2026-12-23
Owner Aya for Khamani. GCC/OpenMP passed all 14 tests with Git trace
required. Ten queries matched Git literal search on a real review change.
Three changed files affected five of six registered facts. The selected
CTest target passed. The fixture is small and the mappings are explicit.
Review coverage before relying on a subset. See docs/native-trace.md.

## PTAH-22 · Integration candidate
Owner Aya for Khamani. PTAH-21 merged via PR #9 at 85b0c4f.
Discovery is advisory. A d4dea85 replay linked 31 files and 65 compiler
dependencies. Eleven of twelve tests produced native coverage. A separate
header mutation prioritized two tests including the single failing test.
This small control does not establish general recall. See docs/discovery.md.

## PTAH-23 · Integration benchmark
PTAH-22 merged through edge in #10 at 9ce4770. Owner Aya for Khamani.
On 15 controlled changes across Jansson, json-c and inih, positive
reads missed all 14 failures due to two previously absent files.
Fallback covered all 49 failures with 537 of 1265 test executions.
See benchmarks/dynamic/README.md for scope, controls and timing.

## PTAH-24 · Local pilot
PTAH-23 merged through edge in #11 at 26b0d78. Owner Aya for Khamani.
Across 102 controlled cases the fixed rule and budget-matched Boros both
found 51 observable changes in 81 reruns. The independent cutoff needed 97.
Full fallback on unknown inputs brought the combined policy back to 102.
See benchmarks/conditional/README.md for measurement and limitations.

PTAH-24 review added scenario fingerprints to bind repeated test names to
exact edits and environment inputs. CTest now requires the native conditional
controls and checks distinct absent and empty edits.

## PTAH-25 candidate
Aya for Khamani. Added watch guards and negative tests. The previous CLI rejected watch. Run CTest and the installed bridge before integration.

The isolated GCC and Clang sanitizer builds passed 17 and 15 CTest cases.
Separate installed SDK and language binaries verified the watch and restore
controls. In the 102-case PTAH-24 replay, mapped changes prompted 81 reruns,
including all 51 output changes. The host deferred 21 uncovered cases.
Six cases had no monitored baseline. Replaying stored baseline observations
at a fresh epoch verified 96 rollback comparisons. This tests comparison
semantics only. Rerun on fresh projects before drawing general conclusions.

## PTAH-27 · Local review candidate

WorkspaceIndex initially failed to compile without its header. After implementation the clean local GCC/OpenMP suite passed 18/18 and Clang ASan/UBSan passed 16/16. Extracted package consumer passed. See docs/workspace.md for bounds and reproduction. Persistent capture, indexing services and integration with live agents remain host work.

## PTAH-28 · Optional host libraries

Persistent text search and bounded schedule replay passed local GCC/OpenMP
19/19 and Clang ASan/UBSan 17/17 including two SQLite connections and
reopening a database. Requires a trusted host capture. See docs/persistence.md.

## PTAH-29 · Local candidate

Advisory C++ replay choice with incomplete, ambiguous and no-match controls. Host validation required before use.

## Persistent search query reuse

A local C++20 trial on 46 Rust source files used 12 alternating pairs of
1,750 warm lookups per build. Median batch time fell from 118.6 to 113.8 ms
with matching location checksums. This is one local workload. The regression
test covers alternating worktrees, invalid bindings, stale reads and refresh.

## PTAH-33 / LANG-21 · 2026-12-24 · review candidate

Aya implements for project owner review. Based on edge dd1fa436.
The new revision session and installed consumer passed 21 local Release
CTest cases and a separate installed consumer check. A callback could
replace the policy during refresh in an early draft. Copy the policy
before reading either authority. See docs/revision.md for limits. Next
compare actual revision pairs and confirm exact revision CI before merge.

Recovery follow-up after independent review: original 4,001-node chain
exhausted the derived-walk budget. A separate SCC/mask implementation keeps
the 16 million-unit ceiling and exact flat receipts. The 5,000-node chain
passes, 6,000 fails closed with committed state preserved and a retry accepted;
10,000 disjoint claims pass. Separate original/new replay matched 500
incremental and 500 full randomized revisions; Python hashlib reconstructed
all 5,000 chain receipts from independently generated direct reports.
The original Work audit artifact was not transferred; this is a locally
qualified recovery implementation, not a reconstruction of that archive.

## PTAH-34 / LANG-22 · 2026-12-24 · review candidate

Aya for project owner review. Built on PTAH-33 at 2e30af6. Local GCC Release
passed 21/21, Clang ASan/UBSan passed 19/19, installed CLI and C++ consumer
passed. See docs/revision.md for commands and trust boundaries. Negative
controls include every truncated prefix of a synthetic checkpoint, old
bytes with the current pin, authority drift and dependency rollback.
Restored updates matched a full replay after an indirect change. The host
must protect pin freshness and recover the consumer separately. Confirm
companion host recovery and exact-revision CI before integration.

PTAH-35 for maintainer review on #20. CTest Release, installed CLI and
consumer passed locally. Compare changed contracts against original pins
in LANG before integration. External host integrity remains required.

Goal comparison follow-up: default-constructed GoalCheck now has all
flags zero (unissued, fail closed). A constexpr initialization regression
failed to compile on the old definition, and passes after the correction;
all 21 Release CTests including restart, long-chain recovery and goal
controls passed on the integrated candidate. Existing Rattle fixture
source and binary hashes remain historical evidence.
