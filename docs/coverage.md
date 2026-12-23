# PTAH-15 • Strict host coverage

Use contract version 2 when the host has a closed inventory. The host must supply the contract from a trusted source independent of the submitting agent and must pass the current positive epoch for that scope. Do not allow the submitter to choose the contract, invoke an older verifier for acceptance or select the epoch. Advance it on every membership or content change. Revalidate the head before any use of a receipt. This prototype does not sign or persist the inventory.

    ptah --run examples/budget.ptah examples/covered.snapshot --contract examples/covered.contract --epoch 7

The first two contract lines are "contract 2" and "coverage EPOCH". They are followed by one or more "member ID SHA256" lines, then normal output, require and derive declarations. Each snapshot row is "record ID" followed by a normal head or obs row. The member digest covers the ASCII tokens after the ID joined with one space and no trailing newline. Use unique stable record IDs even for equal observations. All head and observation records belong to the inventory. The host must authorize the mapping of IDs to records. A digest alone does not authenticate a witness.

The C++ check_coverage primitive checks exact membership, record digests and current epoch. The CLI computes digests directly from submitted tokens. A mismatch defers the whole batch with no value or receipt. Invalid syntax is an error. On success the covered snapshot is bound to the yield through the contract and coverage digests. The ordinary Ptah verifier still checks conflicts, revisions, values and dependencies. A coverage receipt by itself does not prove a claim.

Legacy contracts and the low-level verify API keep their existing semantics. A host that omits an authoritative record from its own pinned inventory can still approve an incomplete conclusion. The experimental authenticated witness gate is a separate component. No production authority, automatic refresh, or open-world completeness is implied.
