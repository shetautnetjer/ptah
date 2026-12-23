"""Foundation presence and nonempty records; reviewers judge content."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
required=("AGENTS.md","PROJECT.md","STATUS.md","DECISIONS.md","PROVENANCE.md","README.md","LICENSE")
for name in required:
    p=root/name
    if not p.is_file() or not p.read_text(encoding="utf-8").strip():
        raise SystemExit(f"Missing or empty project record: {name}")
print("Foundation records present; content and acceptance require review.")
