# PTAH-18 · What survived a change?

A new test can catch a mistake while silently losing a previous catch. A total
score can hide that trade. Preserve the identity of each protected decision
and each behavior that must survive. These checks draw on the
[AYA-EVOLVE studies](https://github.com/shetautnetjer/cognitive-harness-research/blob/main/findings/AYA-EVOLVE-03.md).

## One typed observation

The host can add these lines to a contract 3 output named `release` with
its own derivation. The first line pins the reference to a value selected
outside the candidate. The second line checks the replay against it.

    require release original bool prior read baseline held true
    require_equal release retained bool next read replay held prior read baseline held

A missing reference, a predicted observation or an unsettled replay blocks
the yield. A missing boolean cannot silently become false. Without the first
line, two equally wrong observations could pass. See the
[contract format](inventories.md#comparing-restored-behavior-with-a-reference).
Run `python3 -I tests/require_equal.py build/ptah` for complete synthetic inputs.

## A set of observations

Link the installed C++20 target `Ptah::core`. The following example shows
the two checks independently. A successful retention check does not request
a rollback.

```cpp
#include <adi/checkpoint.hpp>

int main() {
    using namespace adi::ptah;
    const Checkpoint prior{1, "registry-A", {{"case-7/held", "true"}}};
    const Checkpoint trial{2, "registry-B", {
        {"case-7/held", "true"}, {"case-9/output", "blue"}}};
    const auto kept = check_retention(prior, trial, 2, "registry-B");
    if (kept.verdict != Verdict::verified) return 1;

    // Fresh observations after an external restore.
    const Checkpoint replay{3, "registry-A", {{"case-7/held", "true"}}};
    const auto restored = check_rollback(prior, replay, 2, 3);
    return restored.verdict == Verdict::verified ? 0 : 2;
}
```

For retention, supply the protected baseline and the observed candidate.
Each pinned ID must still have identical bytes. Additions are permitted.
The three-argument form requires the original registry identity. To verify
a planned upgrade, supply an independently pinned target identity as the
fourth argument. Never read this pin from the candidate itself. The accepted
registry identity is bound into the receipt.
For rollback, supply the complete original checkpoint and the post-restore
observations. The registry identity and full record set must match.
In both cases the host independently supplies the current epoch. Retention
requires a positive baseline epoch before the current epoch. Rollback also
requires a trial epoch strictly between them. The observed epoch must equal
the current epoch.

A checkpoint needs a nonempty registry identifier and nonempty records with
unique, nonempty IDs and nonempty values. Use a content-bound registry identity.
Use stable, canonical bytes including any type, schema or unit that matters.
Encode empty values explicitly. Avoid process-specific addresses. Input order
does not affect the receipt. The receipt covers the mode, epochs, registry
identities and all records including additions.

| Evidence | Result |
|---|---|
| Valid match | Verified with receipt |
| Stale epoch, duplicate, malformed or missing record | Deferred, empty receipt |
| Changed protected value, wrong registry or extra restored ID | Refuted, empty receipt |

## Boundary

The SDK compares the evidence supplied by the host. These functions do not
authenticate a source, read a registry, run a recovery action or authorize
a deployment. Keep the reference and monotonic clock outside the candidate.
Use independently checked inventories when collecting the inputs. Revalidate
before acting if concurrent writers can change them. A host that omits a
protection from both snapshots has left it outside the check.
