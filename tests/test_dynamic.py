"""The selection map must never define its own full replay oracle."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"benchmarks"/"dynamic"))
with patch.dict(os.environ, PTAH_WORK="."):
    from evaluate import inventory


class Inventory(unittest.TestCase):
    def test_missing_and_duplicate(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path/"coverage.json").write_text('{"one":{}}')
            for names in ([], ["one","two"], ["one","one"], ["two"], ["one"]):
                (path/"inventory.json").write_text(json.dumps([{"name": n} for n in names]))
                if names == ["one"]:
                    self.assertEqual(inventory(path), names)
                else:
                    with self.assertRaises(ValueError):
                        inventory(path)


if __name__ == "__main__":
    unittest.main()
