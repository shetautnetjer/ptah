# Owned debugger evidence spike (PTAH-13)
This is not a production debugger, process attestation system, general decompiler or proof of binary semantics. Uses an owned Linux x86-64 fixture only, no live process attach or arbitrary binary input. Requires GCC, GDB, Zword and Python 3; optional existing Ghidra headless. No installation or system settings changes. Build Ptah from the parent PTAH-12 draft, then run:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
experiments/debugger_evidence/run.sh build /tmp/ptah-debugger-new
```

The runner refuses an existing output directory or a location inside a Git worktree. All local capture logs (including paths and process identifiers), binary files, and private capture JSON must remain outside Git. The fixture changes a saturation bound from 255 to 127. GDB observes the arguments and result at a named source breakpoint; the native standalone program provides a separate output comparison. The expected bound is independently specified in Python. Zword is called against the byte-hashed revision, with debug types disabled. Ghidra (when available) is a separate human-inspected hypothesis source using available debug data. Static pseudocode is not a proof; Zword reports a uint64 return where source has uint32, and its whole-image index remains partial despite the local function being complete. No claim of comparative decompiler accuracy.

Ptah binds the binary and static JSON digests, exact inputs, source and capture context into native receipts. Replaying the same capture is stable (fresh process logs may differ). Current head identity is obtained from the trusted local builder; cross-revision reuse defers even when values agree. Deliberately wrong expected values refute. Wrong args, binary, static digest, modified log and inconsistent typed value defer. A deliberate forged log plus recomputed digest and typed value still verifies: integrity cannot establish authenticity when the collector is compromised. This is an explicit negative control, not a production security guarantee. No Orca integration, generalized instruction lifter, GPU or live OS process provenance in this spike.
