# PTAH-20 · Commit and evidence checks

A commit fixes a tree and its parents. A Ptah receipt records whether
specific evidence met a particular requirement. Keep both. Use trusted
tools from a separate installation or reviewed checkout. Never execute
unreviewed pull request code to audit itself.

## An open Ptah pull request

Run from the root of a trusted local clone with read-only GitHub CLI access.
Independently pin PR number, main base, edge head and the GitHub test merge
commit. Fetch the test merge object before checking it.

    git fetch origin "refs/pull/$number/merge"
    python3 -I tools/check_open_pr.py "$ptah" "$number" "$base" "$head" "$merge"

The pilot only supports same-repository edge to main changes in
shetautnetjer/ptah. It checks both live refs, merge parents, equality of
the test tree with the checked head, the PR run's linked head and base,
attempts and the five required jobs on the PR and edge push. One unique
run per context is required. The check samples again before returning.
A changing, pending or ambiguous observation cannot pass. An unavailable
input exits 1. A completed negative comparison exits 2. Require exit 0
and a verified receipt. This establishes a point-in-time observation.
GitHub's run association is not a signed attestation of worker contents.
A separate host must enforce current protection rules, independent review,
and a final head and base check before taking any action.

For a completed two-parent merge use the separate
[historical check](language-checkpoints.md#optional-git-pilot).

## Search a pinned commit

Requires Git, Python 3.11+ with SQLite support, an absolute path to a
trusted Ptah executable, and ripgrep on the trusted host PATH. Run from
the repository root. The tool reads selected regular Git blobs by object
ID. It ignores uncommitted changes. Use only public or otherwise authorized
files. The example selects exact Markdown bytes.

    rev=$(git rev-parse HEAD)
    python3 -I tools/ptah_find.py pin "$rev" README.md > baseline.cp 2> seal.txt

Check the command succeeded. Store the printed SHA-256 seal independently
with the reviewed revision, file selection and policy. For later runs
supply that trusted seal. Generating a fresh reference from a candidate
at search time defeats the purpose of the comparison.

Independently pin the binary SHA-256 from the reviewed installation in
`ptah_sha256`. Use a standalone executable up to 64 MiB and a baseline up
to 64 KiB. Only a private copy of the digest-checked bytes runs. The host
must supply a trusted temporary directory that permits execution. Keep
the loader, libraries and ripgrep trusted separately. CRLF and LF terminators are removed only in displayed matches.

    python3 -I tools/ptah_find.py find "$rev" README.md --binary "$ptah" \
        --binary-sha256 "$ptah_sha256" --baseline baseline.cp --seal "$trusted_seal" --literal 'checkpoint'

The pin binds commit, file paths, modes, blob IDs, raw SHA-256 and search
stream hashes. Ptah compares the selected evidence using retain. Only after
verification does ripgrep receive those same in-memory bytes for literal
search. Its JSON response includes an input receipt even for zero matches.
The receipt covers the inputs. It cannot certify semantic truth, result
completeness, query intent or the accuracy of the external searcher.
Epochs 1 and 2 identify the two comparison stages, not wall time.
A new commit needs a new approved pin even if the selected files match.

Use the same commands for UTF-8 JSON or JSONL. Whitespace and line order
are significant. File selections are limited to 64 paths and 4 MiB total.
No directory traversal, symlinks, worktree fallback or unbounded scans.

For a **trusted, self-contained SQLite snapshot committed to Git**, select
one database file and pass `--table NAME` on both commands. Use a standalone
snapshot in rollback journal format, never a live WAL database. The tool
queries one ordinary table on an in-memory copy with query-only mode.
It hashes the raw database and a separate sorted typed row stream, including
column names, duplicate rows, NULLs, blobs and exact float representations.
Numbers and text remain distinct. The first searchable line is the header,
then sorted rows. A raw byte change still invalidates the pin. There is no
arbitrary SQL interface. This is not a sandbox for hostile database files.

## Optional investigation

[The Boros experiment](../experiments/commit_triage/README.md) prioritizes
additional reference scans. It cannot skip a required job, issue a receipt,
modify the repository or approve a merge.
