# Boros investigation pilot

Question: under a fixed scan budget, can a small model rank commits that
have references in untouched files? The detector looks for literal changed
paths containing a slash in tracked text at the new commit. It also tries
include paths with the include/ prefix removed. Documentation counts.
A hit is a lead. Dynamic references, root filenames and implicit dependencies
can be missed. A reference does not establish failure or reachability.

The optional script expects the existing Boros Sequential Python environment,
full authorized Git clones and a frozen directory of TSV files named for
those clones. Each row starts with the full commit SHA and UTC creation time
of a push workflow in ISO 8601 format with Z suffix, newest first. For example
the host can select completed successful and failed push runs using the
GitHub API. Keep raw rows and weights outside source control. Use a fresh
output directory for each run.

    python3 experiments/commit_triage/boros_triage.py DATA CLONES NEW_OUTPUT

Training uses pre-cutoff snapshots from the other repositories. The later
Ptah split is held out. Features are first-parent diff counts and file
categories. The model does not see check conclusions or scan outcomes at
prediction time. Empty diffs, missing parents and repeated trees are skipped.
The main pilot used cognitive-sdk, cognitive-harness, cognitive-harness-research
and ptah as the held-out repository. Cutoff 2026-12-23 18:00 UTC, one
hidden layer of width 10, seed 702, SGD for 48 epochs, budget rounded to
40 percent of available cases. The second half resumes from epoch 24 and
must reproduce the final state. Rankings are written before the held-out
audit. Scan selected cases first, then all others to measure misses.

Initial local pilot: 38 training trees with four hits. Six held-out trees,
five with hits. Boros, changed-file count, and a static file-category score
each found two hits with two scans. Three were missed by each strategy.
There is no evidence of a learned advantage. This is a small historical
pilot with related codebases, not a production failure predictor. Keep
required checks independent. No weights are distributed or loaded by CI.
