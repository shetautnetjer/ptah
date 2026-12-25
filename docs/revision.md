# PTAH-33 · Resident revision verification

Link Ptah::core and include adi/revision.hpp. One RevisionSession belongs
to one host-controlled scope. It persists across calls in memory. Restart
with a full snapshot and a new reader state. There is no disk cache of
verified outcomes. Do not serialize calls across tenants or use the same
instance from concurrent threads. A failure leaves only historical results.
The caller must block reuse until a successful refresh.

The trusted host captures a complete SourceGraph. Each key is a stable
file ID. Each SourceFact holds a SHA-256 content digest from the capture,
a positive current head, its observed revision and the set of IDs read
by that file. Zero means unknown or missing. File heads are supplied by
the host, not reconstructed from Git timestamps. The host enforces their
ordering across workspaces and must authenticate the latest policy on
every call. The session enforces strictly increasing snapshot epochs,
fixed authority identities and nondecreasing policy dependency versions.
Use new version pins when changing extraction or verification rules.

Use revision_records and hash_records on independently captured data
to construct the host's InventoryPolicy and each authority inventory.
These records commit to the scope, names, input digests, reads and
revision values. Never let the proposal set the reference. The reader
must return fresh immutable inventory snapshots, before and after
evaluation. A changed or missing authority, a mismatched dependency set
or stale policy aborts the update. This reuses Ptah's inventory checks
and native VerificationPlan. It is separate from running arbitrary
contract-3 arithmetic programs. Evidence agreement cannot prove program
correctness, completeness of the dependency extractor, or authority to
act. Hashing a caller's claimed file digest cannot authenticate file bytes.

## Invalidation

Check a new direct observation for each file. The existing indexed plan
reuses unchanged checks while membership is stable. On add/remove rebuild
that index. Compare complete records, recompute readers through the union
of prior and current edges, and digest the reachable verified leaves in
canonical order. Cycles terminate. Missing, future or stale inputs withhold
the affected closure. Removed or replaced receipts appear in invalidated.
A version change forces full replay. Set full=true to rebuild both layers
as a reference. See tests/test_revision.cpp for adversarial controls.

The host always pays the full inventory, fingerprint and table-root costs.
This is incremental verification, not constant-time mutation. Limits are
100,000 files, 1,000,000 edges, 16 million accumulated work units in
affected derivation and 100,000 output changes. Condense strongly connected
components using iterative traversal, propagate at most 64 root bits per
batch in dependency order, then hash each claim's reachable leaves in the
same canonical flat order. Charge graph visits, edge visits, reached
members, sort comparisons and each emitted claim/leaf hash update. This is
not a wall-clock or allocator guarantee; flat receipt hashing remains
quadratic on a long fully verified chain. A large graph or disjoint
replacement may hit those limits. Refuse, repartition or start a new
trusted session, never silently omit dependencies.

## Receipt transport

ASCII tokens separated by single spaces. Each line ends in LF.

    ptah33 SCOPE EPOCH PREVIOUS ROOT N
    put ID DIGEST
    drop ID
    end

The N changes appear in strictly increasing ID order. Identifiers use
1–64 ASCII letters, digits or underscore. The initial previous root is a
single dash. ROOT hashes the bytes of "ptah33 SCOPE EPOCH" and LF followed
by the entire sorted table, one "ID DIGEST" and LF per row. Hashes are
lowercase hexadecimal SHA-256. A separate SDK process validates that root
against an independent trusted pin. Consumers must also require current
coverage. Native Ptah and the cognitive SDK have overlapping C++ symbols,
so keep them in separate processes. No permissions travel over this wire.
