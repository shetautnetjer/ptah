"""Offline negative controls for the optional read-only merge pilot."""
import importlib.util
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

EXE = Path(__file__).resolve().parents[1]/"build"/"ptah"
if __name__ == "__main__" and len(sys.argv)>1 and not sys.argv[1].startswith("-"):
    EXE = Path(sys.argv.pop(1)).resolve()
spec = importlib.util.spec_from_file_location("pr", Path(__file__).resolve().parents[1]/"tools/check_merged_pr.py")
pr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pr)


class MergeTests(unittest.TestCase):
    def test_controls(self):
        jobs = {b+"."+k:"success" for b in ("edge","main") for k in (*pr.JOBS,"workflow")}
        status, row = pr.evaluate(EXE, {"pr":1}, jobs)
        self.assertEqual(status,0)
        self.assertNotEqual(row["receipt"], pr.evaluate(EXE, {"pr":2}, jobs)[1]["receipt"])
        for state in ("failure","skipped","cancelled"):
            code, denial = pr.evaluate(EXE, {}, jobs | {"main.records":state})
            self.assertEqual((code,denial["receipt"]),(2,""))
        del jobs["edge.package-consumer"]
        with self.assertRaises(ValueError):
            pr.evaluate(EXE, {}, jobs)

    def test_check_sources(self):
        run = dict(id=9, run_attempt=2, head_sha="tip", event="push", head_branch="edge",
                   path=".github/workflows/ci.yml", repository={"full_name":pr.REPO},
                   status="completed",conclusion="success")
        jobs = [dict(name=n,head_sha="tip",run_id=9,status="completed",conclusion="success")
                for n in pr.JOBS]
        def api(path):
            if path.startswith("actions/workflows/"):
                return {"workflow_runs":[run],"total_count":1}
            self.assertEqual(path,"actions/runs/9/attempts/2/jobs?per_page=100")
            return {"total_count":len(jobs),"jobs":jobs}
        self.assertEqual(pr.checks("tip","edge",api)[0],(9,2))
        for result in ({"head_sha":"old"},{"status":"queued"},{"run_id":10}):
            with patch.dict(jobs[0],result),self.assertRaises(ValueError):
                pr.checks("tip","edge",api)
        jobs.append(jobs[0])
        with self.assertRaises(ValueError):
            pr.checks("tip","edge",api)

    def test_merge(self):
        def ref(branch,sha):
            return dict(ref=branch,sha=sha,repo={"full_name":pr.REPO})
        data = dict(number=6,merged=True,merge_commit_sha="merge",
                    base=ref("main","base"),head=ref("edge","head"))
        for parents,tree in (("base other","tree"), ("base head","other")):
            with patch.object(pr,"git",side_effect=[parents,"","tree",tree]),self.assertRaises(ValueError):
                pr.check_commit(data,6,"head","merge","main")
        with self.assertRaises(ValueError):
            pr.check_commit(data,6,"stale","merge","main")
        with self.assertRaises(ValueError):
            pr.check_commit(data | {"merged":False},6,"head","merge","main")


if __name__=="__main__":
    unittest.main(verbosity=2)
