"""Standalone and contract-bound checkpoint guards."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

EXE = Path(__file__).resolve().parents[1]/"build"/"ptah"
if __name__ == "__main__" and len(sys.argv)>1 and not sys.argv[1].startswith("-"):
    EXE = Path(sys.argv.pop(1)).resolve()
A, B = "a"*64, "b"*64
ITEM = "record keep bool false\nrecord count i64 0\nrecord key text s:stable\n"
ADD = "record added text s:new\n"
RETAIN = "ptah 1\nretain kept\nemit kept\n"
RESTORE = "ptah 1\nrollback restored\nemit restored\n"


class TestGuards(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.put("base", "checkpoint 1 1 "+A+"\n"+ITEM)
        self.put("snapshot", "")

    def put(self, name, text):
        (self.root/name).write_text(text)

    def run_cli(self, args, code):
        result = subprocess.run([EXE, *args], cwd=self.root, capture_output=True,
                                text=True, timeout=10)
        self.assertEqual(result.returncode, code, result)
        if code == 1:
            self.assertFalse(result.stdout)
            return
        row = json.loads(result.stdout)
        self.assertEqual(len(row["receipt"]), 64 if code == 0 else 0)
        if code == 2:
            self.assertIsNone(row["value"])
        return row

    def exercise(self, program=RETAIN, body=ITEM, registry=A, epoch=2,
                 mode="--retain", current=2, target="same", code=0, extra=()):
        self.put("p", program)
        self.put("next", f"checkpoint 1 {epoch} {registry}\n"+body)
        return self.run_cli(["--run", "p", "snapshot", *extra, mode, "base", "next",
                             str(current), target], code)

    def test_watch(self):
        program = "ptah 1\nwatch stable\nemit stable\n"
        item = "record config text s:file:absent\nrecord flag text s:env:v" + A + "\n"
        self.put("base", "checkpoint 1 1 "+A+"\n"+item)
        def run(body, code=2, **kwargs):
            return self.exercise(program, body, mode="--watch", code=code, **kwargs)
        watched = run(item, 0)
        self.assertEqual(watched["receipt"], run(item, 0)["receipt"])
        for body in (item.replace("absent", "v"+B), item.replace("env:v"+A, "env:absent"),
                     item.replace("env:", "file:"), item.replace(A,B)):
            self.assertEqual(run(body)["verdict"], "refuted")
        for body in (item.replace("absent", "unknown"), item.splitlines()[0]+"\n",
                     item+ADD, item.replace(A, "abc"), item+item):
            self.assertEqual(run(body)["verdict"], "deferred")
        run(item, current=3)
        run(item, code=1, target=A)
        self.exercise(program, item, code=1)
        self.exercise("ptah 1\nwatch g\nverify x = 1 == 1\nemit x\n",item,code=1)
        self.put("base", "checkpoint 1 1 "+A+"\n"+ITEM)
        self.assertEqual(run(ITEM)["verdict"], "deferred")
        self.assertEqual(run(ITEM)["reason"], "incomplete_watch")

    def test_retention(self):
        normal = self.exercise()
        self.assertNotEqual(normal["receipt"], self.exercise(body=ITEM+ADD)["receipt"])
        self.assertEqual(self.exercise(registry=B, code=2)["reason"], "registry_mismatch")
        self.exercise(registry=B, target=B)
        self.exercise(epoch=1, code=2)
        self.exercise(current=3, code=2)
        for data in (ITEM.replace("false","true"), ITEM.replace("i64 0","text s:0"),
                     ITEM+ITEM, ADD, "", ITEM.replace("count","other")):
            self.exercise(body=data, code=2)
        for data in (ITEM.replace("false","0"), ITEM.replace("i64 0","i64 -0"),
                     ITEM.replace("s:stable","s:"), ITEM+"malformed\n"):
            self.exercise(body=data, code=1)

    def test_rollback(self):
        def restore(code=0, data=ITEM, trial="2", registry=A):
            return self.exercise(RESTORE, data, registry, 3, "--rollback", 3, trial, code)
        restore()
        restore(2, ITEM+ADD)
        restore(2, registry=B)
        restore(2, trial="1")
        restore(2, trial="3")
        restore(1, trial="02")
        self.exercise(program=RESTORE, code=1)
        self.exercise(program=RETAIN, mode="--rollback", target="2", code=1)

    def test_guard_coverage(self):
        for text in ["retain x\nverify y = true == true\nemit y",
                     "retain x\nrollback y\nemit x", "retain x\nverify x = true == true\nemit x",
                     "verify x = true == true\nrollback y\nemit y",
                     "retain x\nlet y = 1 + 2\nverify t = true == true\nyield y after t"]:
            self.put("p", "ptah 1\n"+text+"\n")
            self.run_cli(["--check", "p"], 1)
        self.put("p", RETAIN)
        self.run_cli(["--run", "p", "snapshot"], 1)
        self.exercise(program="ptah 1\nverify yes = true == true\nemit yes\n", code=1)

    def test_contract(self):
        program = ("ptah 1\nretain kept\nobserve x i64 item read db count\n"
                   "verify y = x == 2 after kept\nyield x after y\n")
        data = {"H":"head item read db 1", "O":"obs item read db count 1 direct settled i64 2"}
        members = "".join(f"member {k} {hashlib.sha256(v.encode()).hexdigest()}\n" for k,v in data.items())
        self.put("snapshot", "".join(f"record {k} {v}\n" for k,v in data.items()))
        self.put("policy", "contract 3\ncoverage 2\nauthority alpha\nauthority beta\n"
                 "dependency binary 1\n"+members+"output x i64\nderive x i64 item read db count copy\n")
        for key in ("alpha", "beta"):
            self.put(key+".inventory",f"inventory {key} 2\ndependency binary 1\n"+members)
        args = ["--contract","policy","--inventories",".","--workers","1"]
        good = self.exercise(program, extra=args)
        self.assertEqual(good["value"], 2)
        self.assertNotEqual(good["receipt"], self.exercise(program, ITEM+ADD, extra=args)["receipt"])
        self.exercise(program, ADD, extra=args, code=2)
        self.exercise(program, epoch=3, current=3, extra=args, code=1)
        self.put("alpha.inventory","unavailable alpha\n")
        self.exercise(program, extra=args, code=2)


if __name__ == "__main__":
    unittest.main(verbosity=2)
