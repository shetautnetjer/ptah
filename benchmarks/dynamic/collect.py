import ctypes
from contextlib import contextmanager
import json
import os
import re
import shutil
import struct
import subprocess as sp
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from build import HERE, PINS, ROOT, box, git

sys.path.insert(0, str(HERE.parents[1] / "tools"))
import discover as d


@contextmanager
def watch(src):
    lib = ctypes.CDLL(None, use_errno=True)
    fd = lib.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
    assert fd >= 0
    try:
        dirs = {}
        for path, _, _ in os.walk(src):
            wd = lib.inotify_add_watch(fd, os.fsencode(path), 1)
            assert wd >= 0
            dirs[wd] = Path(path).relative_to(src)
        yield fd, dirs
    finally:
        os.close(fd)


def observed(fd, dirs):
    out = set()
    while True:
        try:
            data = os.read(fd, 65536)
        except BlockingIOError:
            break
        pos = 0
        while pos < len(data):
            wd, mask, _, n = struct.unpack_from("iIII", data, pos)
            pos += 16
            assert wd in dirs and not mask & 0x4000
            name = os.fsdecode(data[pos : pos + n].split(b"\0")[0])
            if name and not mask & 0x40000000:
                out.add(str(dirs[wd] / name))
            pos += n
    return out


def runset(src, b, names, profile=False, *, full=False):
    assert names and all(re.fullmatch(r"[\w.-]+", x) for x in names)
    pattern = "^(" + "|".join(map(re.escape, names)) + ")$"
    xml = b / "ptah.xml"
    xml.unlink(missing_ok=True)
    args = ["ctest", "--output-junit", "ptah.xml", "--no-tests=error"]
    if not full:
        args += ["-R", pattern]
    if not profile:
        args = ["env", "LLVM_PROFILE_FILE=/dev/null", *args]
    p = sp.run(box(src, b, *args), check=False, capture_output=True, timeout=100)
    if p.returncode not in [0, 8] or not xml.exists():
        raise RuntimeError((p.stdout + p.stderr)[-800:])
    cases = ET.parse(xml).findall(".//testcase")
    assert len(cases) == len(names) and {x.get("name") for x in cases} == set(names)
    assert all(x.find("skipped") is None and x.find("error") is None for x in cases)
    failures = sorted(x.get("name") for x in cases if x.find("failure") is not None)
    assert bool(failures) == bool(p.returncode)
    return failures, d.digest(xml.read_bytes())


def collect(repo):
    root = ROOT / "data" / repo
    src = root / "src"
    b = root / "build"
    files = dict.fromkeys(git(ROOT / "repos" / repo, "ls-files").splitlines())
    tests = json.loads((root / "inventory.json").read_text())
    generated = {}
    edges = d.dependencies(b, Path("/src"), generated=generated, build_root=Path("/b"))
    (root / "generated.json").write_text(
        json.dumps({k: sorted(v) for k, v in generated.items()}, sort_keys=True)
    )
    records = {}
    logs = {}
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        tmp = Path(tmp)
        work = tmp / "b"
        shutil.copytree(b, work, symlinks=True)
        with watch(src) as (fd, dirs):
            for t in tests:
                name = t["name"]
                observed(fd, dirs)
                failed, rid = runset(src, work, [name], True)
                paths = observed(fd, dirs)
                if failed:
                    raise RuntimeError((name, (work / "ptah.xml").read_text()[-650:]))
                logs[name] = sorted(paths & files.keys())
                raw = list(work.glob("*.profraw"))
                assert raw, (name, "profiles")
                exe = {
                    "inih": "/b/" + name,
                    "json-c": "/b/tests/" + name,
                    "jansson": t["command"][0],
                }[repo]
                sp.run(
                    box(
                        src,
                        work,
                        "llvm-profdata",
                        "merge",
                        "-sparse",
                        *["/b/" + p.name for p in raw],
                        "-o",
                        "/b/all.profdata",
                    ),
                    check=True,
                    timeout=20,
                )
                output = json.loads(
                    sp.check_output(
                        box(
                            src,
                            work,
                            "llvm-cov",
                            "export",
                            "--summary-only",
                            "-instr-profile",
                            "/b/all.profdata",
                            exe,
                        ),
                        timeout=20,
                    )
                )
                lines = {
                    x["filename"][5:]: x["summary"]["lines"]["covered"]
                    for x in output["data"][0]["files"]
                    if x["filename"].startswith("/src/")
                    and x["summary"]["lines"]["covered"]
                }
                assert lines, name
                for p in raw:
                    p.unlink()
                records[name] = {
                    "lines": lines,
                    "result_sha256": rid,
                    "command_inputs": [
                        p[5:]
                        for p in t["command"]
                        if p.startswith("/src/") and p[5:] in files
                    ],
                }
                (root / (name + ".xml")).write_bytes((work / "ptah.xml").read_bytes())

    assert len(records) == len(tests)
    (root / "reads.json").write_text(json.dumps(logs, sort_keys=True))
    (root / "coverage.json").write_text(json.dumps(records, sort_keys=True))
    for method in ["static", "observed"]:
        if method == "observed":
            for name, v in records.items():
                v["command_inputs"] = sorted(set(v["command_inputs"]) | set(logs[name]))
        raw, ids = d.ledger(PINS[repo], edges, records, files)
        if method == "observed":
            # Record read scope separately from native execution.
            raw += b"".join(
                f"use {ids[p]} read/{n} {records[n]['result_sha256']}\n".encode()
                for n in sorted(logs)
                for p in logs[n]
            )
        (root / (method + ".trace")).write_bytes(raw)
        (root / (method + ".sha256")).write_text(d.digest(raw))
        print(repo, method, len(ids), len(records), d.digest(raw), flush=True)


if __name__ == "__main__":
    collect(sys.argv[1])
