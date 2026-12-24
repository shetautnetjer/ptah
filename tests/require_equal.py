"""Contract 3 must compare two current observations even if the program does not."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

EXE = Path(sys.argv.pop(1)).resolve()
PROGRAM = """ptah 1
observe release i64 report read runner score
observe other i64 report2 read runner score
verify tautology = true == true
yield release after tautology
yield other after tautology
"""
OUTPUT = """output release i64
derive release i64 report read runner score copy
output other i64
derive other i64 report2 read runner score copy
"""
EQUALITY = "require_equal release restored text next read candidate digest prior read baseline digest"


class ContractEquality(unittest.TestCase):
    def exercise(self, *, kind="text", left="s:ok", right="s:ok", revision=7,
                 state="direct settled", epoch=7, omit=None, extra=None,
                 clause=None, legacy=False, version=4, workers=1, code=0, contract2=False):
        records = {
            "H": "head report read runner 1",
            "O": "obs report read runner score 1 direct settled i64 9",
            "J": "head report2 read runner 1",
            "P": "obs report2 read runner score 1 direct settled i64 10",
            "L": "head next read candidate 8",
            "V": f"obs next read candidate digest 8 direct settled {kind} {left}",
            "R": "head prior read baseline 7",
            "W": f"obs prior read baseline digest {revision} {state} {kind} {right}",
        }
        if omit:
            del records[omit]
        if extra:
            records["X"] = extra
        if clause is None:
            clause = EQUALITY.replace(" text ", f" {kind} ")
        members = "".join(f"member {k} {hashlib.sha256(v.encode()).hexdigest()}\n"
                          for k, v in records.items())
        contract = (f"contract 3\ncoverage {epoch}\nauthority reference\nauthority replay\n"
                    f"dependency package 4\n{members}")
        if legacy:
            contract = "contract 1\n"
        if contract2:
            contract = f"contract 2\ncoverage {epoch}\n{members}"
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / "program").write_text(PROGRAM)
            (root / "policy").write_text(contract + OUTPUT + clause + "\n")
            (root / "input").write_text("".join(f"record {k} {v}\n" for k, v in records.items()))
            for host in ("reference", "replay"):
                dep = 4 if host == "reference" else version
                (root / f"{host}.inventory").write_text(
                    f"inventory {host} {epoch}\ndependency package {dep}\n{members}")
            args = [EXE, "--run", "program", "input", "--contract", "policy"]
            if contract2:
                args.extend(["--epoch", str(epoch)])
            elif not legacy:
                args.extend(["--inventories", ".", "--workers", str(workers)])
            result = subprocess.run(args, cwd=root, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, code, result)
        if code == 1:
            self.assertFalse(result.stdout)
            return []
        rows = [json.loads(line) for line in result.stdout.splitlines()]
        self.assertTrue(rows)
        if code == 0:
            self.assertEqual([r["value"] for r in rows], [9, 10])
            self.assertTrue(all(r["verdict"] == "verified" and r["receipt"] for r in rows))
        else:
            self.assertTrue(all(r["value"] is None and not r["receipt"] for r in rows))
        return rows

    def test_capabilities(self):
        caps = json.loads(subprocess.check_output([EXE, "--capabilities"]))
        self.assertIn("require_equal", caps["contract3_clauses"])

    def test_rollback(self):
        first = self.exercise()
        self.assertEqual(first, self.exercise(workers="auto:4"))
        self.assertNotEqual(first[0]["receipt"], self.exercise(epoch=8)[0]["receipt"])
        self.assertNotEqual(first[0]["receipt"],
                            self.exercise(left="s:new", right="s:new")[0]["receipt"])
        stopped = self.exercise(left="s:wrong", code=2)
        self.assertEqual(stopped[1]["reason"], "contract_atomic_release")
        self.assertIn("counterexample", [b["reason"] for b in stopped[0]["blockers"]])

    def test_typed(self):
        for kind, value, other in (("bool", "false", "true"), ("i64", "0", "-1")):
            self.exercise(kind=kind, left=value, right=value)
            self.exercise(kind=kind, left=value, right=other, code=2)
            self.exercise(kind=kind, left=value, right=value, omit="W", code=2)
        self.exercise(clause=EQUALITY.replace("text", "i64"), code=2)

    def test_independent_checks(self):
        self.assertEqual(self.exercise(code=2, version=5)[0]["reason"], "dependency_changed")
        for role in ("L", "R", "V", "W"):
            self.exercise(omit=role, code=2)
        for rev in (6, 8):
            self.exercise(revision=rev, code=2)
        for state in ("remembered settled", "direct pending", "predicted settled"):
            self.exercise(state=state, code=2)
        self.exercise(extra="obs prior read baseline digest 7 direct settled text s:other", code=2)
        self.exercise(extra="obs next read candidate digest 8 direct settled text s:other", code=2)

    def test_aya_evolve_protected_and_restored(self):
        # Independent host pin catches a co-changed reference and candidate.
        pinned = EQUALITY + "\nrequire release original text prior read baseline digest s:ok"
        self.exercise(clause=pinned)
        self.exercise(clause=pinned, left="s:wrong", right="s:wrong", code=2)
        self.exercise(clause=pinned, epoch=9)
        # One mismatch must withhold even a separate, correctly derived yield.
        multi = pinned + "\nrequire_equal other decision i64 report read runner score report2 read runner score"
        blocked = self.exercise(clause=multi, code=2)
        self.assertEqual(blocked[0]["reason"], "contract_atomic_release")
        self.assertIn("counterexample", [b["reason"] for b in blocked[1]["blockers"]])

    def test_malformed(self):
        self.exercise(legacy=True, code=1)
        self.exercise(contract2=True, code=1)
        for clause in (EQUALITY.replace("prior read baseline", "next read candidate"),
                       EQUALITY + "\n" + EQUALITY, EQUALITY + " extra",
                       EQUALITY + "\nrequire release restored i64 report read runner score 9",
                       "require release restored i64 report read runner score 9\n" + EQUALITY):
            self.exercise(clause=clause, code=1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
