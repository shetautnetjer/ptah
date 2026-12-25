"""Reject incomplete native CTest discovery, including missing OpenMP in its required lane."""
import json
import subprocess
import sys
from pathlib import Path

build = Path(sys.argv[1]).resolve()
required = {"ptah_revision", "ptah_replay_choice", "ptah_workspace", "ptah_conditional", "ptah_dynamic_inventory", "ptah_discovery", "ptah_trace_native", "ptah_commit_evidence", "ptah_git_evidence", "ptah_language_checkpoints", "ptah_aya_evolve_checkpoint", "ptah_typed_evidence", "ptah_parallel_ordered_batch",
            "ptah_thread_boundary", "ptah_cli_wire_regression", "ptah_frontend_regression", "ptah_contract_regression"}
if "--sqlite" in sys.argv[2:]:
    required.add("ptah_persistent")
if "--git-trace" in sys.argv[2:]:
    required.add("ptah_trace_git")
if "--openmp" in sys.argv[2:]:
    required.update({"ptah_parallel_openmp_batch", "ptah_mixed_openmp_boundary"})
result = subprocess.run(["ctest", "--test-dir", str(build), "--show-only=json-v1"],
                        text=True, check=True, capture_output=True)
actual = {t["name"] for t in json.loads(result.stdout)["tests"]}
if not required.issubset(actual):
    raise SystemExit(f"Required CTest targets absent: {sorted(required-actual)}")
print(f"Required native tests present: {sorted(required)}")
