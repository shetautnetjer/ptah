# Decisions

2026-12-23 UTC · Khamani approved public dedicated Ptah repository with project foundation, protected main and an edge integration branch, tests and release CI. Preserve cognitive-sdk and LANG-01 histories; initial source copied from exact public SDK revisions. Do not duplicate unrelated private ADI source or change existing license. Ptah owns future standalone proposals; SDK integration will be a separate compatibility-reviewed change.

Use strict PR-only main with real required native/record/packaging checks and no bypass or force pushes. Edge is integration, not production. Release CI builds and checks tagged artifacts; first publish/tag requires explicit release acceptance; no automatic production deployment. A test pass is evidence within its fixture scope, not a proof of all programs.

2026-12-23 · PTAH-17 candidate for Khamani's review. Keep the original verify and invalidated interfaces. Reuse the bounded worker library and evaluate a fixed graph by dependency depth. Use a separate plan per trust boundary. No persistent cache, automatic release or mandatory change to older contracts. Fall back to full verification on unexpected divergence. Changes to inspect must be mirrored in fingerprint and reference parity tests.

2026-12-23 · Prepublication review: use a macro-neutral thread batch for the compiled core and inventory SDK; preserve explicit legacy OpenMP consumer behavior. Gate the include boundary in native CI and retain parity/exception tests. Mixed OpenMP flags across translation units using the legacy backend header remain unsupported. Keep the prior experiment checkpoints and distinguish local repair from hosted acceptance.

2026-12-23 · Review finding follow-up: isolate legacy OpenMP function/template linkage across independently compiled consumers and verify both in one linked regression. Retain the macro-neutral core and shared worker implementation. External inline definitions still must not capture different per-TU facilities. Keep bool/void rejection in the common worker core rather than duplicating guards. Strengthen coverage and dependency tests without weakening prior gates.

## PTAH-18 · 2026-12-23
Use a contract 3 obligation for typed observation equality. Keep the program
grammar and older contracts unchanged. Use a separate installed checkpoint
header in Ptah::core to compare complete host-supplied record sets. Check
individual identities rather than aggregate scores. Additions are permitted
only for retention. Require an exact registry and exact membership after a
rollback. Both cases require a fresh epoch and return a receipt only on
success. The host owns baseline selection, authority, isolation and actual
restoration. No change to the Cognitive SDK adapter or release version.

Review of PR #6 identified unplanned registry replacement as a risk even
when all protected outputs match. Default retention to the original registry.
For a planned upgrade require an independent target pin from the host.
Rollback always requires the original identity.

## PTAH-19 · 2026-12-23
Use one leading checkpoint claim with host-selected inputs. Reject outputs
that bypass it. Preserve older programs and the native checkpoint API.
Use separate installed processes for the SDK to avoid overlapping headers
and symbols. The Git pilot checks evidence only and has no write path.

## PTAH-20 · 2026-12-23
Check both live refs and the test merge tree before accepting PR evidence.
Bind an independently sealed selection of Git blobs to a Ptah receipt before
literal search. Keep Git, SQLite and ripgrep in the host. Optional Boros
ranking cannot skip deterministic checks. Revert these tools independently
of the language if the host assumptions change.

## PTAH-21 · 2026-12-23
Keep the C++ index and impact library independent of Git. Use optional
libgit2 for immutable tree reads. Reuse VerificationPlan for invalidation.
Pin the reviewed ledger independently of the candidate. Report consumers
from recorded usage only. Changed evidence triggers rechecking.
Coverage gaps require investigation. No automatic test skipping or execution.

## PTAH-22
Keep compiler prerequisites separate from positive execution counts and
host-identified reads. Unobserved consumers remain unknown. Retain every
mandatory test. The analysis tool runs only an explicitly trusted baseline.

## PTAH-23
Treat observed accesses as advisory. Require broad replay on unmapped
changes. Restrict this comparison to fixed builds and runtime inputs.
Future trials should measure failed file lookups and conditionally
inactive dependencies. No permission to narrow mandatory CI.

## PTAH-24
Record explicit absence separately from an unknown dependency. Capture
only scoped, synthetic test inputs. Distinguish output changes from bugs.
Keep deterministic guards and full CI. No learned override or promotion.

PTAH-25 uses an exact inventory for watch and a distinct receipt domain. Retention still permits additions.

## PTAH-27 · Workspace search

Use an optional C++ host library over LiteralIndex. Pin immutable views by repository and worktree. Compare exact view tokens on updates. Filesystem capture and merge checks stay with the caller. No language syntax change.

## PTAH-28

Keep SQLite optional and outside the verifier core. Reject stale generations and reuse. Treat incomplete exploration as an error.

## PTAH-29

Keep bounded evidence selection in the native host library. Compare complete alternatives and abstain on ambiguity. No grammar or permission change.

## Persistent search query reuse

Reuse the per-connection SQLite statements. Keep the generation check and
query in the same read transaction. Release cursors and clear bindings on
all exits. Do not share connections or reuse query results.

## PTAH-33 · proposed

Use VerificationPlan for direct facts. Propagate changed read sets over
both graph versions and rebuild affected receipts from reachable leaves.
Revalidate pinned inventory coverage twice. Fail on excessive work,
reentrancy or authority drift. Emit a sorted delta and require an external
root pin. The in-process cache confers no source or action authority.

Retain the flat receipt grammar and resource ceiling. Share traversal by
condensing cycles and propagating bounded batches of reachability masks;
charge each emitted leaf hash and canonical sorting as well as traversal.
Do not change receipt identity or allow a larger budget on retry.

## PTAH-34 · proposed

Preserve the committed graph, receipt table, epoch, authorities and policy
versions across restarts. Require a fresh session and the latest independent
digest pin. Rebuild direct checks at first refresh. Keep the existing
PTAH-33 receipt protocol and both live inventory reads. Storage durability,
pin freshness and consumer recovery belong to the host. No grammar, license
or permission change.

PTAH-35 proposes separate original pins and checked candidate inputs.
Never let model output replace a pin or waive a required evidence check.
