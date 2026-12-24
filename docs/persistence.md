# Persistent worktree search and deterministic simulation

These optional C++20 host headers extend the in-memory workspace library.
For persistence, link SQLite3 with FTS5 and the trigram tokenizer available.
Use one connection per worker and a trusted private database directory.
The database contains plain source lines. The host must restrict access,
select valid UTF-8 files and avoid indexing credentials or private data.

```cpp
#include <adi/persistent.hpp>
#include <adi/simulation.hpp>
using namespace adi::ptah;
int main() {
    PersistentIndex db("sample.db");
    WorkspaceKey k{"project-id", "worktree-id"};
    if (!db.replace(k, "", "capture-1", {{"file.cpp", {"int value;"}}}))
        return 1; // already initialized
    return db.find(k, "capture-1", "value").size() == 1 ? 0 : 2;
}
```

Supply a fresh generation for every capture, including restores. The first
write expects an empty generation. Later writes compare against the current
generation under a SQLite write transaction. The history table prevents
reuse, retaining identifiers only. Old documents are replaced in full.
Search checks the current generation in the same read transaction and
throws on a stale view. Results contain one match per line with one-based
byte columns. Printable ASCII of three or more bytes uses trigram search
and literal confirmation. Short and Unicode terms use a scan. No automatic
Git watcher, entitlement checks, source authentication or secure erase.

`simulate({2,2}, 6, replay)` enumerates the six distinct schedules of two
ordered steps each for two actors. Each callback receives actor IDs in
order, starts fresh and returns false to stop at a counterexample. Exhausting
the schedule budget throws. Bounds are 64 actors and 256 total steps.
This explores explicit calls. Internal thread interleavings and external
nondeterminism remain outside the model.

CI requires SQLite3 and checks test discovery. With SQLite3 development files installed, run
`cmake -S . -B build -DPTAH_REQUIRE_SQLITE=ON && cmake --build build --target test_persistent && ctest --test-dir build -R ptah_persistent --no-tests=error`.

## Mixed worktrees and line boundaries

The strict `replace` method rejects embedded NUL bytes and rolls back the
transaction. For mixed captures call `replace_text` and inspect both
`published` and `excluded`. It omits every document containing a NUL and
reports each omitted path, including on stale publication attempts.
An excluded path remains unverified. Other inputs must be valid UTF-8.
Like the in-memory index, persistent search removes the CR in a CRLF pair
and preserves a lone trailing CR. Refresh older generations to reindex CRLF.

## Repeated lookups

Each persistent index retains up to three prepared statements on its own
connection for the generation check, trigram lookup and literal scan.
Each lookup still starts a read transaction and checks the requested
generation. Cursors and bound arguments are released on success and on
errors. Results are never cached across lookups. Continue to use a separate
connection per worker and destroy the index before removing its database.
