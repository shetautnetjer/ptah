"""Verify a pinned Ptah PR before merge. Read only, same-tree edge updates only."""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys

spec = importlib.util.spec_from_file_location("merged", Path(__file__).with_name("check_merged_pr.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
require = m.require


def check_run(run, jobs, pin):
    number, base, head, _ = pin
    require(run["repository"]["full_name"] == m.REPO and run["event"] == "pull_request"
            and run["path"] == ".github/workflows/ci.yml" and run["head_sha"] == head
            and run["status"] == "completed" and run["head_branch"] == "edge",
            "unexpected PR check suite")
    linked = [p for p in run["pull_requests"] if p["number"] == number]
    require(len(linked) == 1 and linked[0]["base"]["sha"] == base
            and linked[0]["head"]["sha"] == head, "run is stale or unrelated")
    require(len(jobs["jobs"]) == jobs["total_count"], "truncated job list")
    values = {"pr.workflow":run["conclusion"]}
    for name in m.JOBS:
        match = [j for j in jobs["jobs"] if j["name"] == name]
        require(len(match)==1 and match[0]["head_sha"]==head and
                match[0]["run_id"]==run["id"] and match[0]["status"]=="completed",
                "missing, pending or ambiguous check "+name)
        values["pr."+name] = match[0]["conclusion"]
    return values


def observe(pin, api=m.request, git=m.git):
    number, base, head, test = pin
    require(number > 0 and all(re.fullmatch("[a-f0-9]{40}", s) for s in pin[1:]),
            "full SHA required")
    pr = api(f"pulls/{number}")
    require(pr["number"]==number and pr["state"]=="open" and not pr["draft"]
            and pr["merged"] is False and pr["merge_commit_sha"] == test,
            "PR is closed, draft or test merge moved")
    for side, ref, oid in (("base","main",base),("head","edge",head)):
        obj = pr[side]
        require(obj["repo"]["full_name"]==m.REPO and obj["ref"]==ref and obj["sha"]==oid
                and api("commits/"+ref)["sha"]==oid, "stale "+ref)
    require(git("show","-s","--format=%P",test).split()==[base,head],"wrong test merge parents")
    tree = git("rev-parse",head+"^{tree}")
    require(git("rev-parse",test+"^{tree}")==tree,"integration tree differs from tested head")
    runs = api(f"actions/workflows/ci.yml/runs?event=pull_request&head_sha={head}&per_page=100")
    require(len(runs["workflow_runs"])==runs["total_count"],"unbounded suite history")
    eligible = [r for r in runs["workflow_runs"] if any(
        p["number"]==number and p["base"]["sha"]==base for p in r["pull_requests"])]
    require(len(eligible)==1,"ambiguous PR suite")
    run = eligible[0]
    rid, attempt = int(run["id"]), int(run["run_attempt"])
    jobs = api(f"actions/runs/{rid}/attempts/{attempt}/jobs?per_page=100")
    edge_run, edge = m.checks(head, "edge", api)
    identity = dict(repo=m.REPO, pr=number, base=base, head=head, test_merge=test,
                    tree=tree, pr_run=[rid,attempt], edge_run=edge_run)
    return identity, edge | check_run(run,jobs,pin)


def verify(binary, pin, sample=observe):
    identity, checks = sample(pin)
    code, result = m.evaluate(binary,identity,checks,branches=("edge","pr"))
    require((identity,checks)==sample(pin),"PR evidence moved during verification")
    return code, dict(identity=identity,ptah=result,
                      failed=sorted(k for k,v in checks.items() if v!="success"))


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary",type=Path)
    parser.add_argument("number",type=int)
    for field in ("base","head","test_merge"):
        parser.add_argument(field)
    args = parser.parse_args()
    try:
        require(args.binary.is_absolute(),"absolute installed binary required")
        status, row = verify(args.binary,(args.number,args.base,args.head,args.test_merge))
        print(json.dumps(row,sort_keys=True))
        sys.exit(status)
    except (ValueError,TypeError,KeyError,OSError,subprocess.SubprocessError) as error:
        print("Withheld:",error,file=sys.stderr)
        sys.exit(1)
