# PTAH-33 · Resident revision verification

Link Ptah::core and include adi/revision.hpp. One RevisionSession belongs
to one host-controlled scope. It persists across calls in memory. For a
restart, use a fresh baseline or restore a separately pinned checkpoint
as described below. Keep tenants separate and never share a session
across concurrent threads. A failure leaves only historical results.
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

## PTAH-34 · Restarting a session

Call `checkpoint()` after a successful refresh. It returns canonical bytes
of the last committed state. Save a trusted, current SHA-256 pin separately.
Loading requires a fresh session of the same scope.

```cpp
adi::ptah::RevisionSession restarted(scope);
restarted.restore(bytes, latest_trusted_sha256);
auto update = restarted.refresh(current_policy, current_graph, read_inventories);
```

`restore` throws `std::invalid_argument` on pin, format, scope or table
mismatch. A refused restore leaves the session empty. A failed refresh
leaves its last committed snapshot historical. Neither successful decoding
nor reading `receipts()` proves current coverage. Never release an old
decision while retrying a failed check.

The host must bind the latest pin to the tenant, scope, verifier semantics
and generation. Pin only snapshots produced by a trusted verifier. Computing
the pin from the incoming bytes allows substitution. Accepting a previous
valid pin permits rollback. SHA-256 detects drift against a known pin but
cannot authenticate its origin. The decoder checks structure and table
consistency. It relies on that external pin for the graph-to-receipt binding.
After a verifier semantics change, start afresh or require a higher policy
version to force complete replay.

For durable storage on a local filesystem, write an immutable generation,
sync its bytes, atomically publish the file and sync the containing directory
before committing its pin in independent durable state. Serialize concurrent
publishers. A crash before publication should leave the previous generation
available. Never silently use a superseded pin. On uncertainty obtain a new
trusted baseline and reset the consumer. File I/O, crash recovery, monotonic
generation storage and consumer recovery are host responsibilities.

The first refresh after restoring rebuilds direct checks for all current
facts. Unaffected transitive receipts survive. Missing or changed facts
invalidate readers through both graphs. Authority identities stay fixed,
epochs must increase and versions cannot decrease. A version change
or `full=true` recomputes all closures. Compare the resulting table with
a cold reference under identical inputs. A delta requires a consumer
bound to the previous root. No process pointers, live inventories, command
text, execution rights or native direct-check caches are restored.

### Checkpoint format

Each field occupies one nonempty ASCII line ending in LF, maximum 64 bytes
before LF. Counts and revisions use unsigned decimal with no leading zeroes.
Identifiers follow the receipt rules. Each collection uses strictly
increasing keys. Hashes are lowercase hexadecimal SHA-256.

1. `ptah34-v1`, scope, positive epoch and PTAH-33 table root.
2. Authority count (2–32), then those authority names.
3. Policy version count (1–100,000), then each name and positive version.
4. File count (0–100,000), then each ID, digest, head, observed revision,
   receipt or a single dash, read count and read IDs.

No suffix is permitted. The edge limit is 1,000,000 across the graph.
Limit input to 128 MiB before allocating the host buffer. The pin covers
every byte including the final LF. Treat these bytes as private evidence.

### Reproduction

From this source tree use separate empty build and install directories.
The GCC lane requires OpenMP, SQLite and libgit2. The Clang lane enables
address and undefined behavior sanitizers.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPTAH_REQUIRE_SQLITE=ON -DPTAH_REQUIRE_OPENMP=ON -DPTAH_REQUIRE_GIT_TRACE=ON -DCMAKE_INSTALL_PREFIX="$PWD/install"
cmake --build build --parallel 4
python3 -I scripts/check_tests.py build --sqlite --openmp --git-trace
ctest --test-dir build --output-on-failure --no-tests=error -j3
cmake --install build
python3 -I scripts/check_installed.py "$PWD/install" --git-trace
cmake -S tests/consumer -B consumer-build -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build consumer-build --parallel 2
./consumer-build/consumer
cmake -S . -B san -DPTAH_REQUIRE_SQLITE=ON -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DPTAH_ENABLE_SANITIZERS=ON
cmake --build san --parallel 4
python3 -I scripts/check_tests.py san --sqlite
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir san --output-on-failure --no-tests=error -j3
```

## Opt-in component receipts and inventory updates

The default RevisionSession still produces PTAH-33 frames and ptah34-v1
checkpoints. ComponentSession is a separate stream with PTAH-36 frames
and ptah36-v1 checkpoints. Use component_records instead of revision_records
for the initial inventory. When switching formats, capture current inputs
again and start a new session and a matching SDK ComponentMirror. Never
infer a format from the sender or translate a stored pin.

Verified cycles are hashed as one group. Canonical member records bind
each direct witness, including internal reads. Outgoing reads bind target
IDs and their component claims. Each resulting claim binds its member ID.
Dependency-first processing avoids repeated hashing of transitive leaves.
Existing work, inventory and checkpoint limits still apply.

For each authority and the trusted host separately, retain the previously
accepted capture and its verified coverage. For the next complete capture,
use hash_records(component_changes(scope, previous, current, coverage), 1)
to build that authority's records for the new epoch. Supply the host's
independently built anchor to refresh_delta with the complete proposed
graph and a reader that returns fresh authority views on both calls.
Authenticate the latest parent and epoch outside this library. The scope
record and parent record are mandatory even for no changes. The latter
binds the prior coverage and new size. Additions and modifications use
the normal source records. A removed ID has the one-byte record "-".

The session computes its own exact difference. Only byte-identical facts
may reuse a committed digest. Disagreement, missing changes, stale versions
or a changed second read leave the previous state historical. Retry with
current pins. Never advance host history on refusal. The update coverage
commits to history and therefore differs from full-inventory coverage.
Claim receipts, table roots and deltas match a full component replay of
the same history. The graph comparison and receipt table still cost a
full scan. This only reduces inventory hashing and transport.

After restoring a checkpoint use refresh with a full inventory before
refresh_delta. Use full=true to rebuild both verification layers as well.
Always require trusted coverage and independent table pins. These checks
cannot establish that an authority captured every real compiler input.
