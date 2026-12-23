# PTAH-14 authenticated witness gate — experimental
PTAH-13 could accept a fabricated capture if a collector rewrote both value and hash. This opt-in experiment separates integrity, signer identity, agreement, current revision and one-time acceptance. It does not prove that a signer is honest or that an arbitrary program was executed.

## Build/run
Linux x86-64, GCC, CMake, OpenSSL 3+ CLI and Crypto headers, Python 3, Git; actual local fixture also requires GDB, optional bubblewrap for restricted-agent isolation. No installs or credentials requested. Use a **new directory outside all Git worktrees** for captures.

```sh
cmake -S . -B build-auth -DPTAH_BUILD_AUTHENTICATED_EVIDENCE=ON
cmake --build build-auth --parallel 2
python3 -B experiments/authenticated_evidence/test_gate.py /tmp/ptah-new-auth build-auth/ptah-auth-gate
```

An independent convenience runner builds the gate against an existing matching Ptah build: `experiments/authenticated_evidence/run.sh build /tmp/ptah-new-auth-run`. The CMake gate is off by default, not installed or exported, and has no new core dependency. The optional hosted workflow runs signed synthetic controls only, not local GDB/bubblewrap.

## Protocol
A trusted local coordinator issues a random 128-bit one-use challenge with a deadline, artifact SHA-256, increasing revision, inputs and host claim. It holds two pinned, distinct raw Ed25519 public keys (GDB and native output role). The fixed-domain canonical message binds role, challenge, artifact, revision, two uint32 inputs, observed uint32 value and capture hash. Ed25519 authenticates the exact message using OpenSSL EVP one-shot verification. Malformed, truncated, wrong-role, wrong-key, duplicate-key, stale-context or inconsistent values defer. The native gate verifies both signatures and requires agreement before calling the existing typed Ptah verifier; authenticated disagreement with the host claim is a refutation. The gate alone is stateless. The coordinator checks its own current head and deadline, atomically marks terminal decisions consumed and stores verdict/receipt in SQLite before reporting. A second concurrent/restarted caller cannot consume the same challenge twice in the same intact ledger. It does not promise exactly-once delivery after a crash, process/clock attestation, or rollback-resistant storage.

The local fixture builds four owned binaries (two saturation bounds, O0/O2), and observes SysV x86-64 unsigned parameters/result using GDB at exact function entry, then compares separate standalone stdout against a reference. Each role signs its own captured bytes digest and value. GDB auto-load/debuginfod disabled. The provided signer is a controlled test harness, not an API that accepts arbitrary agent claims. Raw captures, private keys, database, and binaries stay outside Git; test-generated ephemeral signing keys are deleted on successful completion/normal interpreter exit. No real third-party binary, host process attach, system configuration, or production service.

## Trust boundary and counterexamples
One authorized signer lying while the other reports the actual output causes defer; two authorized signers colluding can still fabricate agreement. The public verifier must receive trusted pins/head/challenge from outside the untrusted agent. Key files, ledger, and coordinator in this experiment are under the same host account. Bubblewrap qualifies a restricted child that cannot see the owned test keys/ledger, cannot write the read-only export, and whose forged copy fails verification; it does not constrain other unrestricted same-user processes or prove separation of independent hardware/OS principals. Host control, compromised coordinator, key theft, rollback or clock manipulation remain out of model. A deployment needs separate least-privilege capture principals and independently protected key/ledger access, source/runtime binding and head acquisition; no automatic approval, merge, memory deletion, or execution authority follows from a receipt.
