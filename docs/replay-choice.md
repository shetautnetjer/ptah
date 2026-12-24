# Choosing between observed alternatives

A host can avoid another agent call when a bounded deterministic comparison
identifies a unique candidate. Include `adi/replay_choice.hpp` and link
`Ptah::core`. Pass a trusted baseline, independently required candidate names,
fresh per-candidate observations and the current epoch to `choose_replay`.
Keep the registry, record IDs and epoch consistent. Use at least two candidates.
An exact single match returns its name. Multiple matches are ambiguous.
Complete disagreement yields no match. Missing, stale, duplicate or extra
observations yield incomplete. Only the unique case returns a candidate.

This library function compares supplied evidence. It does not establish
authenticity, modify code or authorize a merge. Preserve full observations,
replay interactions across the combined tree and check for regressions before
accepting any change. The host still owns the completeness of the alternatives
and the choice of discriminating inputs.
