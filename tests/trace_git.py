"""Native git trace fixture. No network, forge or external search process."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest

BIN = Path(__file__).resolve().parents[1]/"build"/"ptah-trace"


class Trace(unittest.TestCase):
    def test_history(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            def git(*args):
                return subprocess.check_output(["git","-C",repo,*args],text=True).strip()
            def commit(label):
                git("add","-A")
                git("-c","user.email=test@example.invalid","-c","user.name=Local",
                    "-c","core.hooksPath=/dev/null","-c","commit.gpgSign=false","commit","-qm",label)
                return git("rev-parse","HEAD")
            git("init","-q")
            (repo/"config file").write_text("stable\n🔮 old\n")
            (repo/"model").write_text("consumer\n")
            (repo/"spare").write_text("unrelated\n")
            (repo/"binary").write_bytes(b"old\x00")
            (repo/"link").symlink_to("config file")
            (repo/"-").write_text("before")
            base = commit("base")
            (repo/"config file").write_text("new")
            head = commit("change config")
            (repo/"config file").rename(repo/"moved")
            moved = commit("rename")
            (repo/"-").write_text("after")
            dash = commit("literal dash")
            (repo/"model").write_text("uncommitted\n")
            def call(*args, fail=False):
                r = subprocess.run([BIN,*args],capture_output=True,timeout=10)
                if fail:
                    self.assertNotEqual(r.returncode,0)
                    self.assertFalse(r.stdout)
                    return
                self.assertEqual(r.returncode,0,r.stderr)
                row = json.loads(r.stdout)
                body = r.stdout.split(b',"report":',1)[1].rstrip()[:-1]
                self.assertEqual(row["report_sha256"],hashlib.sha256(body).hexdigest())
                return row["report"]
            result = call("find",repo,base,"old","uncommitted","🔮","ld")
            self.assertEqual(result["excluded"],["binary","link"])
            a,b,c,d = [r["matches"] for r in result["results"]]
            self.assertEqual(a,[dict(path="config file",line=2,column=6,text="🔮 old")])
            self.assertEqual((len(b),len(c),len(d)),(0,1,1))
            call("find",repo,"HEAD","old",fail=True)
            call("find",repo,head,"",fail=True)
            ledger = repo/"review.trace"
            spec = (f'trace 1 {base}\nfact rule "config file"\ntest rule rule_unit\n'
                    'fact decision model\nneeds decision rule\nuse decision worker run-71\n'
                    'test decision integration\nfact unaffected spare\n')
            ledger.write_text(f'trace 1 {moved}\nfact literal "-"\nfact derived -\nneeds derived literal\n')
            diff = call("impact",repo,moved,dash,ledger,hashlib.sha256(ledger.read_bytes()).hexdigest())
            self.assertEqual([x["fact"] for x in diff["invalidated"]],["literal","derived"])
            self.assertFalse(diff["unmapped_paths"])
            ledger.write_text(spec)
            seal = hashlib.sha256(ledger.read_bytes()).hexdigest()
            trace = call("impact",repo,base,head,ledger,seal)
            self.assertEqual(trace["retained"],["unaffected"])
            self.assertEqual(trace["consumers"],[dict(consumer="worker",run="run-71")])
            self.assertEqual(trace["rerun"],["integration","rule_unit"])
            self.assertEqual(trace["invalidated"][1]["via"],["rule"])
            self.assertFalse(trace["coverage_gap"])
            delta = call("impact",repo,base,moved,ledger,seal)
            self.assertEqual(delta["unmapped_paths"],["moved"])
            self.assertEqual(delta["invalidated"][0]["reason"],"missing_evidence")
            self.assertTrue(delta["coverage_gap"])
            call("impact",repo,head,moved,ledger,seal,fail=True)
            ledger.write_text(spec.replace("needs decision rule\n",""))
            call("impact",repo,base,head,ledger,seal,fail=True)
            for row in ['use rule "reader"run', "needs rule decision","use fake worker run","test rule rule_unit","fact rule model"]:
                ledger.write_text(spec+row+"\n")
                call("impact",repo,base,head,ledger,hashlib.sha256(ledger.read_bytes()).hexdigest(),fail=True)


if __name__=="__main__":
    if len(sys.argv)>1 and not sys.argv[1].startswith("-"):
        BIN = Path(sys.argv.pop(1)).resolve()
    unittest.main()
