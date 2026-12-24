"""PTAH-22. Execute only an explicitly trusted baseline, never the candidate.

Linux, Clang/LLVM, CMake Unix Makefiles, Python >=3.11. Use a fresh private
directory. No inferred identity beyond the CTest invocation.
"""
import argparse
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def run(*argv, **kw):
    return subprocess.run(argv, check=True, capture_output=True, timeout=300, **kw).stdout


def digest(data):
    return hashlib.sha256(data).hexdigest()


def snapshot(repo, base, src):
    """Materialize small tracked blobs exactly, without checkout filters."""
    tree = run("git", "--no-replace-objects", "-C", repo, "ls-tree", "-rz", base)
    files = {}
    total = 0
    for record in tree.rstrip(b"\0").split(b"\0"):
        meta, raw = record.split(b"\t", 1)
        mode, kind, oid = meta.split()
        name = raw.decode()
        require(mode in (b"100644", b"100755") and kind == b"blob", "unsupported mode")
        require(re.fullmatch(r"[\w./+-]+", name, re.ASCII) and
                all(s not in ("", ".", "..", ".git") for s in name.split("/")), "unsupported path")
        data = run("git", "--no-replace-objects", "-C", repo, "cat-file", "blob", oid)
        total += len(data)
        require(total <= 16 * 1024**2 and len(files) < 16384, "snapshot capacity")
        p = src / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        p.chmod(0o700 if mode == b"100755" else 0o600)
        files[name] = digest(data)
    return files


def local(path, src):
    p = Path(os.path.normpath(path))
    if p.is_absolute() and p.is_relative_to(src):
        return p.relative_to(src).as_posix()
    return None


def dependencies(build, src, *, generated=None, build_root=None):
    edges = defaultdict(set)
    objects = list(build.glob("**/*.o.d"))
    require(objects, "missing compiler dependencies")
    db = json.loads((build/"compile_commands.json").read_text())
    expected = sorted(x["file"] for x in db)
    seen = []
    for path in objects:
        text = path.read_text().replace("\\\n", " ")
        inputs = text.split(":", 1)[1].split()
        seen.append(inputs[0])
        unit = local(inputs[0], src)
        require(unit, "unsupported compilation unit")
        edges.setdefault(unit, set())
        for item in inputs[1:]:
            product = local(item, build_root or build)
            if product:
                require(generated is not None, "generated header requires a coverage gap record")
                generated.setdefault(unit, set()).add(product)
            elif (p := local(item, src)) and p != unit:
                edges[unit].add(p)
    require(sorted(seen) == expected, "incomplete compiler inputs")
    return edges


def check_result(xml, name):
    cases = ET.parse(xml).findall(".//testcase")
    require(len(cases) == 1 and cases[0].get("name") == name and
            cases[0].get("status") == "run" and
            all(cases[0].find(tag) is None for tag in ("skipped", "failure", "error")),
            "expected a single successful test")


def coverage_args(commands, build):
    bins = sorted({Path(arg) for arg in commands if local(arg, build) and
                   Path(arg).is_file() and os.access(arg, os.X_OK)})
    require(bins, "native profiles without a known executable")
    return [bins[0], *(arg for binary in bins[1:] for arg in ("-object", binary))]


def execute(test, build, src, root):
    name = test["name"]
    require(re.fullmatch(r"[A-Za-z0-9_-]+", name), "unsupported CTest name")
    folder = root / name
    folder.mkdir()
    env = dict(os.environ, LLVM_PROFILE_FILE=str(folder / "%p-%m.profraw"),
               PYTHONDONTWRITEBYTECODE="1")
    xml = folder / "result.xml"
    run("ctest", "--test-dir", build, "-R", "^"+name+"$", "--no-tests=error",
        "--output-on-failure", "--output-junit", xml, env=env)
    check_result(xml, name)
    profiles = sorted(folder.glob("*.profraw"))
    commands = test["command"]
    scripts = sorted({p for arg in commands if (p := local(arg, src))})
    covered = {}
    if profiles:
        data = folder / "merged.profdata"
        run("llvm-profdata", "merge", "-sparse", *profiles, "-o", data)
        report = run("llvm-cov", "export", "--summary-only", "-instr-profile", data, *coverage_args(commands, build))
        for item in json.loads(report)["data"][0]["files"]:
            p = local(item["filename"], src)
            lines = item["summary"]["lines"]["covered"]
            if p and lines:
                covered[p] = lines
    return {"lines": covered, "command_inputs": scripts, "result_sha256": digest(xml.read_bytes()),
            "profiles": len(profiles)}

def ledger(base, edges, runs, files):
    """Separate observation (covered lines) from test inputs and compiler needs."""
    paths = set(edges).union(*edges.values())
    tests, consumers = defaultdict(set), defaultdict(set)
    for name, result in runs.items():
        for p in result["lines"]:
            consumers[p].add((name, result["result_sha256"]))
        for p in set(result["lines"]).union(result["command_inputs"]):
            tests[p].add(name)
            paths.add(p)
    require(paths and paths <= files.keys(), "untracked inputs")
    require(all(not (links & edges.keys()) for links in edges.values()),
            "unsupported included translation unit")
    ids = {p: "file-" + digest(p.encode()) for p in paths}
    rows = ["trace 1 " + base]
    for p in sorted(paths, key=lambda p: (p in edges, p)):
        key = ids[p]
        path = '"-"' if p == "-" else p
        rows.append(f"fact {key} {path}")
        rows.extend(f"needs {key} {ids[x]}" for x in sorted(edges.get(p, ())))
        rows.extend(f"test {key} {x}" for x in sorted(tests[p]))
        rows.extend(f"use {key} ctest/{x} {rid}" for x, rid in sorted(consumers[p]))
    return ("\n".join(rows)+"\n").encode(), ids


def collect(repo, base, output):
    require(re.fullmatch("[0-9a-f]{40}", base), "pin trusted commit")
    require(run("git", "--no-replace-objects", "-C", repo, "cat-file", "-t", base).strip() == b"commit", "commit required")
    output.mkdir(mode=0o700)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        root = Path(tmp)
        src, build = root / "src", root / "build"
        require(not re.search(r"\s|[\\:]", str(root)), "unsupported build path")
        files = snapshot(repo, base, src)
        run("cmake", "-G", "Unix Makefiles", "-S", src, "-B", build,
            "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DCMAKE_CXX_COMPILER=clang++", "-DCMAKE_BUILD_TYPE=Debug",
            "-DCMAKE_CXX_FLAGS=-fprofile-instr-generate -fcoverage-mapping",
            "-DPTAH_REQUIRE_GIT_TRACE=ON")
        run("cmake", "--build", build, "--parallel", "4")
        generated = {}
        edges = dependencies(build, src, generated=generated)
        inventory = json.loads(run("ctest", "--test-dir", build, "--show-only=json-v1"))["tests"]
        require(inventory and len({t["name"] for t in inventory}) == len(inventory), "bad inventory")
        runs = {t["name"]: execute(t, build, src, root) for t in inventory}
        require(any(r["lines"] for r in runs.values()), "no native coverage")
        require(all(digest((src/p).read_bytes()) == h for p, h in files.items()), "source changed")
        raw, ids = ledger(base, edges, runs, files)
        manifest = {"base": base, "trace_sha256": digest(raw), "ids": ids, "runs": runs,
                    "generated_inputs": {p: sorted(v) for p,v in generated.items()},
                    "compiler_inputs": {p: sorted(v) for p,v in edges.items()},
                    "without_native_coverage": sorted(k for k,v in runs.items() if not v["lines"]),
                    "scope": "Prioritize only. Always run full CI."}
        for name in runs:
            (output/(name + ".xml")).write_bytes((root/name/"result.xml").read_bytes())
        (output/"observed.trace").write_bytes(raw)
        (output/"observations.json").write_text(json.dumps(manifest, sort_keys=True, indent=2)+"\n")
        print(digest(raw))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--repo", type=Path, required=True)
    cli.add_argument("--execute-trusted-base", required=True)
    cli.add_argument("--output", required=True, type=Path)
    args = cli.parse_args()
    try:
        collect(args.repo.resolve(), args.execute_trusted_base, args.output.resolve())
    except subprocess.CalledProcessError as e:
        raise SystemExit((e.stderr or e.stdout or b"")[-1500:].decode(errors="replace") + str(e))
