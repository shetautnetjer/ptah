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

# The shared helper, not a duplicate public wrapper guard, rejects packed bool
# results and void before a worker can write a result.
for api, header in (("ordered_map", "parallel.hpp"),
                    ("ordered_thread_map", "thread_batch.hpp")):
    for body in ("return true;", "return;"):
        source = f'#include "adi/{header}"\n#include <vector>\nint main() {{ std::vector<int> v{{1,2}}; (void)adi::parallel::{api}<int>(v, [](int) {{ {body} }}, 2); }}\n'
        result = subprocess.run(
            [compiler, "-std=c++20", "-I", str(root / "include"), "-fsyntax-only", "-x", "c++", "-"],
            input=source, capture_output=True, text=True,
        )
        if result.returncode == 0 or "use a byte or result struct" not in result.stderr:
            raise SystemExit(f"{api}: missing bool/void rejection for {body}")
print("Both ordered APIs reject bool and void result types.")
