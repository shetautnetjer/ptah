"""PTAH-24. Run only pinned synthetic inputs, inside the PTAH-23 sandbox."""

import json
import shlex
import shutil
import subprocess as sp
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "dynamic"))
from hashlib import sha256

from build import PINS, ROOT, box, git


def save(path, data):
    with path.open("x") as f:
        json.dump(data, f, sort_keys=True, indent=1)
        f.write("\n")


def digest(data):
    return sha256(data).hexdigest()


def setup(repo, out):
    folder = ROOT / "data" / repo
    assert git(ROOT / "repos" / repo, "rev-parse", "HEAD") == PINS[repo]
    src = folder / "src"
    work = out / repo
    shutil.copytree(folder / "build", work, symlinks=True)
    shutil.copyfile(HERE / "observe.c", work / "observe.c")
    targets = {
        "inih": [
            "unittest_multi",
            "unittest_single",
            "unittest_string",
            "unittest_heap",
        ],
        "json-c": ["test_parse"],
        "jansson": ["json_process"],
    }[repo]
    for target in targets:
        sub = "tests" if repo == "json-c" else ""
        line = (work / sub / "CMakeFiles" / (target + ".dir") / "link.txt").read_text()
        args = shlex.split(line)
        assert args[0] == "/usr/bin/clang"
        sp.run(
            box(
                src,
                work,
                "env",
                "-C",
                "/b/" + sub,
                *args,
                "/b/observe.c",
                "-Wl,--wrap=fopen,--wrap=getenv",
            ),
            check=True,
            timeout=40,
        )
    return src, work


def run(src, work, cmd, values, stdin=b"", cwd="/b"):
    path = work / "observed.tsv"
    path.unlink(missing_ok=True)
    assert all(k in ALLOW and str(v).isascii() for k, v in values.items())
    args = box(
        src,
        work,
        "env",
        "-C",
        cwd,
        "LLVM_PROFILE_FILE=/dev/null",
        *[k + "=" + v for k, v in sorted(values.items())],
        *cmd,
    )
    p = sp.run(args, input=stdin, capture_output=True, timeout=12)
    assert p.returncode in (0, 1, 2), (cmd, p.returncode, p.stderr[-200:])
    records = set()
    if path.is_file():
        for line in path.read_text().splitlines():
            kind, key = line.split("\t")
            assert kind in "RMUE", line
            if kind in "RM":
                if not key.startswith("/"):
                    key = cwd + "/" + key
                key = str(Path(key).relative_to("/src"))
                assert ".." not in Path(key).parts
            else:
                assert key in ALLOW and (kind == "E") == (key in values)
            records.add((kind, key))
    return (p.returncode, digest(p.stdout)), records


ALLOW = set(
    "JSON_INDENT JSON_COMPACT JSON_ENSURE_ASCII JSON_PRESERVE_ORDER JSON_SORT_KEYS JSON_REAL_PRECISION HASHSEED STRIP TEST_PARSE_CHUNKSIZE TEST_PARSE_DEBUG PTAH_UNUSED".split()
)


def scenarios():
    for mode in ("multi", "single", "heap", "string"):
        for k, body in [
            ("no_file.ini", b"[new]\nx=y\n"),
            ("no_file.ini", b""),
            ("normal.ini", b"[z]\na=b\n"),
            ("normal.ini", None),
            ("bad_section.ini", b"[fix]\none=1\n"),
            ("unused.ini", b"note"),
        ]:
            yield (
                "inih",
                mode,
                ["/b/unittest_" + mode],
                b"",
                {},
                {},
                {"tests/" + k: body},
            )
    for name in (
        "simple-object",
        "empty-array",
        "complex-array",
        "simple-ascii-string",
        "real-fraction-exponent",
    ):
        folder = "test/suites/valid/" + name
        for filename, body in [
            ("env", b"JSON_INDENT=4\n"),
            ("env", b"JSON_SORT_KEYS=0\n"),
            ("env", b"JSON_COMPACT=1\n"),
            ("input", b"[1,2]\n"),
            ("note", b"unused"),
        ]:
            yield (
                "jansson",
                name,
                ["/b/bin/json_process", "/src/" + folder],
                b"",
                {},
                {},
                {folder + "/" + filename: body},
            )
    for i, data in enumerate(
        [b'{"a":[1,2]}', b'{"b":"hi","a":42}', b"[2.14159,3.5]", b'["\xc3\xaa"]']
    ):
        for k, v in [
            ("JSON_INDENT", "2"),
            ("JSON_ENSURE_ASCII", "1"),
            ("JSON_COMPACT", "1"),
            ("JSON_SORT_KEYS", "1"),
            ("JSON_REAL_PRECISION", "2"),
            ("STRIP", "1"),
            ("PTAH_UNUSED", "1"),
        ]:
            yield (
                "jansson",
                "env" + str(i),
                ["/b/bin/json_process", "--env"],
                data,
                {},
                {k: v},
                {},
            )
    for base in (
        {},
        {"TEST_PARSE_CHUNKSIZE": "4"},
        {"TEST_PARSE_CHUNKSIZE": "2", "TEST_PARSE_DEBUG": "1"},
    ):
        for chunk in (None, "1", "4", "8"):
            for debug in (None, "1"):
                after = {
                    k: v
                    for k, v in [
                        ("TEST_PARSE_CHUNKSIZE", chunk),
                        ("TEST_PARSE_DEBUG", debug),
                    ]
                    if v
                }
                if base != after:
                    yield (
                        "json-c",
                        "parse",
                        ["/b/tests/test_parse"],
                        b"",
                        base,
                        after,
                        {},
                    )
        yield (
            "json-c",
            "parse",
            ["/b/tests/test_parse"],
            b"",
            base,
            dict(base, PTAH_UNUSED="1"),
            {},
        )


def version(data):
    return "absent" if data is None else "v" + digest(data)


def scenario(repo, test, cmd, stdin, before, after, edits):
    # Identical test names can exercise different edits and environment switches.
    files = {p: None if v is None else digest(v) for p, v in edits.items()}
    data = [repo, test, cmd, digest(stdin), before, after, files]
    return digest(json.dumps(data, sort_keys=True).encode())


def compare(out):
    out.mkdir()
    built = {r: setup(r, out) for r in PINS}
    rows = []
    cache = {}
    for repo, test, cmd, stdin, before, after, edits in scenarios():
        src, b = built[repo]
        cwd = "/src/tests" if repo == "inih" else "/b"

        def profile(env):
            ref = (repo, test, tuple(cmd), stdin, tuple(sorted(env.items())))
            if ref not in cache:
                cache[ref] = run(src, b, cmd, env, stdin, cwd)
            return cache[ref]

        baseline, events = profile(before)
        assert baseline[0] == 0, (test, baseline)
        # Probe both sides of the chunked parser switch without candidate outcomes.
        alternate = set()
        if repo == "json-c":
            alternate = profile({} if before else {"TEST_PARSE_CHUNKSIZE": "4"})[1]
        known = {p: k for k, p in events}
        latent = {p for _, p in alternate} - set(known)
        changes = {}
        for key in before.keys() | after.keys():
            if before.get(key) != after.get(key):
                changes[key] = (before.get(key), after.get(key))
        for p, v in edits.items():
            old = (src / p).read_bytes() if (src / p).exists() else None
            if old != v:
                changes[p] = (old, v)
        if not changes:
            continue
        state = {}
        for p in sorted(set(known) | set(changes) | latent):
            if p in ALLOW:
                a = before.get(p)
                z = after.get(p)
                a = a.encode() if a is not None else None
                z = z.encode() if z is not None else None
            else:
                a = (src / p).read_bytes() if (src / p).exists() else None
                z = edits.get(p, a)
            kind = known.get(p, "L" if p in latent else "X")
            if kind in "MU":
                assert a is None
            if kind in "RE":
                assert a is not None
            state[p] = [kind, version(a), version(z)]
        rows.append(
            dict(id=len(rows), repo=repo, test=test, states=state, baseline=baseline,
                 scenario=scenario(repo, test, cmd, stdin, before, after, edits))
        )
    save(out / "inputs.json", rows)
    return rows


def truth(out):
    rows = json.loads((out / "inputs.json").read_text())
    labels = []
    for repo, test, cmd, stdin, before, after, edits in scenarios():
        src = ROOT / "data" / repo / "src"
        if before == after and all(
            ((src / p).read_bytes() if (src / p).exists() else None) == v
            for p, v in edits.items()
        ):
            continue
        row = rows[len(labels)]
        assert (row["id"], row["repo"], row["test"]) == (len(labels), repo, test)
        assert row["scenario"] == scenario(repo, test, cmd, stdin, before, after, edits)
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            other = Path(tmp) / "src"
            shutil.copytree(src, other, symlinks=True)
            for p, v in edits.items():
                if v is None:
                    (other / p).unlink()
                else:
                    (other / p).write_bytes(v)
            cwd = "/src/tests" if repo == "inih" else "/b"
            result, events = run(other, out / repo, cmd, after, stdin, cwd)
            again, repeat = run(other, out / repo, cmd, after, stdin, cwd)
            assert result == again and events == repeat
            labels.append(
                dict(
                    id=row["id"],
                    changed=list(result) != row["baseline"],
                    result=result,
                    reads=sorted(events),
                )
            )
    assert len(rows) == len(labels)
    save(out / "oracle.json", labels)


if __name__ == "__main__":
    out = Path(sys.argv[2]).resolve()
    if sys.argv[1] == "baseline":
        compare(out)
    elif sys.argv[1] == "replay":
        truth(out)
    else:
        raise ValueError("expected baseline or replay")
