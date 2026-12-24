"""Independent, unwrapped output replay plus Ptah checkpoint controls."""

import json
import shutil
import subprocess as sp
import sys
import tempfile
from pathlib import Path

from probe import PINS, ROOT, digest, run, save, scenarios


def check_outputs(source):
    inputs = json.loads((source / "inputs.json").read_text())
    truth = json.loads((source / "oracle.json").read_text())
    results = []
    with tempfile.TemporaryDirectory() as tmp:
        temp = Path(tmp)
        for r in PINS:
            shutil.copytree(ROOT / "data" / r / "build", temp / r, symlinks=True)
        for repo, test, cmd, stdin, before, after, edits in scenarios():
            src = ROOT / "data" / repo / "src"
            if before == after and all(
                ((src / p).read_bytes() if (src / p).exists() else None) == v
                for p, v in edits.items()
            ):
                continue
            i = len(results)
            row = inputs[i]
            cwd = "/src/tests" if repo == "inih" else "/b"
            assert row["id"] == truth[i]["id"] == i and (repo, test) == (
                row["repo"],
                row["test"],
            )
            a, _ = run(src, temp / repo, cmd, before, stdin, cwd)
            copy = temp / str(i)
            shutil.copytree(src, copy, symlinks=True)
            for p, v in edits.items():
                if v is None:
                    (copy / p).unlink()
                else:
                    (copy / p).write_bytes(v)
            b, _ = run(copy, temp / repo, cmd, after, stdin, cwd)
            assert list(a) == row["baseline"] and list(b) == truth[i]["result"]
            assert (a != b) == truth[i]["changed"]
            results.append(a != b)
    assert len(results) == len(truth) == len(inputs)
    return results


def verify(source, original, replayed, output, sdk, ptah):
    output.mkdir()
    results = check_outputs(source)
    print("Independent cases", len(results), "changes", sum(results), flush=True)
    files = sorted(p.relative_to(original) for p in original.rglob("*") if p.is_file())
    assert len(files) == 16 and files == sorted(
        p.relative_to(replayed) for p in replayed.rglob("*") if p.is_file()
    )
    registry = digest(
        (source / "inputs.json").read_bytes()
        + (source / "oracle.json").read_bytes()
        + str(files).encode()
    )

    def export(name, folder, epoch, mutate=False):
        entries = []
        for p in files:
            raw = (folder / p).read_bytes()
            if mutate and p == Path("inih/mid.ck"):
                raw += b"changed"
            h = digest(raw)
            entries.append(f"artifact-{p.parent.name}-{p.name} {epoch} {h} {h}\n")
        dest = output / name
        dest.write_bytes(
            sp.check_output(
                [sdk, str(epoch), registry], input="".join(entries).encode()
            )
        )
        return dest

    a = export("base", original, 1)
    b = export("repeat", replayed, 2)
    wrong = export("altered", replayed, 2, True)
    back = export("restored", replayed, 3)
    bad = export("bad_restore", replayed, 3, True)
    empty = output / "empty"
    empty.touch()
    records = []
    for op, path, pin, want in [
        ("retain", b, "same", 0),
        ("retain", wrong, "same", 2),
        ("rollback", back, "2", 0),
        ("rollback", bad, "2", 2),
    ]:
        example = Path(__file__).resolve().parents[2] / "examples" / (op + ".ptah")
        r = sp.run(
            [
                ptah,
                "--run",
                example,
                empty,
                "--" + op,
                a,
                path,
                "2" if op == "retain" else "3",
                pin,
            ],
            capture_output=True,
            check=False,
        )
        if r.returncode != want:
            raise RuntimeError(f"{op} {path.name}: expected exit {want}, got {r.returncode}")
        try:
            item = json.loads(r.stdout)
        except (ValueError, UnicodeError) as error:
            raise RuntimeError(f"{op} {path.name}: invalid verifier response") from error
        expected = "verified" if want == 0 else "refuted"
        if not isinstance(item, dict) or item.get("verdict") != expected:
            raise RuntimeError(f"{op} {path.name}: expected {expected}")
        receipt = item.get("receipt")
        if not isinstance(receipt, str) or len(receipt) != (64 if want == 0 else 0):
            raise RuntimeError(f"{op} {path.name}: invalid or missing receipt field")
        records.append([path.name, item])
        print(op, path.name, item["verdict"])
    save(output / "receipts.json", records)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    verify(*(Path(a).resolve() for a in sys.argv[1:]))
