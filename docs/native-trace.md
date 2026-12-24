# PTAH-21 · Native search and change impact

Use `Ptah::core` and `<adi/trace.hpp>` in C++20. The library is independent
of Git. The optional `ptah-trace` CLI reads local Git objects with libgit2.
It needs pkg-config and libgit2 1.5+ at build time. Use a fresh build folder.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPTAH_REQUIRE_GIT_TRACE=ON
    cmake --build build --parallel 3
    python3 -I scripts/check_tests.py build --git-trace
    ctest --test-dir build --output-on-failure --no-tests=error

## Search a committed tree

    base=96fe730540f72406b4eb80bd570a697d8d77faa7
    head=df2fa5fb8a96508242871a75fae0a99aa73d129d
    build/ptah-trace find . "$head" 'retain' 'binary_sha256'

The CLI accepts full lowercase SHA-1 commit IDs from the selected local
repository. It reads committed bytes directly. It does not switch branches,
run hooks, follow links or execute candidate programs. Supply the commit
from an independently trusted source. An unknown ID fails with no report.

One index serves all the queries in an invocation. A line enters the posting
list for each bucket of three consecutive bytes. The smallest candidate
list is scanned for the exact query. Hash collisions can only add work.
Queries under three bytes use a linear scan. In a long-running consumer,
retain one immutable `LiteralIndex` per snapshot and reuse `find`.

Matching is literal and case sensitive. Results use one-based line and byte
column, reporting each matching line once at its first occurrence. LF and
CRLF terminators are excluded. The CLI lists omitted symlinks, NUL-bearing
blobs and non-UTF-8 content. This index searches text, including Markdown,
JSON and JSONL. SQL rows still use the [host bridge](commit-evidence.md).
The native search runs without Python or ripgrep.

## Trace evidence from one tree to another

Use a separately reviewed ledger. For this local demo inspect
`examples/commit.trace` before computing its seal. Real hosts should
supply the stored seal from outside the candidate's control.

    ledger=examples/commit.trace
    seal=$(sha256sum "$ledger" | cut -d ' ' -f 1)
    build/ptah-trace impact . "$base" "$head" "$ledger" "$seal"

The example follows the verifier change into the guide, then into a
README entry whose own bytes stayed the same. Its consumer is fictional.
The separate historical merge checker remains valid. Results show a
single distinct CTest target, `ptah_commit_evidence`. In a trusted build
of that revision the host can run it as follows.

    ctest --test-dir build -R '^ptah_commit_evidence$' --no-tests=error

Tests are suggestions. Never evaluate ledger values as shell commands.
Validate them against the trusted test inventory. Use the full suite when
coverage is uncertain and always run mandatory CI.

### Ledger

The header is `trace 1 BASE_COMMIT`. Subsequent records are whitespace
separated with an optional double-quoted path or argument. Use `"-"` for a file named `-`. Only the unquoted dash denotes a derived fact. List facts in
dependency order. A line starting with # is a comment.

| Record | Meaning |
|---|---|
| `fact ID PATH` | The fact relies on this exact path, mode and complete blob. |
| `fact ID -` | Derived fact requiring at least one earlier fact. |
| `needs ID EARLIER_ID` | Require that earlier fact as well. Combine multiple inputs this way. |
| `use ID CONSUMER RUN_ID` | Record an observed use by a tool, agent or other consumer. Supply a stable run or receipt ID. |
| `test ID TEST_NAME` | Register a test to reconsider on invalidation. |

The ledger belongs to the observer. Capture use records at read time
in a trusted log and seal a snapshot with the graph. The CLI cannot
reconstruct unlogged consumers from commit authors or text matches.
It rejects unknown edges, cycles, duplicate facts and missing baseline
files. The seal detects edits to the reviewed ledger, including removed
dependencies. It cannot establish the correctness of the initial mapping.

### How to read the result

The C++ library hashes file mode and bytes, builds a fixed claim graph,
then refreshes a Ptah `VerificationPlan` with the second snapshot. The
report identifies obsolete receipts and the paths and upstream edges
responsible. A change means the previous evidence no longer suffices.
A rename is a deletion plus an addition. Recheck and reseal after review.
A retained fact means its declared evidence remains identical. Unrelated
changes can still matter if the ledger missed a dependency.

`consumers` and `rerun` deduplicate recorded uses and tests. Inspect
`unmapped_paths` and `affected_without_tests` for coverage gaps. An empty
list of consumers means no uses were recorded in this ledger. A false
`coverage_gap` flag cannot prove graph completeness. Two snapshots are
compared directly. To isolate one commit, pin its immediate parent as base.

Exit 0 means a report was produced, including when it contains invalidations.
Exit 1 withholds the report. The SHA-256 field covers the exact compact JSON
bytes of the report value. It is an integrity digest with no signature or
authority to act. The host authenticates the commits and decides what to run.

### Bounds

Use trusted small local repositories. Each tree is limited to 16 MiB of
uncompressed file content, 16,384 entries and 64 levels. Submodules are
unsupported. Search supports 500,000 lines, 32 queries, 4,096 bytes per
query and 10,000 matched lines per query, with an additional result size
limit. The ledger is limited to 1 MiB, 4,096 facts and 32,768 links.
Limit errors fail the invocation. Large object decoding can consume memory
before a size rejection. No disk cache or cross-commit index is retained.
