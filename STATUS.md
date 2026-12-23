# Status · 2026-12-23 UTC

Owner Aya; maintainer Khamani. Standalone baseline imports already-public tested SDK verifier and two reviewed candidate branches (see PROVENANCE.md). Existing upstream branches and histories are untouched. This is a candidate standalone project, not a production release.

Acceptance: native GCC and Clang sanitizer full tests, explicit OpenMP in GCC, installed CMake consumer and CLI examples, guarded Actions and clean main/edge. Record exact current GitHub jobs before promoting future changes. Next: source authentication and receipt envelopes; persistent bounded workers, realistic CPU/CUDA measurements, verified C++ interop; integration adapter review. No general memory safety or effect authority.

## Bootstrap receipt

Initial source commit [965ba154](https://github.com/shetautnetjer/ptah/tree/965ba15400eba6aa152bf04c0e9ed3b2ecdafdc9): local GCC/OpenMP 6/6, Clang ASan/UBSan 5/5, extracted CPack package and standalone installed CMake consumer pass. Packaged legacy CLI 43+12+6 cases, language 11 and contract 6 test groups green. Current synthetic example yields 18; stale example defers/null.

GitHub Actions [main](https://github.com/shetautnetjer/ptah/actions/runs/51288274270) and [edge](https://github.com/shetautnetjer/ptah/actions/runs/51288274986) each completed all five actual jobs (records, gcc-native, clang-sanitizers, package-consumer, ptah-clean-merge), including packaged consumer and checksum artifacts. Ruleset 30304343 effective on main only, strict PR-only, five Actions contexts and no bypass, blocks direct pushes, deletion and force-push. Edge is writable integration with CI, not protected production. Independent review verified imported file blobs and exact license, packaging and semantics boundaries. No stable release or SDK adapter switch.

## December 23 · integration and PTAH-17 review

Main 63fcf865 includes PRs 2, 3 and 4. Their compiler probes, controlled debugger fixtures and authenticated witness experiment remain opt-in. Review work extends the SDK with strict inventories (PTAH-15/16) and fixed-graph incremental verification (PTAH-17). See docs/inventories.md and docs/incremental.md. Candidate only. No production switch.

Local GCC/OpenMP 6 of 6, Clang ASan/UBSan 5 of 5, installed CLI and C++ consumer passed. The synthetic comparison checked 162 timing rows against full verification. Next verify hosted checks on the review revision and independently review cache input coverage. Persistent storage, authenticated authority refresh and atomic commit remain outside this change.
