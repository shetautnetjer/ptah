"""Replay LANG-12 function claims against recorded, independently measured results."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def digest(value):
    data = json.dumps(value, allow_nan=False, sort_keys=True, separators=(",", ":"))
    return hashlib.sha256(data.encode()).hexdigest()


def verify(exe, claims, measurements, head):
    """Encode structured input and output as typed text digests. Never execute a fixture."""
    by_id = {}
    for row in measurements:
        subject = digest([row["fn"], row["args"]])
        revision = row["revision"]
        if type(revision) is not int or revision < 1:
            raise ValueError("a measurement needs a positive integer revision")
        if type(row["observed"]) is not str:
            raise ValueError("observed labels must be strings")
        record = f"{subject},result,runner,{revision},settled,{digest(row['observed'])}"
        by_id.setdefault(subject, []).append(record)
    lines = []
    for claim in claims:
        if type(claim["expected"]) is not str:
            raise ValueError("expected labels must be strings")
        subject = digest([claim["fn"], claim["args"]])
        records = ";".join(by_id.get(subject, [])) or "-"
        lines.append(f"{subject}\tresult\trunner\t{head}\t{records}\t{digest(claim['expected'])}\n")
    output = subprocess.run([exe, "--text"], input="".join(lines), text=True,
                            capture_output=True, check=True).stdout.splitlines()
    if len(output) != len(lines) or set(output) - {"verified", "refuted", "defer"}:
        raise ValueError("bad verifier response")
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable")
    parser.add_argument("claims", type=Path)
    parser.add_argument("measurements", type=Path)
    parser.add_argument("--head", type=int, required=True)
    args = parser.parse_args()
    results = verify(args.executable, json.loads(args.claims.read_text()),
                     json.loads(args.measurements.read_text()), args.head)
    print(json.dumps(results))
    return 0 if results and all(x == "verified" for x in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
