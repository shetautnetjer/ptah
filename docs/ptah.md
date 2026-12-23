# PTAH-01 · Executable claims

Use this experimental C++20 operator when a harness needs to check a typed claim against a trusted current snapshot. It returns a verdict and a receipt describing the evidence used. Action authorization remains a separate SDK decision.

## Verify one claim

```cpp
#include "adi/ptah.hpp"
using namespace adi;
using namespace adi::ptah;

int main() {
    Claim c{"read", {"asset", "read", "registry"}, "granted", TypedValue{true}, {}};
    Observation o;
    o.subject_id = "asset";
    o.permission_scope = "read";
    o.provenance.source = "registry";
    o.provenance.revision = "12";
    o.uncertainty.abstained = false;
    o.fields["granted"].data = true;

    Heads heads{{c.key, Head{12}}};
    Report first = verify({c}, heads, {o});
    heads[c.key].revision = 13;
    Report second = verify({c}, heads, {o});
    return first.at("read").verdict == Verdict::verified &&
           second.at("read").verdict == Verdict::deferred &&
           invalidated(first, second).contains("read") ? 0 : 1;
}
```

The operator compares the exact variant, unit and precision. Counterevidence of the same type yields `refuted`. A schema mismatch, unresolved evidence or unavailable observation yields `deferred`. Predictions and recalled records cannot settle a claim. The caller must explicitly mark an observation as non-abstaining. Generation, attempt and epoch must match the authoritative head.

Each claim can name previous claims in `requires_verified`. Build that list from the dependencies observed for the current execution. Supply the claims in dependency order. Unknown, forward, repeated and cyclic references are rejected. A failed prerequisite defers its dependents. Receipts include the prerequisite receipts, source, subject, scope, generation, revision, field, expected and observed typed values, evidence kind and optional upstream content digest. A changed revision invalidates the affected receipts even if the answers stay equal.

Run verification against every new snapshot, then compare the two reports with `invalidated`. A receipt is a deterministic change detector. The caller authenticates sources, pins current heads and branches, validates upstream digests, checks trace completeness and owns storage. A coordinated stale snapshot and stale head can pass. Timestamps alone carry no authority. This prototype scans each claim over the observation set and has no persistent cache or general language parser.

## Batch front end

Each line of standard input contains five tab-separated fields. They are subject ID, permission scope, expected source, trusted head revision, and a list of observations. Separate observations with semicolons. Within one observation use comma-separated subject, scope, source, revision, settlement state and value. Use ASCII letters, digits, dots, underscores, slashes or hyphens in identifiers. Use positive decimal revisions with no leading zero. Use 0 for an unknown head and a dash for an empty observation list.

```sh
printf 'asset\tread\tregistry\t12\tasset,read,registry,11,settled,deny;asset,read,registry,12,settled,allow\n' | build/ptah-verify
```

The result is `allow`, `deny` or `defer`. One line gives one result. Only a settled, exact-head value from the right source in the right scope can resolve. A newer matching observation, conflicting evidence or pending settlement at the head defers the decision. This wire format assumes a single already-authenticated run and direct observations. Use the C++ interface for mixed evidence kinds. Never send model predictions through this direct-observation format.

For a second direct source, use `--corroborate` with the same five fields. Require both the named primary authority and the separate source `witness` to settle the same subject, scope and head independently. Both must agree, including when the verdict is deny. Missing, stale or contradictory evidence yields defer. A single record cannot fill both roles. This mode assumes independent, authenticated collection on a shared revision clock. A source name supplied by an untrusted sender establishes no identity. Replacing both records or lying about the trusted head can still defeat this check.

Use `--text` and a sixth tab-separated expected label for string claims. The result is `verified`, `refuted` or `defer`. Labels follow the identifier alphabet. The Python adapter hashes structured inputs and arbitrary output labels before framing them.

## LANG replay

The bridge follows the LANG-12 function-test schema. A separate runner supplies observations. No fixture code executes in the bridge. For example, save the following arrays as `claims.json` and `results.json` respectively.

```json
[{"fn":"render","args":{"width":32},"expected":"ready"}]
```

```json
[{"fn":"render","args":{"width":32},"revision":2,"observed":"ready"}]
```

```sh
python3 tools/ptah_lang.py build/ptah-verify claims.json results.json --head 2
```

The adapter returns a JSON array in input claim order. It exits successfully only for a nonempty set of verified claims. An observed mismatch, missing result or obsolete revision fails the gate. Use trusted JSON generated by the runner for the single measurement source.

LANG-01's SDK evidence review (9723b7f) also supplies the Bellman edge-kind checks. An omitted kind retains the legacy observed default. Declare model suggestions explicitly as predicted. A supplied unknown kind is filtered, and non-string kinds fail parsing. The dependency tests exercise the LANG-17 finding that changing branches requires replacing read sets.

## Regression checks

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
python3 tests/ptah_regression.py build/ptah-verify
```

The GitHub Actions workflow exercises GCC Release and Clang Debug with address and undefined behavior sanitizers on the latter. The fixtures run offline after checkout. The workflow tests an installed CLI and synthetic records without access to the research repository.
