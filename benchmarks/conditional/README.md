# PTAH-24 · Conditional evidence and investigation

This local extension to [PTAH-23](../dynamic/README.md) compares fixed
recheck rules with a CPU Boros policy. It is a shadow experiment.
Retain all mandatory checks. No model or trace is shipped with this source.

## Reproduction

Start from a trusted checkout and private, freshly verified PTAH-23
workspace. The sandbox layout, toolchain, inih adapter and pinned commits
are defined by that benchmark. Install the current Ptah CMake package
and use an independently installed Cognitive SDK checkpoint exporter.
Boros was tested at 7dd8012d1d838d85ed5815150e64df8882b7c8b2.
Use absolute paths. Choose a new output directory outside Git.

    export PTAH_WORK=/path/to/ptah23-workspace
    export BOROS_ROOT=/path/to/boros-checkout
    export BOROS_PYTHON=/path/to/boros-env/bin/python
    export SDK_EXPORT=/path/to/separate-sdk/bin/adi-cog-checkpoint
    bash benchmarks/conditional/run.sh /path/to/installed-ptah /path/to/new-run

The input workspace is trusted, including the generated link commands.
Do not accept a candidate workspace or a candidate script. Only the three
pinned test projects are supported. All edits are made to disposable
copies. The environment is cleared before running upstream code. The
fixtures supply a small fixed set of non-secret options. Hashes of small
values are guessable. Never supply credentials or private configuration.

## What is measured

- Relink selected test targets with explicit build-time wrappers around
  fopen and getenv. Record successful reads, ENOENT lookups and presence
  or absence of allowlisted environment keys. Other file errors halt
  collection. These wrappers cover the linked call sites only. They do
  not cover arbitrary system calls, libraries or all branches.
- Model known absence separately from a present empty value. Use a
  version digest for present data. The json-c alternate profile toggles
  chunked parsing. It reveals a read of TEST_PARSE_DEBUG that is inactive
  in the default run. This is a controlled probe of one known switch.
- Feed before and after states to the C++ Ptah trace_changes implementation.
  Direct changes to already read files are always selected. Missing file,
  environment and alternate-profile dependencies are investigation leads.
  An unseen key is a gap. A run with no observed keys stays unresolved.
- A decision covers one invocation under a controlled change. The oracle
  compares exit status and stdout SHA-256 with the original. An output
  difference can be intended. A stable output cannot prove correctness.
  Repeat the replay and check the same outcomes on uninstrumented builds.
- Hold one whole project out per fold. Fit on the other two, excluding
  direct reruns. Features encode changed observation classes, multiple
  changes and absence transitions. No project identity, raw value or
  candidate output is an input. Labels come from exhaustive replay.
  This is offline evaluation and reuses the same projects across folds.
- Charge one unit per rerun and five per missed change. Use a score cutoff
  of 0.20 as a heuristic. The regression scores are uncalibrated. Separately
  rank within each held-out project at the fixed rule's rerun count.
  Each fit uses 48 epochs, seed 724, and checkpoints at 0, 24 and 48.
  Verify replay and require identical optimizer state after resuming.
  Keep models, results and SDK receipts outside source control.

## Pilot results

| Policy | Reruns | Changes found | Missed | Cost units |
|---|---:|---:|---:|---:|
| Positive file evidence only | 17 | 17 | 34 | 187 |
| Fixed dependency rule | 81 | 51 | 0 | 81 |
| Boros at 0.20 | 97 | 51 | 0 | 97 |
| Boros at the rule budget | 81 | 51 | 0 | 81 |
| Rule plus Boros and full gap fallback | 102 | 51 | 0 | 102 |
| Full replay | 102 | 51 | 0 | 102 |

There were 24 inih, 53 Jansson and 25 json-c cases. Ten changes followed
previously missing file reads. All 21 unmapped cases were stable here.
That makes the fixed rule look favorable. Do not generalize this to new
projects or unobserved switches. A conditional access can be redundant
with its triggering option. This run does not isolate its marginal value.
The full gap guard saved no reruns. Costs exclude instrumentation, training,
discovery and elapsed time. Keep the deterministic verifier authoritative.

The runner exports manifests for sixteen artifacts through the SDK.
Ptah must accept an exact replay and restoration and reject both altered
digest controls. These checks verify artifact retention, separate from
the policy's predictive performance.
