"""Train research-only Boros models and replay three leave-project-out folds."""

import hashlib
import json
import subprocess
import sys
from pathlib import Path

from boros import Sequential, optim


def plans(rows, binary):
    data = []
    for row in rows:
        states = row["states"]
        data.append(str(len(states)))
        for key, values in sorted(states.items()):
            data.append(" ".join([key, *values]))
    result = subprocess.check_output([binary], input="\n".join(data) + "\n", text=True)
    lines = result.splitlines()
    assert len(lines) == len(rows)
    for r, line in zip(rows, lines):
        i, direct, probe, gap, count = map(int, line.split())
        assert r["id"] == i
        changed = [(k, a, b) for k, a, b in r["states"].values() if a != b]
        kinds = [x[0] for x in changed]
        assert direct == ("R" in kinds) and probe == bool(set("MUEL") & set(kinds))
        assert gap == ("X" in kinds) and count == len(kinds) - kinds.count("X")
        r.update(direct=bool(direct), rule=bool(probe), gap=bool(gap))
        r["x"] = [float(t in kinds) for t in "MUELX"] + [
            float(len(kinds) > 1),
            float(any(b == "absent" for _, _, b in changed)),
            float(any(a == "absent" for _, a, _ in changed)),
        ]


def save(path, data):
    with path.open("x") as f:
        json.dump(data, f, sort_keys=True, indent=1)


def train(path, rows, labels, project):
    path.mkdir()
    train = [r for r in rows if r["repo"] != project and not r["direct"]]
    test = [r for r in rows if r["repo"] == project and not r["direct"]]
    x = [r["x"] for r in train]
    y = [[float(labels[r["id"]])] for r in train]
    assert len({a[0] for a in y}) == 2
    save(path / "fit.json", dict(ids=[r["id"] for r in train], x=x, y=y))
    model = Sequential(
        len(x[0]), 10, 1, seed=724, optimizer=optim.SGD(lr=0.006, momentum=0.45)
    )

    def fit(m):
        return m.fit(x, y, epochs=24, batch_size=8, shuffle_seed=824)

    model.save(str(path / "start.ck"))
    middle = fit(model)
    middle.save(str(path / "mid.ck"))
    fit(middle).save(str(path / "end.ck"))
    final = Sequential.load(str(path / "end.ck"))
    restored = fit(Sequential.load(str(path / "mid.ck")))
    assert (
        final.verify(x, y, expanded=True) and final.state_bytes == restored.state_bytes
    )
    for r, s in zip(test, final.predict([r["x"] for r in test])):
        r["score"] = float(s[0])
    k = sum(t["rule"] for t in test)

    def tie(r):
        return hashlib.sha256(str(r["id"]).encode()).hexdigest()

    for rank, r in enumerate(sorted(test, key=lambda a: (-a["score"], tie(a)))):
        r["matched"] = rank < k
        r["boros"] = r["score"] > 0.2
        r["safe"] = r["rule"] or r["gap"] or r["boros"]
    save(
        path / "frozen.json",
        [
            {k: r[k] for k in ("id", "score", "rule", "matched", "boros", "safe")}
            for r in test
        ],
    )


def evaluate(rows, labels):
    result = {}
    for group in ["all", *sorted(set(r["repo"] for r in rows))]:
        subset = [r for r in rows if group == "all" or group == r["repo"]]
        metrics = {}
        for policy in ["shallow", "rule", "boros", "matched", "safe", "full"]:
            selected = [
                r["id"]
                for r in subset
                if r["direct"] or policy == "full" or r.get(policy, False)
            ]
            missed = [
                r["id"] for r in subset if labels[r["id"]] and r["id"] not in selected
            ]
            metrics[policy] = dict(
                runs=len(selected),
                caught=sum(labels[i] for i in selected),
                missed=missed,
                cost=len(selected) + 5 * len(missed),
            )
        assert metrics["matched"]["runs"] == metrics["rule"]["runs"]
        result[group] = metrics
    return result


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    source, binary, target = map(Path, sys.argv[1:])
    target.mkdir()
    rows = json.loads((source / "inputs.json").read_text())
    plans(rows, binary.resolve())
    oracle = json.loads((source / "oracle.json").read_text())
    assert [r["id"] for r in oracle] == list(range(len(rows)))
    labels = [r["changed"] for r in oracle]
    for project in sorted(set(r["repo"] for r in rows)):
        train(target / project, rows, labels, project)
    result = evaluate(rows, labels)
    save(target / "results.json", result)
    print(json.dumps(result["all"]))
