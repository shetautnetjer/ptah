"""Conditional observation boundary, including repeated test identifiers."""
import os
from pathlib import Path
import subprocess
import sys


def main(binary):
    os.environ["PTAH_WORK"] = str(Path.cwd())
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "benchmarks/conditional"))
    import probe

    v = "v" + "0" * 64
    w = "v" + "1" * 64


    def check(data, expected=None):
        p = subprocess.run([binary], timeout=10, input=data, text=True, capture_output=True)
        assert p.returncode == (1 if expected is None else 0), p
        if expected is not None:
            assert p.stdout == expected, p


    check(f"1 file M absent {v}\n1 key E {v} absent\n1 env U absent absent\n"
          f"1 file R {v} {w}\n1 file L {v} {w}\n1 file X absent {v}\n",
          "0 0 1 0 1\n1 0 1 0 1\n2 0 0 0 0\n3 1 0 0 1\n4 0 1 0 1\n5 0 0 1 0\n")
    for bad in ("", "0", "4097", "1 a R absent absent", f"1 a U {v} absent",
                "1 a U absent v0", "1 a Z absent absent", "1 a R",
                "2 a M absent absent a M absent absent"):
        check(bad)

    args = ("json-c", "parse", ["/b/tests/test_parse"], b"", {}, {})
    a = probe.scenario(*args, {"p": None})
    assert a != probe.scenario(*args, {"p": b""})
    assert a != probe.scenario(*args[:-1], {"X": "1"}, {"p": None})



if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        raise SystemExit("expected conditional test executable and enabled assertions")
    main(Path(sys.argv[1]).resolve(strict=True))
