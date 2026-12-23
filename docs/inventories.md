# Ptah 16 • independent inventory checks

Run `ptah --capabilities` to discover version 3, argument order and worker bounds.
Use the installed sample from the examples directory.

    ptah --run budget.ptah covered.snapshot --contract independent.contract --inventories inventories --workers auto:8

## Host responsibilities

A trusted host selects the program, contract, authority directory and resource budget. The agent may suggest a search. It may never remove an authority, supply the host's trust pins or retry with a weaker contract after a refusal. Pin versions from an independent source and advance them on every change. Two filenames backed by the same store do not establish independence.

Version 3 extends version 2. After coverage, declare 2–32 distinct authority names and 1–256 distinct dependencies with positive version numbers. Then supply the full member list and ordinary output clauses. The command reads each NAME.inventory with an inventory NAME EPOCH header, dependency rows and member rows. Each must match the entire pinned scope. A host may explicitly declare a down source with a single line `unavailable NAME`. Missing files and malformed records fail as input errors. See coverage.md for record canonicalization.

## Agent decisions

| Observation | Next action |
|---|---|
| Exit 0, verified yield | Check the intended output, scope and receipt. Never infer execution authority. |
| Exit 2, dependency_changed or stale inventory | Refresh the affected source and contract through the host. Recompute dependents. |
| Exit 2, missing or mismatched evidence | Investigate provenance and fetch the record independently. Preserve conflicts. |
| Exit 2, authority_unavailable | Wait for the required source or abstain. A model score cannot waive the requirement. |
| Exit 1 or missing output | Treat as an error. Do not reuse an earlier value. |

Read all yields and blockers. Never interpret a coverage-only receipt as semantic verification. The runtime buffers evaluation and rechecks the inventories before printing. This detects differences at the two reads. It does not provide atomic commit, detect a change that was reverted between reads, or authenticate files. Production consumers need authenticated snapshots and conditional commit against the current versions.

## C++20 SDK

Link Ptah::core and Ptah::parallel. Include adi/inventory.hpp. Supply InventoryPolicy, raw ID and canonical record pairs, and a loader returning fresh Inventory values. Call checked_evaluation with a pure compute callback that returns a Finding. Keep the host policy and raw input immutable throughout. The SDK binds the coverage receipt to the candidate. Callers remain responsible for correctness of their callback and the original bytes. Use hash_records and assess separately for diagnostics.

Workers hash distinct records and compare distinct inventories using the macro-neutral C++ thread batch; the legacy OpenMP entry points remain separate. The host still reads files serially and evaluates claims in dependency order. auto uses one worker for small batches and approximately one per 256 KiB up to the host cap, available hardware threads and record count. Use auto:8 to cap at eight, or a fixed integer 1–32. This is a starting heuristic for CPU hashing. Benchmark your target host. The SDK benchmark in benchmarks/inventory.cpp uses in-memory snapshots and reports 0 for auto. It excludes CLI startup, parsing and disk latency.

## Lessons from unanimous omissions

An inventory can prove only what its authority can see. If all inputs share one failure, agreement may be wrong. For consequential decisions require an additional independently operated audit inventory. Defer if it cannot be obtained. Track correct results withheld as well as incorrect releases. Keep investigation ranking separate from the permission to release.
