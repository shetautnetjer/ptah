import json
import shutil
import statistics
import subprocess as sp
import sys
import tempfile
import time
from pathlib import Path

from collect import HERE, PINS, ROOT, d, git, runset

METHODS = ["static", "observed", "guard", "full"]


def inventory(folder):
    tests = json.loads((folder / "inventory.json").read_text())
    names = sorted(t["name"] for t in tests)
    if not names or names != sorted(json.loads((folder / "coverage.json").read_text())):
        raise ValueError("incomplete or ambiguous baseline coverage")
    return names


def evaluate(repo, cases, results, trace):
    folder = ROOT / "data" / repo
    names = inventory(folder)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        tmp = Path(tmp)
        clone = tmp / "git"
        sp.run(
            [
                "git",
                "-c",
                "core.hooksPath=/dev/null",
                "clone",
                "-q",
                "--no-hardlinks",
                "--no-checkout",
                ROOT / "repos" / repo,
                clone,
            ],
            check=True,
        )

        def g(*args):
            return git(
                clone,
                "-c",
                "core.hooksPath=/dev/null",
                "-c",
                "commit.gpgSign=false",
                "-c",
                "user.name=Test",
                "-c",
                "user.email=test@example.invalid",
                *args,
            )

        for index, (kind, path, value) in enumerate(cases):
            g("checkout", "-q", "--detach", PINS[repo])
            src = tmp / str(index)
            shutil.copytree(folder / "src", src, symlinks=True)
            assert ((src / path).exists()) == (kind != "absent")
            assert not (src / path).is_symlink()
            assert (
                path.startswith(("test/", "tests/", "README."))
                and ".." not in Path(path).parts
            )
            assert path.endswith(
                (
                    ".json",
                    ".ini",
                    ".txt",
                    ".expected",
                    ".md",
                    ".rst",
                    "/env",
                    "/input",
                    "/output",
                )
            )
            payload = (
                (src / path).read_bytes() + b"\nDocumentation control\n"
                if value == "append"
                else value.encode()
            )
            for target in [src, clone]:
                (target / path).write_bytes(payload)
            g("add", "--", path)
            g("commit", "-qm", kind, "--", path)
            head = g("rev-parse", "HEAD")
            assert g("diff", "--name-only", PINS[repo], head) == path
            row = {
                "repo": repo,
                "kind": kind,
                "path": path,
                "base": PINS[repo],
                "head": head,
                "blob": d.digest(payload),
                "methods": {},
            }
            selection = {"full": names}
            for method in ["static", "observed"]:
                ledger = folder / (method + ".trace")
                start = time.perf_counter()
                out = sp.check_output(
                    [
                        trace,
                        "impact",
                        clone,
                        PINS[repo],
                        head,
                        ledger,
                        (folder / (method + ".sha256")).read_text(),
                    ]
                )
                row[method + "_plan_ms"] = (time.perf_counter() - start) * 1000
                report = json.loads(out)["report"]
                (results / f"{repo}-{kind}-{method}.json").write_bytes(out)
                selection[method] = report["rerun"]
                assert set(selection[method]) <= set(names)
                if method == "observed":
                    row["gap"] = report["coverage_gap"]
                    selection["guard"] = names if row["gap"] else report["rerun"]
            for method in METHODS:
                row["methods"][method] = {
                    "tests": selection[method],
                    "times": [],
                    "failures": [],
                }
            for trial in range(3):
                for method in METHODS[:: 1 if (index + trial) % 2 == 0 else -1]:
                    entry = row["methods"][method]
                    failures = []
                    elapsed = 0.0
                    if entry["tests"]:
                        with tempfile.TemporaryDirectory(dir=tmp) as t:
                            work = Path(t) / "build"
                            shutil.copytree(folder / "build", work, symlinks=True)
                            start = time.perf_counter()
                            failures, _ = runset(
                                src, work, entry["tests"], full=method == "full"
                            )
                            elapsed = time.perf_counter() - start
                            if trial == 0:
                                shutil.copyfile(
                                    work / "ptah.xml",
                                    results / f"{repo}-{kind}-{method}.xml",
                                )
                    if trial:
                        assert failures == entry["failures"], (
                            repo,
                            kind,
                            method,
                            "unstable",
                        )
                    entry["times"].append(elapsed)
                    entry["failures"] = failures
            gold = set(row["methods"]["full"]["failures"])
            for item in row["methods"].values():
                assert set(item["failures"]) == gold.intersection(item["tests"])
                item["missed"] = sorted(gold - set(item["failures"]))
            with (results / "cases.jsonl").open("a") as stream:
                stream.write(json.dumps(row) + "\n")
            print(
                repo,
                kind,
                len(gold),
                [
                    (k, len(v["tests"]), len(v["missed"]))
                    for k, v in row["methods"].items()
                ],
                flush=True,
            )


def stats(results):
    rows = [
        json.loads(line) for line in (results / "cases.jsonl").read_text().splitlines()
    ]
    assert len(rows) == len({(x["repo"], x["kind"]) for x in rows}) == 15
    summary = {}
    for method in METHODS:
        items = [r["methods"][method] for r in rows]
        summary[method] = {
            "tests": sum(len(x["tests"]) for x in items),
            "caught": sum(len(x["failures"]) for x in items),
            "missed": sum(len(x["missed"]) for x in items),
            "any_failure": sum(bool(x["failures"]) for x in items),
            "missed_cases": sum(bool(x["missed"]) for x in items),
            "seconds": round(sum(statistics.median(x["times"]) for x in items), 4),
        }
    (results / "summary.json").write_text(json.dumps(summary, indent=2))
    print(summary)


if __name__ == "__main__":
    results = ROOT / "replay"
    results.mkdir()
    for repo, cases in json.loads((HERE / "cases.json").read_text()).items():
        evaluate(repo, cases, results, Path(sys.argv[1]).resolve())
    stats(results)
