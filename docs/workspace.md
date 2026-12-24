# Pinning C++ worktree indexes

Use one `adi::ptah::WorkspaceIndex` per trusted process. The host selects which
files to capture and verifies the capture is consistent. Assign separate keys to
each repository and linked worktree, even if their HEADs coincide. Include dirty
content in the revision identifier. The revision is an opaque label.

```cpp
#include "adi/workspace.hpp"
using namespace adi::ptah;
WorkspaceIndex index;
WorkspaceKey a{"repo-id","a"}, b{"repo-id","b"};
auto first = index.publish(a, {}, "capture-1", {{"a.cpp", {"int x;"}}});
// Only share after the host has checked that B has the same files as A.
if (first && index.fork_view(b, a, first)) {
    auto before = index.pin(b);
    if (before) {
        auto after = index.publish(b, before, "capture-2", {{"a.cpp", {"int y;"}}});
        if (after) {
            auto sample = after->find("int y"); // matches and elapsed lookup time
        }
    }
}
```

Pin once per read operation. The view keeps that capture alive across updates
and deletion. Recheck the token before using results for a new decision. An
empty expected token permits creation only when the key is absent. A rejected
update returns an empty view. Recapture after a race. Forking creates a distinct
token even if two worktrees share the immutable literal index. A changed
capture rebuilds its index. Memory follows live captures and pinned readers.

The host owns disk access, refresh, access control, file filtering, and cleanup.
No watcher or cross-process service is installed. Rebuild and check the proposed
combined tree separately. Passing branches can interact. Search timing excludes
capture, construction, and downstream verification.

## Reproduce

Build the CMake target `test_workspace` and run
`ctest --test-dir build -R ptah_workspace --output-on-failure`. The test explores
the six legal orders of two read-then-publish actors, then checks old tokens
after removal and recreation and races eight writers from the same capture.
This bounded model covers API-level schedules. It cannot establish correctness
of arbitrary C++ code or filesystem snapshots.
