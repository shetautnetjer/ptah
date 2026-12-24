# PTAH-22 · Discover evidence use

## C++ application reads

A host can wrap one immutable document snapshot in a `FactJournal`
from `<adi/trace.hpp>`. Give each invocation its authenticated caller
and unique run ID. Only the host can supply that identity. Use a separate
journal for each trust boundary. A sequential example follows.

```cpp
using namespace adi::ptah;
Documents before{{"policy", {"keep"}}};
FactJournal journal(before);
journal.begin("parser", "build-7");
auto policy = journal.read("file:policy");
journal.derive("decision", policy == "keep" ? "yes" : "no");
journal.begin("review", "check-8", "decision_test");
auto decision = journal.read("derived:decision");
auto after = before;
after.at("policy").bytes = "revisit";
auto impact = journal.impact(after);
```

Every successful read records its caller, run and optional test. Inspect
`journal.facts()` for the per-fact history. Deriving an output closes
the run and attaches all distinct reads in that run as prerequisites.
Starting a new run ends the previous one. A missing read disables
derivation until the next run. Prior source bytes remain accessible.
The journal tracks use of the supplied inputs. It cannot validate a
calculation, identify a person behind a caller, capture bypasses, or
notice changes to external inputs. Include code and configuration in
the read set when relevant. Keep journal data private. The API is
in-memory, single-threaded and subject to the trace graph limits.

## Discover test use in a trusted Ptah baseline

Use Linux, Clang, matching llvm-profdata and llvm-cov, CMake Unix
Makefiles, libgit2, Git and Python 3.11+. Use an independent, trusted
copy of the discovery script, toolchain and trace binary. This command
**executes the selected baseline's build and tests**. Use a controlled
environment without secrets. Never supply an untrusted PR as the baseline.
The output directory must be new, private and outside the project.

```sh
base=85b0c4f152734917c96475705360ef6b3d0b0f3a
out=$(mktemp -d)/evidence
python3 -IB tools/discover.py --repo . --execute-trusted-base "$base" --output "$out"
```

The collector ignores local Git replacement refs and materializes committed files in a fresh temporary
directory. It compares compiler dependency files with the compilation
database. Each compiled source needs its project headers, including
transitive includes. Repeated translation units combine their inputs.
CTest runs each test separately with its own profile directory.
Positive covered lines identify an observed CTest consumer. Its run
reference is the SHA-256 of the retained JUnit result. Command inputs
also suggest tests but do not count as observed line execution.

Inspect `observations.json` for counts, test IDs, dependencies and
missing native coverage. Preserve the printed digest independently of
the candidate. With a trusted seal and candidate commit ID supplied by
the host, use the existing [native impact command](native-trace.md).

```sh
ptah-trace impact . "$base" "$candidate" "$out/observed.trace" "$seal"
```

The candidate is read as Git data only. Rerun names are priorities.
Match them against an independently trusted CTest inventory. Keep full
CI mandatory. A new path, a missing test, an unprofiled subprocess or
a different build configuration can invalidate the apparent scope.
The adapter covers a small CMake project with simple paths and instrumented
executables named directly in the CTest command. Generated headers are
listed separately in `generated_inputs` because they lack Git blob IDs.
Their presence requires full replay on rebuild. Check the manifest even
when the Git-only impact report lists no gaps. It excludes system headers, dynamic
file reads, other configurations and unobserved branches. JUnit files
may contain sensitive output. Never commit the evidence directory.
