# Toolchain tiers and evidence-first reverse engineering

PTAH-12. C++20 is the portable source-level API minimum, not the ceiling. C++23 is the next CPU host tier; C++26 is experimental, and the GPU tier remains C++20 with the installed CUDA 13.1 compiler. Newer NVIDIA CUDA releases document C++23 support, but no driver/toolkit upgrade or host ABI change is required to begin. Sources: [ISO C++23](https://www.iso.org/standard/83626.html), [C++26 draft](https://www.iso.org/standard/91179.html), [CUDA 13.1 dialect](https://docs.nvidia.com/cuda/archive/13.1.0/cuda-programming-guide/02-basics/nvcc.html), [CUDA 13.3 dialect](https://docs.nvidia.com/cuda/archive/13.3.0/cuda-programming-guide/05-appendices/cpp-language-support.html).

| Tier | Scope | Gate |
|---|---|---|
| C++20 baseline | public headers, portable core, existing CPU and CUDA bridge | Required existing full CI and installed package checks |
| C++23 host opt-in | checked CPU operation implementation, explicit typed errors via expected, multidimensional views via mdspan | Separate host build plus identical receipt behavior, interpreter and package compatibility tests; optional feature probe on capable libraries |
| C++26 lab | Reflection-derived typed field/operation schema, SIMD, contracts research | Compiler feature and independent schema/semantic check; no mandatory build flag |
| CUDA | C ABI/pod buffers and checked numeric kernels | Exact CPU reference parity, current capability, transfer-inclusive latency; keep 13.1 device C++20 until separate upgrade |

No dialect guarantees ABI compatibility across compilers or standard libraries; the installed C++20 consumer check is same-toolchain interoperability. No new dialect implies speed, memory safety or authority. `std::mdspan` is a view, not a guaranteed bounds checker; explicit checked access in the experiment. `std::expected` can encode refusal, not show a claim true. Reflection is compile-time structure metadata, not evidence of runtime values. Do not use vendor type spellings as canonical IDs. A C++26 contract alone is not a formal proof.

```sh
cmake -S . -B build23 -DPTAH_HOST_STANDARD=23
cmake --build build23 --parallel 2
ctest --test-dir build23 --output-on-failure --no-tests=error
# Add -DPTAH_BUILD_CXX23_EXPERIMENTS=ON only with expected/mdspan support.
# Optional GCC16 reflection experiment, not an installed or required target:
g++ -std=c++26 -freflection experiments/cxx26/reflect_catalog.cpp -o /tmp/ptah-reflect
/tmp/ptah-reflect
```

Local GCC16.2 Release 7/7 with OpenMP/feature experiment; Clang23 ASan/UBSan 6/6 with feature experiment; rebuilt default GCC20 6/6 and exact same current program/contract/snapshot receipt bytes as GCC23. Experimental reflection emitted `count:i64` and `consent:bool` canonical tags after repairing compiler diagnostics. Mandatory C++26 host mode rejected as intended. This is not a general performance comparison.

## Reverse engineering: complementary architecture

- **Artifact discovery:** authorized binary and revision, compiler/ABI, segment and symbol metadata, SHA-256 over exact bytes. Use established disassemblers/decompilers (e.g. objdump, Ghidra/Zword where supported), not a bespoke disassembler before measuring the gap.
- **Candidate reconstruction:** a coding agent proposes typed function signatures/control flow and semantic model from the observed disassembly. Store uncertainty and alternatives, not unearned facts.
- **Independent verification:** run authorized original and reconstructed function against boundary/held-out inputs, compare outputs, preserve minimized counterexamples. Use Rattle total proofs, Lean, Z3 or other suitable checkers for specific obligations, not all executable behavior by assumption.
- **Ptah receipts:** bind binary digest, disassembly digest, candidate version, input, observed output, ABI/build context and source digest to a typed claim. Re-evaluate on revision change and defer on missing/conflicting/stale evidence. Hashes identify artifacts, not correctness. An independently authenticated runner, trusted head and coverage remain caller obligations.
- **Agent tooling:** Orca can coordinate work, and existing IDE/CLI debuggers can inspect process state. Ptah should be the common evidence/verification interface: explicitly distinguish debugger observation vs decompiler hypothesis vs verified bounded equality. Do not replace debuggers or assume permission to inspect third-party code. Start with owned synthetic binaries only.

### Runnable controlled reverse engineering experiment

The four functions are deliberately ordinary unsigned arithmetic and flags. One independent reviewer read only GCC/Clang stripped disassembly and inferred candidate equations for all four. The scripts compile the same owned source and compare the fixed candidate and four intentionally flawed alternatives on 4,096 chosen/generated input pairs per function, per compiler. Compilers, ISA, ABI and generated machine code may differ across machines.

```sh
python3 -B experiments/reverse_engineering/evaluate.py --work /tmp/ptah-owned-binaries --ptah-verify build23/ptah-verify
# Optional Z3 Python 5.5.0 already used for manually transcribed original models; no automatic dependency install.
python3 -B experiments/reverse_engineering/prove.py --work /tmp/ptah-owned-binaries
c++ -std=c++20 -I include experiments/reverse_engineering/bind_receipt.cpp build23/libptah_core.a -o /tmp/ptah-bind
python3 -B experiments/reverse_engineering/check_bindings.py --work /tmp/ptah-owned-binaries --binder /tmp/ptah-bind
```

Results on Omarchy: 32,768 native calls matched the blind candidate, 13,810 naive-mutant comparisons refuted, 3 stale/wrong-source/conflicting checks deferred. Across candidate + mutant comparisons total 51,726 verified, 13,810 refuted, 3 deferred. Some mutant test cases coincide with correct output; no false claim of all mutations failing each case. Z3 on eight **manually transcribed** GCC/Clang bit-vector models returned UNSAT difference to candidate and SAT for deliberately wrong models; eight counterexamples replayed on the actual original binaries. The model is not a verified x86 interpreter or proof about arbitrary binaries, and recompiled machine instructions need a fresh correspondence check. Native structured Ptah receipts distinguish two binaries with equal output, are stable on repeated identical evidence, refute a wrong candidate and defer without receipt for stale evidence.

Next: independently validate instruction lifter, real compiler/ABI and control-flow graph binding, call/heap/IO observation types, stateful debugger read-only adapters, dependency invalidation, bounded symbolic exploration, and CPU SIMD/CUDA batches for independent claims. Measure analyst repair iterations, actual verification time and wrong claims caught vs disassembler-only and Rattle/solver-only baselines. No production debugging permissions granted, no automatic effect or memory safety claim, no integration/accelerator speed benefit asserted by this fixture.
