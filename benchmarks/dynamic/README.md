# PTAH-23 · Runtime file dependencies

Can test selection recover failures when the compiler cannot see an input?
This pilot uses real upstream tests and controlled, single-file changes.
The repositories were absent from the local prior experiment inventory
checked before this run. The suite is deliberately biased toward dynamic
inputs. It cannot estimate their frequency in normal commits.

## Run

Use Linux with unprivileged user namespaces, Bubblewrap, Python 3.11+,
Git, Clang with matching llvm-cov and llvm-profdata, CMake, Make,
pkg-config, libgit2 and standard Unix utilities. Run as a normal user
on a disposable host with no sensitive files in the shared system image.
Use an executable filesystem for TMPDIR. Review the pins before running.
From a trusted Ptah checkout run

    cmake -S . -B out -DPTAH_REQUIRE_GIT_TRACE=ON
    cmake --build out --target ptah-trace --parallel 3
    bash benchmarks/dynamic/run.sh "$PWD/out/ptah-trace"

The runner fetches three public release tags and checks each commit ID
against build.py. Builds and test processes run inside Bubblewrap without
network access. The first printed directory contains private results.
No pushes or writes to upstream repos occur. Retain the output separately.
Inspect replay/summary.json, replay/cases.jsonl and freeze.sha256.
Run each suite only against the pinned inputs. The runner assumes trusted
toolchains and benchmark definitions and is not a general isolation service.

## Protocol

- [Jansson](https://github.com/akheron/jansson/tree/684e18c927e89615c2d501737e90018f4930d6c5)
  contributes 213 CTest cases. [json-c](https://github.com/json-c/json-c/tree/41a55cfcedb54d9c1874f2f0eb07b504091d7e37)
  contributes 25. [inih](https://github.com/benhoyt/inih/tree/5cc5e2c24642513aaa5b19126aad42d0e4e0923e)
  contributes all 15 upstream shell-script configurations adapted to
  CTest and Clang with byte comparisons against the tracked outputs.
- Collect isolated passing baseline runs. Use PTAH-22 compiler inputs,
  per-test LLVM coverage and direct tracked command arguments. In the
  second ledger also map Linux inotify access events under the source root
  to each test invocation, including subprocesses. This observes file reads
  by test scope. It cannot identify an individual reader within a process.
- Freeze the ledgers and cases before running candidates. Reuse each build
  because the mutations only change runtime data, expected outputs or
  documentation. Generated configuration headers stay fixed. A different
  build requires new evidence. Track candidate commits in disposable clones.
- Use native ptah-trace impact for both ledgers. The guarded policy uses
  the observed subset unless coverage_gap is true, then runs the full
  inventory. This includes the three documentation controls.
- Require covered names to match the CTest inventory. Run the full suite
  without a test filter. Replay selected and full suites separately in fresh build copies, three
  times per method with alternating order. Verify identical failures on
  common tests. Counts below are per test and change, excluding repetitions.

## Local pilot

| Method | Tests run | Failures caught | Revisions with failures detected |
|---|---:|---:|---:|
| Compiler, coverage and command inputs | 0 | 0 | 0 |
| Add observed reads | 56 | 35 | 10 |
| Add full fallback on coverage gaps | 537 | 49 | 12 |
| Full replay | 1265 | 49 | 12 |

Jansson gained a previously absent env file and inih gained no_file.ini.
Positive reads alone missed two and twelve failures respectively. Guarded
selection used 57.5% fewer test executions than full replay. Three runs
from fresh workspaces reproduced the selections and failures.
In the last run the sum of per-case median test times was 0.515 s guarded
and 1.065 s full. Adding native planning brought guarded time to 0.771 s.
These figures exclude baseline profiling, compilation and directory copies.
They are small local measurements and do not establish end-to-end CI gains.

A shared fixture was read by 22 json-c tests and affected only one result.
Access is a reason to recheck. It does not establish a semantic dependency.
Unobserved branches, environment changes, absent path lookups and changes
to already mapped files can still evade detection. Keep full CI mandatory.
