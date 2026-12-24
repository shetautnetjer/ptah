"""Build isolated upstream C suites from pinned source copies."""

import json
import os
import shutil
import subprocess as sp
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = Path(os.environ["PTAH_WORK"]).resolve()
if not __debug__:
    raise RuntimeError("assertions required")
PINS = {
    "jansson": "684e18c927e89615c2d501737e90018f4930d6c5",
    "json-c": "41a55cfcedb54d9c1874f2f0eb07b504091d7e37",
    "inih": "5cc5e2c24642513aaa5b19126aad42d0e4e0923e",
}


def box(src, build, *args):
    return [
        "bwrap",
        "--unshare-all",
        "--new-session",
        "--die-with-parent",
        "--ro-bind",
        "/usr",
        "/usr",
        "--symlink",
        "usr/bin",
        "/bin",
        "--symlink",
        "usr/lib",
        "/lib",
        "--symlink",
        "usr/lib",
        "/lib64",
        "--dev",
        "/dev",
        "--proc",
        "/proc",
        "--tmpfs",
        "/tmp",
        "--ro-bind",
        str(src),
        "/src",
        "--bind",
        str(build),
        "/b",
        "--chdir",
        "/b",
        "--clearenv",
        "--setenv",
        "HOME",
        "/tmp",
        "--setenv",
        "PATH",
        "/usr/bin",
        "--setenv",
        "LC_ALL",
        "C",
        "--setenv",
        "USE_VALGRIND",
        "0",
        "--setenv",
        "LLVM_PROFILE_FILE",
        "/b/%p-%m.profraw",
        *args,
    ]


def git(repo, *args):
    return sp.check_output(
        ["git", "--no-replace-objects", "-C", repo, *args], text=True
    ).strip()


def build(repo):
    folder = ROOT / "data" / repo
    folder.mkdir(parents=True)
    src = folder / "src"
    b = folder / "build"
    b.mkdir()
    r = ROOT / "repos" / repo
    assert git(r, "rev-parse", "HEAD") == PINS[repo] and not git(
        r, "status", "--porcelain", "--ignored"
    )
    shutil.copytree(r, src, symlinks=True, ignore=shutil.ignore_patterns(".git"))
    for p in src.rglob("*"):
        if p.is_symlink():
            assert p.resolve(strict=True).is_relative_to(src)
    if repo == "inih":
        # Match upstream's complete GCC flag matrix, compare stdout to tracked goldens.
        rows = [
            "cmake_minimum_required(VERSION 3.15)",
            "project(matrix C)",
            "enable_testing()",
        ]
        lines = (src / "tests/unittest.sh").read_text().splitlines()
        for i, line in enumerate(lines):
            if not line.startswith("gcc "):
                continue
            target = line.split()[-1]
            file = next(
                s for s in line.split() if s.startswith("unittest") and s.endswith(".c")
            )
            flags = " ".join(s for s in line.split() if s.startswith("-D"))
            golden = lines[i + 1].split()[-1]
            rows.extend(
                [
                    f"add_executable({target} ini.c tests/{file})",
                    f"target_compile_options({target} PRIVATE -Wall {flags})",
                    f'add_test(NAME {target} COMMAND /bin/sh -ec "/b/{target} > /b/{target}.txt && cmp /b/{target}.txt {golden}" WORKING_DIRECTORY /src/tests)',
                ]
            )
        assert len(rows) == 48
        (src / "CMakeLists.txt").write_text("\n".join(rows) + "\n")
    for args in [
        [
            "cmake",
            "-S",
            "/src",
            "-B",
            "/b",
            "-G",
            "Unix Makefiles",
            "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
            "-DCMAKE_C_COMPILER=clang",
            "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
            "-DCMAKE_C_FLAGS=-fprofile-instr-generate -fcoverage-mapping -Wno-error",
            "-DBUILD_SHARED_LIBS=OFF",
            "-DBUILD_STATIC_LIBS=ON",
            "-DJANSSON_BUILD_DOCS=OFF",
            "-DJANSSON_EXAMPLES=OFF",
            "-DDISABLE_WERROR=ON",
        ],
        ["cmake", "--build", "/b", "--parallel", "3"],
    ]:
        sp.run(box(src, b, *args), timeout=180, check=True)
    for p in b.glob("*.profraw"):
        p.unlink()
    tests = json.loads(sp.check_output(box(src, b, "ctest", "--show-only=json-v1")))[
        "tests"
    ]
    (folder / "inventory.json").write_text(json.dumps(tests))
    print(repo, len(tests), tests[0]["command"], tests[-1]["command"])


if __name__ == "__main__":
    build(sys.argv[1])
