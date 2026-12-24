"""Read-only pilot for this repo's two-parent edge-to-main merges.

Run from a trusted local Ptah checkout. Supply a trusted installed ptah binary
and the exact PR head and merge IDs. Never checkout or execute PR content.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

REPO = "shetautnetjer/ptah"
JOBS = ("records", "gcc-native", "clang-sanitizers", "package-consumer", "ptah-clean-merge")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def output(*cmd):
    return subprocess.run(cmd, text=True, capture_output=True, check=True,
                          timeout=45).stdout.strip()


def git(*args):
    return output("git", "--no-replace-objects", *args)


def request(path):
    return json.loads(output("gh", "api", "--hostname", "github.com", "repos/"+REPO+"/"+path))


def check_commit(pr, number, head, merge, main):
    require(pr["number"] == number and pr["merged"] is True and pr["merge_commit_sha"] == merge,
            "PR or merge identity differs")
    for side, branch in (("base", "main"), ("head", "edge")):
        require(pr[side]["repo"]["full_name"] == REPO and pr[side]["ref"] == branch,
                "unexpected repository or branch")
    require(pr["head"]["sha"] == head, "stale PR head")
    base = pr["base"]["sha"]
    require(git("show", "-s", "--format=%P", merge).split() == [base, head],
            "merge parents differ")
    git("merge-base", "--is-ancestor", merge, main)
    tree = git("rev-parse", merge+"^{tree}")
    require(tree == git("rev-parse", head+"^{tree}"), "merged tree differs from tested head")
    return base, tree


def checks(sha, branch, api=request):
    data = api(f"actions/workflows/ci.yml/runs?event=push&branch={branch}&head_sha={sha}&per_page=100")
    runs = data["workflow_runs"]
    require(len(runs) == data["total_count"] == 1, "need one unambiguous push run")
    run = runs[0]
    require(run["head_sha"] == sha and run["event"] == "push" and run["head_branch"] == branch
            and run["path"] == ".github/workflows/ci.yml" and run["repository"]["full_name"] == REPO
            and run["status"] == "completed", "stale or unfinished workflow")
    rid, attempt = int(run["id"]), int(run["run_attempt"])
    jobs = api(f"actions/runs/{rid}/attempts/{attempt}/jobs?per_page=100")
    require(len(jobs["jobs"]) == jobs["total_count"], "incomplete job list")
    values = {branch+".workflow": run["conclusion"]}
    for name in JOBS:
        matches = [job for job in jobs["jobs"] if job["name"] == name]
        require(len(matches) == 1, "missing or duplicate check "+name)
        job = matches[0]
        require(job["head_sha"] == sha and job["run_id"] == rid and job["status"] == "completed",
                "stale or pending check "+name)
        values[branch+"."+name] = job["conclusion"]
    return (rid, attempt), values


def evaluate(binary, identity, values, branches=("edge","main")):
    digest = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    required = {branch+"."+job for branch in branches for job in (*JOBS, "workflow")}
    require(set(values) == required, "wrong job inventory")
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        def write(name, data):
            file = folder/name
            file.write_text(data)
            return file
        def checkpoint(epoch, entries):
            require(all(re.fullmatch("[a-z_]+", v) for v in entries.values()), "bad status")
            return f"checkpoint 1 {epoch} {digest}\n"+"".join(
                f"record {k} text s:{entries[k]}\n" for k in sorted(entries))
        # Local comparison order, not GitHub timestamps. The immutable pins
        # and run attempts identify the observation being compared.
        result = subprocess.run([binary, "--run",
            write("check.ptah", "ptah 1\nretain green\nemit green\n"), write("empty", ""),
            "--retain", write("expected", checkpoint(1, dict.fromkeys(required, "success"))),
            write("observed", checkpoint(2, values)), "2", "same"],
            capture_output=True, text=True, timeout=10)
        require(result.returncode in (0, 2), "Ptah invocation failed")
        row = json.loads(result.stdout)
        require(row["claim"] == "green" and (result.returncode == 0) ==
                (row["verdict"] == "verified" and bool(re.fullmatch("[a-f0-9]{64}", row["receipt"]))),
                "unexpected verifier output")
        return result.returncode, row


def main():
    p = argparse.ArgumentParser()
    p.add_argument("binary", type=Path)
    p.add_argument("number", type=int)
    p.add_argument("head")
    p.add_argument("merge")
    args = p.parse_args()
    for sha in (args.head, args.merge):
        require(re.fullmatch("[a-f0-9]{40}", sha), "expected full commit ID")
    require(args.number > 0 and args.binary.is_absolute(), "need absolute binary and PR number")
    tip = request("commits/main")["sha"]
    require(re.fullmatch("[a-f0-9]{40}", tip), "invalid main")
    pr = request(f"pulls/{args.number}")
    base, tree = check_commit(pr, args.number, args.head, args.merge, tip)
    before, a = checks(args.head, "edge")
    after, b = checks(args.merge, "main")
    identity = dict(repo=REPO, pr=args.number, base=base, head=args.head,
                    merge=args.merge, main=tip, tree=tree, edge_run=before, main_run=after)
    code, row = evaluate(args.binary, identity, a | b)
    require((before, a) == checks(args.head, "edge") and (after, b) == checks(args.merge, "main")
            and tip == request("commits/main")["sha"], "evidence changed during verification")
    print(json.dumps({"identity": identity, "ptah": row,
                      "failed": sorted(k for k,v in (a | b).items() if v != "success")}))
    return code


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        print("Evidence unavailable or inconsistent:", exc, file=sys.stderr)
        sys.exit(1)
