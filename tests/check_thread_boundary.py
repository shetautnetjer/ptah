"""Guard the native core and inventory SDK against macro-dependent OpenMP headers."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
compiler = sys.argv[1]
sources = (root / "src/ptah.cpp", root / "include/adi/inventory.hpp")
for source in sources:
    dependencies = subprocess.run(
        [compiler, "-std=c++20", "-I", str(root / "include"), "-MM", "-x", "c++", str(source)],
        check=True, capture_output=True, text=True,
    ).stdout
    if "/adi/parallel.hpp" in dependencies:
        raise SystemExit(f"{source.name}: core/inventory depends on macro-variable OpenMP header")
print("Core and inventory use macro-neutral threading dependencies.")
