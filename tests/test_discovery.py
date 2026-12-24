"""Deterministic controls for discovery without compiling another project."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("discovery", Path(__file__).resolve().parents[1]/"tools/discover.py")
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)


class Discovery(unittest.TestCase):
    def test_pinned_tree_ignores_local_replacement(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            def git(*args):
                return subprocess.check_output(
                    ["git", "-C", root, "-c", "user.name=Local",
                     "-c", "user.email=test@example.invalid", "-c", "core.hooksPath=/dev/null",
                     "-c", "commit.gpgSign=false", *args], text=True).strip()
            git("init", "-q")
            for value in ("original", "replacement"):
                (root/"file").write_text(value)
                git("add", "file")
                git("commit", "-qm", value)
            base = git("rev-parse", "HEAD~")
            git("replace", base, "HEAD")
            self.assertEqual(git("show", base+":file"), "replacement")
            d.snapshot(root, base, root/"snapshot")
            self.assertEqual((root/"snapshot/file").read_text(), "original")

    def test_compiler_closure(self):
        self.assertEqual(d.local("/src/tests/../ini.h", Path("/src")), "ini.h")
        self.assertIsNone(d.local("/src/../outside.h", Path("/src")))
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            src = root/"src"
            (root/"foo.o.d").write_text(f"foo.o: {src}/foo.cpp \\\n {src}/a.h {src}/b.h /usr/include/foo.h\n")
            db = root/"compile_commands.json"
            db.write_text("[]")
            with self.assertRaises(ValueError):
                d.dependencies(root, src)
            db.write_text(d.json.dumps([{"file": str(src/"foo.cpp")}]))
            deps = d.dependencies(root, src)
            self.assertEqual(deps, {"foo.cpp": {"a.h", "b.h"}})
            runs = {"unit": {"lines": {"foo.cpp": 4}, "command_inputs": ["driver.py"],
                             "result_sha256": "a"*64}}
            files = dict.fromkeys(["a.h", "b.h", "foo.cpp", "driver.py"])
            data, ids = d.ledger("1"*40, deps, runs, files)
            rows = data.decode().splitlines()
            self.assertIn(f"needs {ids['foo.cpp']} {ids['b.h']}", rows)
            self.assertIn(f"test {ids['driver.py']} unit", rows)
            self.assertEqual([r for r in rows if r.startswith("use ")],
                             [f"use {ids['foo.cpp']} ctest/unit " + "a"*64])
            self.assertLess(rows.index(f"fact {ids['a.h']} a.h"),
                            rows.index(f"fact {ids['foo.cpp']} foo.cpp"))
            with self.assertRaises(ValueError):
                d.ledger("1"*40, deps, runs, {})
            with self.assertRaises(ValueError):
                d.ledger("1"*40, {"foo.cpp": {"b.h"}, "b.h": {"foo.cpp"}}, runs, files)

    def test_refuse_missing_data(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            with self.assertRaises(ValueError):
                d.dependencies(root, root)
            with self.assertRaises(ValueError):
                d.collect(root, "HEAD", root/"out")
            with self.assertRaises(ValueError):
                d.execute({"name": "all.*"}, root, root, root)
            self.assertFalse((root/"out").exists())


if __name__ == "__main__":
    unittest.main()
