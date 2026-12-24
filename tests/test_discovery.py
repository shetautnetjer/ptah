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
            src = root.parent/"src"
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

    def test_generated_gap(self):
        with tempfile.TemporaryDirectory() as name:
            src = Path(name)/"src"
            build = Path(name)/"build"
            build.mkdir()
            (build/"x.o.d").write_text(f"x.o: {src}/x.cpp {build}/cfg.h {src}/x.h\n")
            (build/"compile_commands.json").write_text(d.json.dumps([{"file": str(src/"x.cpp")}]))
            with self.assertRaises(ValueError):
                d.dependencies(build, src)
            generated = {}
            self.assertEqual(d.dependencies(build, src, generated=generated), {"x.cpp": {"x.h"}})
            self.assertEqual(generated, {"x.cpp": {"cfg.h"}})

    def test_nested_results_and_binaries(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            xml = root/"result.xml"
            ok = '<testcase name="unit" status="run"/>'
            for body in (ok, ok*2, ok.replace("/>", "><failure/></testcase>")):
                xml.write_text(f"<testsuites><testsuite>{body}</testsuite></testsuites>")
                if body == ok:
                    d.check_result(xml, "unit")
                else:
                    with self.assertRaises(ValueError):
                        d.check_result(xml, "unit")
            a, b = root/"a", root/"nested/b"
            b.parent.mkdir()
            for path in (a, b):
                path.touch(mode=0o700)
            self.assertEqual(d.coverage_args([b, a, b, xml], root), [a, "-object", b])
            with self.assertRaises(ValueError):
                d.coverage_args([xml], root)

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
