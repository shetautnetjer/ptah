# Ptah language v0 (candidate)
Ptah is a small evidence-programming language; it is not a general-purpose compiler, a proof of world truth, or an authorization mechanism. The CPU reference compiles/type-checks line-oriented programs and reuses the existing C++20 native evidence verifier. Inputs are separately authenticated and pinned by the caller; no program can read a file, execute shell code, mutate memory or grant permissions. All values are unitless in v0. No loops, functions, side effects, multidimensional math, multiple fields per observation key or GPU backend are selected yet. Comments start with #; statements are whitespace tokenized; ASCII, at most 256 instructions, 1,024 snapshot rows, 64 KiB per input. Identifiers allow ASCII letters/underscore first, then letters, digits, underscore, dot and hyphen; reserved keywords and __ prefix are unavailable to program symbols. Text literals use s: followed by ASCII alphanumerics and _-.:/ (max 256 token bytes). Signed i64 arithmetic defers on overflow/division by zero, bool and text only equality/inequality; integers support checked + - * / and comparisons.

## Example
Save as memory.ptah:
~~~text
ptah 1
observe count i64 dataset read ledger count
let allocation = count * 2
verify source_ready = count == 9
verify correct = allocation == 18 after source_ready
emit correct
yield allocation after correct
~~~
Save the **separately supplied trusted snapshot fixture** as current.snapshot:
~~~text
head dataset read ledger 2
obs dataset read ledger count 2 direct settled i64 9
~~~
~~~sh
ptah --check memory.ptah
ptah --run memory.ptah current.snapshot
~~~
The verified yield has value 18 and a native SHA-256 receipt. Change the observation revision to 1 without changing the authoritative head; it defers and yields null. A different settled current value may refute the assertion. The host must authenticate the head and observation source and check coverage. Values from a prediction or remembered record cannot settle an observation; stale head plus stale evidence can still mislead an untrusted caller. A valid hash is integrity only. For sensitive data do not export raw values or guessable hashes.
Syntax:
- observe NAME TYPE SUBJECT SCOPE SOURCE FIELD
- let NAME = VALUE OP VALUE
- verify NAME = VALUE CMP VALUE [after CLAIM ...]
- emit CLAIM
- yield NAME after CLAIM ...
An expression inherits the source dependencies of its operands; a verification and yield also includes the named earlier verification dependencies. No forward references. Emitted records list verdict, reason, receipt and exact program SHA-256, and a typed value only for a verified yield. Process exits 0 only if all outputs verified, 2 for any refuted/deferred output, 1 on invalid program or snapshot. --check validates syntax and types only. Receipt validity is scoped to supplied inputs, not proof of compiler correctness. Input snapshot rows have positive canonical observation revisions; head 0 means unknown. One field per key is required in this initial frontend; other field observations can defer. Separate source authentication, lifecycle, transaction-time head checks, and program approval remain obligations of the caller.

Reviewed local research candidate PTAH-04: deterministic arithmetic oracle and adversarial tests; realistic observer/ledger fixtures, independent actual code checks and user-space ADI integration are next. No automatic merge or changes to live host services.

## Host-owned output contracts (PTAH-06 candidate)
The host, not the evidence program, supplies and authenticates an independently selected contract artifact. A name such as consent_ok does not establish any predicate. The optional contract mode verifies exact typed predicates on selected observation keys and the bounded output derivation; it deliberately does not infer arbitrary program equivalence. For the preceding example:
~~~text
contract 1
output allocation i64
require allocation consent bool memory read policy consent true
require allocation nonnegative i64 dataset read ledger count >= 0
derive allocation i64 dataset read ledger count * 2
~~~
The trusted snapshot additionally supplies a pinned current memory/read/policy consent head and settled direct evidence. Then run:
~~~sh
ptah --run memory.ptah current.snapshot --contract host.contract
~~~
Every yield must be named once with the matching type and one derivation. Optional independent requirements use exact equality by default, or explicit == != and i64 < <= > >=. Derivation supports copy, or checked i64 arithmetic against a literal. The candidate program cannot reference reserved internal identifiers. All contracted yields are admitted together or withheld together; diagnostic emits may still report individual claim verdicts. Withheld values are null, and contract mode explains unsuccessful leaves with scoped source/field, status and reason. A release suppressed by another contracted output reports contract_atomic_release. Contract digest, exact snapshot digest, program digest and native typed receipts bind these read-only outputs. This is not an atomic change to the observed world, a memory-safety proof or authorization. Snapshot authentication, replay protection, capture completeness, freshness, authorized use-side revalidation and actual action permissions remain the host's responsibilities. Single-field input records and unitless v0 types remain limits. If the host permits caller-supplied replacement contracts or stale heads, verifier checks do not repair that trust boundary. Plain uncontracted --run remains an experimental read-only authoring mode, not suitable for contract-mandated consumers.

Candidate scope includes a synthetic consent tautology counterexample, incorrect arithmetic output, numeric-domain guard, conflicting/missing/stale/wrong-subject/scope observations, and all-or-none multi-yield release. Next independently qualify canonical source ownership/coverage and incremental state, before expanding language effects or deploying GPU acceleration.

## Comparing observations in host contract 3

Use [`require_equal`](inventories.md#comparing-restored-behavior-with-a-reference)
to bind two current, distinctly keyed fields of the same declared type to a
yield. This is a host clause. The program grammar remains `ptah 1`.
[Checkpoint verification](checkpoints.md) covers protected sets and exact
restoration in the C++ SDK.
