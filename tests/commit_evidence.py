"""Offline pre-merge and content evidence controls. Never calls GitHub."""
import importlib.util
import json
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT/"build"/"ptah"


def load(name):
    spec = importlib.util.spec_from_file_location(name,ROOT/"tools"/(name+".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


pr = load("check_open_pr")
finder = load("ptah_find")
BASE,HEAD,TEST = ("a"*40,"b"*40,"c"*40)
PIN = (7,BASE,HEAD,TEST)


class PreMerge(unittest.TestCase):
    def test_suite(self):
        run = {"repository":{"full_name":pr.m.REPO},"event":"pull_request","head_sha":HEAD,
               "head_branch":"edge","path":".github/workflows/ci.yml","status":"completed",
               "id":10,"conclusion":"success","pull_requests":[
                   {"number":7,"base":{"sha":BASE},"head":{"sha":HEAD}}]}
        jobs = [dict(name=k,status="completed",head_sha=HEAD,run_id=10,conclusion="success")
                for k in pr.m.JOBS]
        def check(pin=PIN):
            return pr.check_run(run,dict(total_count=len(jobs),jobs=jobs),pin)
        self.assertTrue(check())
        for pin in [(8,BASE,HEAD,TEST),(7,TEST,HEAD,TEST),(7,BASE,TEST,TEST)]:
            with self.assertRaises(ValueError):
                check(pin)
        for bad in ({"status":"queued"},{"run_id":11},{"head_sha":BASE}):
            with patch.dict(jobs[0],bad),self.assertRaises(ValueError):
                check()
        jobs.pop()
        with self.assertRaises(ValueError):
            check()

    def test_drift(self):
        statuses = {b+"."+k:"success" for b in ("edge","pr") for k in (*pr.m.JOBS,"workflow")}
        def sample(pin):
            return {"pin":pin},statuses
        self.assertEqual(pr.verify(EXE,PIN,sample)[0],0)
        old = iter([sample(PIN),sample((7,TEST,HEAD,BASE))])
        with self.assertRaises(ValueError):
            pr.verify(EXE,PIN,lambda _:next(old))
        for state in ("failure","skipped","cancelled"):
            statuses["pr.gcc-native"] = state
            code, row = pr.verify(EXE,PIN,sample)
            self.assertEqual((code,row["ptah"]["receipt"]),(2,""))

    def test_reject_moved_base_or_tree(self):
        def ref(name,sha):
            return dict(repo=dict(full_name=pr.m.REPO),ref=name,sha=sha)
        api = {"pulls/7":dict(number=7,state="open",draft=False,merged=False,
                               base=ref("main",BASE),head=ref("edge",HEAD),merge_commit_sha=TEST),
               "commits/main":{"sha":HEAD},"commits/edge":{"sha":HEAD}}
        with self.assertRaisesRegex(ValueError,"stale main"):
            pr.observe(PIN,api.get)
        api["commits/main"]["sha"] = BASE
        for parents,tree in ((HEAD+" "+BASE,"same"),(BASE+" "+HEAD,"different")):
            replies = iter([parents,"same",tree])
            with self.assertRaisesRegex(ValueError,"parents|tree"):
                pr.observe(PIN,api.get,lambda *_:next(replies))


class Search(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name)
        def git(*args):
            return subprocess.check_output(["git","-C",t.name,*args],text=True).strip()
        git("init","-q")
        git("config","core.autocrlf","false")
        for name,content in [("a.md","pinned\r\n"),("b.json",'{"str":"pinned"}\n'),
                             ("c.jsonl",'{"first":"one"}\n{"second":"pinned"}\n')]:
            (self.dir/name).write_bytes(content.encode())
        (self.dir/"sym").symlink_to("a.md")
        self.db = self.dir/"items.sqlite"
        con = sqlite3.connect(self.db)
        con.executescript("CREATE TABLE items(x);INSERT INTO items VALUES('pinned'),(1),('1'),(null);")
        con.close()
        git("add","a.md","b.json","c.jsonl","sym","items.sqlite")
        git("-c","user.name=Tests","-c","user.email=tests@example.invalid",
            "-c","commit.gpgSign=false","-c","core.hooksPath=/dev/null","commit","-qm","fixture")
        self.sha = git("rev-parse","HEAD")
        (self.dir/"a.md").write_text("uncommitted")
        self.pin = finder.digest(EXE.read_bytes())
        self.paths = ["a.md","b.json","c.jsonl"]

    def capture(self,paths,table=None):
        with patch.object(finder,"git",lambda *args: subprocess.check_output(
                ["git","--no-replace-objects","--literal-pathspecs","-C",self.dir,*args])):
            return finder.capture(self.sha,paths,table)

    def test_refuse(self):
        for files in (["sym"],["../outside"],["missing"],["a.md","a.md"]):
            with self.assertRaises(ValueError):
                self.capture(files)
        identity,streams = self.capture(self.paths)
        base = finder.checkpoint(identity,1)
        with self.assertRaises(ValueError):
            finder.verified_search(EXE,self.pin,base,"bad",identity,streams,"pinned")
        with self.assertRaises(ValueError):
            finder.verified_search(EXE,self.pin,base,finder.digest(base),dict(identity,commit=BASE),streams,"pinned")
        with patch.object(finder.subprocess,"run") as invoke:
            with self.assertRaisesRegex(ValueError,"verifier digest"):
                finder.verified_search(EXE,"0"*64,base,finder.digest(base),identity,streams,"pinned")
            invoke.assert_not_called()
        streams[0] = ("a.md",b"changed")
        with self.assertRaises(ValueError):
            finder.verified_search(EXE,self.pin,base,finder.digest(base),identity,streams,"pinned")

    def test_limits_and_verifier_replacement(self):
        path = self.dir/"data"
        path.write_bytes(b"a"*65536)
        self.assertEqual(len(finder.bounded_file(path,65536)),65536)
        path.write_bytes(b"a"*65537)
        with self.assertRaises(ValueError):
            finder.bounded_file(path,65536)
        identity,streams = self.capture(self.paths)
        base = finder.checkpoint(identity,1)
        path.write_bytes(EXE.read_bytes())
        def inspect(args,**kwargs):
            path.write_bytes(b"replacement")
            self.assertNotEqual(args[0],path)
            self.assertEqual(finder.digest(args[0].read_bytes()),self.pin)
            raise RuntimeError("verified copy inspected")
        with patch.object(finder.subprocess,"run",side_effect=inspect):
            with self.assertRaisesRegex(RuntimeError,"verified copy inspected"):
                finder.verified_search(path,self.pin,base,finder.digest(base),identity,streams,"pinned")

    def test_sql(self):
        data = self.db.read_bytes()
        a = finder.table_bytes(data,"items")
        with self.assertRaises(ValueError):
            finder.table_bytes(data,"items; DROP TABLE items")
        con = sqlite3.connect(self.db)
        con.executescript("DELETE FROM items;INSERT INTO items VALUES(null),('1'),(1),('pinned');")
        self.assertEqual(a,finder.table_bytes(self.db.read_bytes(),"items"))
        con.executescript("INSERT INTO items VALUES('pinned');")
        con.close()
        self.assertNotEqual(a,finder.table_bytes(self.db.read_bytes(),"items"))

    @unittest.skipUnless(shutil.which("rg"),"optional ripgrep executable")
    def test_find(self):
        for paths,table,count in ((self.paths,None,3),(["items.sqlite"],"items",1)):
            identity,streams = self.capture(paths,table)
            base = finder.checkpoint(identity,1)
            args = (EXE,self.pin,base,finder.digest(base),identity,streams)
            matches = finder.verified_search(*args,"pinned")["matches"]
            self.assertEqual(len(matches),count)
            if table is None:
                self.assertEqual(matches[0]["text"],"pinned")
            self.assertFalse(finder.verified_search(*args,"uncommitted")["matches"])


if __name__=="__main__":
    if len(sys.argv)>1 and not sys.argv[1].startswith("-"):
        EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main(verbosity=2)
