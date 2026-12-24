# Checkpoint claims in Ptah 1

`retain` and `rollback` are read-only instructions. Their host supplies both
snapshots, the operation, an independent current epoch and a final argument.
Pin the executable, the expected program and the reference independently.
The candidate cannot choose the original, the target or the clock.

    ptah 1
    retain preserved
    observe score i64 report read runner value
    verify enough = score >= 1 after preserved
    yield score after enough

Place one checkpoint instruction first after the header. All emits and
yields must depend on this claim, directly or through earlier checks.
The instruction creates a claim, never a user-controlled boolean. With no
program observations use an empty ordinary snapshot. Existing programs
without a guard retain their syntax. Check `ptah --capabilities` for
`checkpoint_format` 1 and `checkpoint_instructions`.

    ptah --check examples/retain.ptah
    ptah --run examples/retain.ptah empty --retain base.cp candidate.cp 2 same
    ptah --run examples/rollback.ptah empty --rollback base.cp restored.cp 3 2

Append these five host arguments **after** any contract and inventory
arguments. A covered contract must use the same current epoch. For a
planned upgrade replace `same` with an independently selected registry
digest. For rollback supply the intervening trial epoch. The host must
actually restore and reobserve state before calling Ptah.

## Format 1

    checkpoint 1 1 aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
    record example.held bool true
    record example.value i64 12
    record example.result text s:blue

The first number denotes format, the second a positive canonical uint64
epoch. Supply a lowercase 64-hex registry digest. Use Ptah identifiers,
unique within each checkpoint, with typed canonical Ptah literals. The
limits are 4 MiB per checkpoint, 8192 records and 256 bytes per token.
Use content digests for larger values. Order is immaterial. A type change
counts as a change. The host must inventory all protected records.

The [native rules](checkpoints.md) govern identity, freshness, additions,
and exact rollback. A failed guard withholds every output and returns 2
with no receipt and a null value. Malformed invocations or syntax return 1.
A verified guard binds the native receipt to the program and propagates
through dependent claims. A success does not authenticate supplied bytes
or authorize a deployment. Host policy must require the operation, inspect
the actual verdict, and revalidate inputs before an effect.

## Verification cost

Build `benchmarks/checkpoint_replay.cpp` against installed Ptah::core in
release mode. The default fixture is synthetic. Optionally pass a file of
unique ID and text-value pairs with GROUP.trace before each group's
children. Use a fresh plan if claims, edges, or trust boundaries change.

    c++ -O3 -std=c++20 -pthread -I"$prefix/include" benchmarks/checkpoint_replay.cpp "$prefix"/lib*/libptah_core.a -o replay
    ./replay > replay.csv

One worker, one conditioning cycle and 12 repetitions rotate the order
of scalar verify, fresh indexed refresh and reused indexed refresh.
Timing includes observation scans and report creation. It excludes plan
construction, IO, process startup, and whole-checkpoint comparison. All
reports must agree by ID, verdict, reason and receipt. Invalidation is
compared with successive scalar reports. These are controlled evidence
changes on a fixed claim graph. The language guards still perform full
set comparison.

## Optional Git pilot

From a trusted local clone containing the merge and current main, run

    python3 -I tools/check_merged_pr.py /absolute/path/to/ptah PR_NUMBER EDGE_HEAD_SHA MERGE_SHA

Use full commit IDs and a read-only GitHub CLI session. This pilot is
specific to shetautnetjer/ptah. It checks two-parent edge-to-main PRs,
an unchanged tree, reachability from main, and five named jobs on the
exact edge and main push runs of ci.yml. It requires one unambiguous run
per ref and verifies the job attempt. It rereads run evidence and main.
The local policy and observation use epochs 1 and 2. Run IDs, attempts,
PR and commit identities are bound through the registry digest. This
does not establish current branch protection, PR-event checks, review
quality, the absence of defects, or authenticity of arbitrary check code.
An unavailable or inconsistent input blocks a positive result. No write,
checkout, deployment, or merge action is performed.
