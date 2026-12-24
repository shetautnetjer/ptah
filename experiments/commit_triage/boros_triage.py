"""Offline Boros scheduler. Annotated Git objects only. Never runs repository code."""
import argparse
import json
from math import log1p
from pathlib import Path
import re
import subprocess

CUTOFF = "2026-12-23T18:00:00Z"
SEED = 702
RATE = 0.4


def git(repo, *args):
    return subprocess.run(["git","--no-replace-objects","-C",str(repo),*args],
                          check=True, capture_output=True, timeout=30).stdout


def changes(repo, oid):
    if not re.fullmatch("[0-9a-f]{40}", oid):
        raise ValueError("full SHA required")
    diff = git(repo,"diff","--no-ext-diff","--no-textconv","--no-renames","--numstat","-z",
               oid+"^",oid,"--")
    rows = [r.split(b"\t",2) for r in diff.split(b"\0") if r]
    paths = {r[-1].decode() for r in rows}
    numbers = [sum(int(r[i]) for r in rows if r[i].isdigit()) for i in (0,1)]
    features = [log1p(min(10000,n))/10 for n in [len(paths),*numbers,
                len({p.split("/")[0] for p in paths})]]
    for pattern in (r"\.h(pp)?$",r"\.(cpp|py|sh)$",r"(^|/)tests?/",r"\.md$",
                    r"(CMakeLists\.txt|\.yml)$",r"\.jsonl?$"):
        features.append(float(any(re.search(pattern,p) for p in paths)))
    return paths, features


def investigate(repo, oid, changed):
    # Exact path literals in untouched text files are leads, not proven bugs.
    paths = set()
    for p in changed:
        paths.add(p)
        if p.startswith("include/"):
            paths.add(p[len("include/"):])
    patterns = [p for p in sorted(paths) if "/" in p and "\n" not in p]
    if not patterns:
        return []
    hits = set()
    for i in range(0,len(patterns),64):
        args = [part for s in patterns[i:i+64] for part in ("-e",s)]
        result = subprocess.run(["git","--no-replace-objects","-C",str(repo),
            "grep","--no-textconv","-I","-l","-z","-F",*args,oid,"--"],
            capture_output=True, timeout=45)
        if result.returncode not in (0,1):
            raise RuntimeError("scan unavailable")
        hits.update(x.decode().split(":",1)[1] for x in result.stdout.split(b"\0") if x)
    return sorted(hits-set(changed))


def corpus(data, work, holdout):
    seen = set()
    for f in sorted(data.glob("*.tsv")):
        if (f.stem=="ptah") != holdout:
            continue
        repo = work / f.stem
        for line in reversed(f.read_text().splitlines()):
            oid, t, *_ = line.split("\t")
            if not re.fullmatch("[0-9a-f]{40}",oid):
                raise ValueError("invalid oid")
            if (t >= CUTOFF) != holdout:
                continue
            try:
                tree = git(repo,"rev-parse","--verify",oid+"^{tree}").strip()
                git(repo,"rev-parse","--verify",oid+"^")
            except subprocess.CalledProcessError:
                continue
            if tree in seen:
                continue
            paths, x = changes(repo,oid)
            if not paths:
                continue
            seen.add(tree)
            yield dict(repo=f.stem,sha=oid,stamp=t,x=x,paths=sorted(paths))


def main():
    from boros import Sequential, optim
    parser = argparse.ArgumentParser()
    for field in ("data","work","out"):
        parser.add_argument(field,type=Path)
    args = parser.parse_args()
    root = args.out
    root.mkdir(exist_ok=False)
    def save(name,value):
        (root/name).write_text(json.dumps(value,sort_keys=True,indent=1)+"\n")
    def scan(r):
        return investigate(args.work/r["repo"],r["sha"],r["paths"])
    train = list(corpus(args.data,args.work,False))
    x = [r["x"] for r in train]
    y = [[float(bool(scan(r)))] for r in train]
    if len({v[0] for v in y})<2:
        raise RuntimeError("no outcome variation")
    save("train.json",[dict(r,label=v[0]) for r,v in zip(train,y)])
    model = Sequential(len(x[0]),10,1,seed=SEED,optimizer=optim.SGD(lr=.006,momentum=.45))
    def fit(m,n):
        return m.fit(x,y,epochs=n,batch_size=8,shuffle_seed=801)
    for name, epochs in (("start",0),("mid",24),("end",48)):
        (fit(model,epochs) if epochs else model).save(str(root/(name+".ck")))
    final = Sequential.load(str(root/"end.ck"))
    if not final.verify(x,y,expanded=True) or final.state_bytes!=fit(
            Sequential.load(str(root/"mid.ck")),24).state_bytes:
        raise RuntimeError("resume or verification failed")
    test = list(corpus(args.data,args.work,True))
    if not test:
        raise RuntimeError("empty holdout")
    scores = final.predict([r["x"] for r in test])
    for r, score in zip(test,scores):
        r["score"] = float(score[0])
    k = max(1,round(RATE*len(test)))
    def pick(key):
        return [r["sha"] for r in sorted(test,key=lambda r:(-key(r),r["sha"]))[:k]]
    picks = dict(boros=pick(lambda r:r["score"]), size=pick(lambda r:len(r["paths"])),
                 static=pick(lambda r:sum(r["x"][i] for i in (4,5,8))))
    save("frozen.json",dict(test=test,picks=picks))
    # Execute selected scans first, then exhaustive verification for the comparator.
    by_id = {r["sha"]:r for r in test}
    audit = {sha:scan(by_id[sha]) for sha in picks["boros"]}
    for sha,r in by_id.items():
        if sha not in audit:
            audit[sha] = scan(r)
    save("audit.json",audit)
    summary = dict(train=len(train),train_hits=int(sum(v[0] for v in y)),holdout=len(test),
                   total_hits=sum(map(bool,audit.values())),budget=k,
                   hits={a:sum(bool(audit[s]) for s in ids) for a,ids in picks.items()})
    save("result.json",summary)
    print(summary)


if __name__=="__main__":
    main()
