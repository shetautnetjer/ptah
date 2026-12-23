"""Exercise the installed protocol and the LANG replay adapter from fresh processes."""

import itertools
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = sys.argv[1]
adapter = Path(__file__).resolve().parents[1] / "tools" / "ptah_lang.py"
test_cases = []


def case(records, want="defer", head="9"):
    line = f"editor\tread\tregistry\t{head}\t{records}\n"
    test_cases.append((line, want))


current = "editor,read,registry,9,settled,allow"
denied = current.replace("allow", "deny")
case("-")
case(current, "allow")
case(denied, "deny")
case(current + ";" + current, "allow")
case(current + ";" + denied)
case(denied + ";" + current)
for h in ["0", "", "09", "10", "8", "-1", "9.0", "18446744073709551616"]:
    case(current, head=h)
for state in ["failed", "pending", "unknown"]:
    case(current + ";" + current.replace("settled", state))
case(current.replace("allow", "unknown"))
case(current + ";malformed")
case(current + ";" + current.replace(",9,", ",10,"))
for key in ["editor", "read", "registry"]:
    foreign = denied.replace(key, "foreign")
    case(foreign)
    for records in itertools.permutations([current, denied.replace(",9,", ",8,"), foreign]):
        case(";".join(records), "allow")
test_cases.extend([("\n", "defer"), ("extra\tfields\n", "defer")])
out = subprocess.run([exe], input="".join(line for line, _ in test_cases),
                     text=True, capture_output=True, check=True).stdout.splitlines()
if out != [want for _, want in test_cases]:
    raise SystemExit(f"wrong CLI decisions: {out!r}")
print(f"{len(test_cases)} TSV checks passed")

test_cases.clear()
witness = current.replace("registry", "witness")
negative = witness.replace("allow", "deny")
case(current + ";" + witness, "allow")
case(negative + ";" + denied, "deny")
case(current + ";" + negative)
case(denied + ";" + witness)
case(current)
case(witness)
case(current + ";" + witness.replace("settled", "pending"))
case(current + ";" + witness.replace("read", "write"))
case(current + ";" + witness.replace(",9,", ",8,"))
case(current + ";" + witness.replace(",9,", ",10,"))
case(current + ";" + witness + ";" + negative)
test_cases.append((f"editor\tread\twitness\t9\t{witness}\n", "defer"))
out = subprocess.run([exe, "--corroborate"], input="".join(line for line, _ in test_cases),
                     text=True, capture_output=True, check=True).stdout.splitlines()
if out != [want for _, want in test_cases]:
    raise SystemExit(f"wrong corroboration decisions: {out!r}")
print(f"{len(test_cases)} corroboration checks passed")

with tempfile.TemporaryDirectory() as temp:
    claims, obs = Path(temp) / "claims.json", Path(temp) / "obs.json"
    key = {"fn": "render", "args": {"theme": "mono", "width": 32}}
    claims.write_text(json.dumps([{**key, "expected": "ready"}]))
    base = {**key, "observed": "ready", "revision": 2}
    bad = {**base, "observed": "different"}
    for records, expected in [
        ([base], "verified"),
        ([bad], "refuted"),
        ([{**base, "revision": 1}], "defer"),
        ([{**base, "args": {"width": 0}}], "defer"),
        ([base, bad], "defer"),
        ([], "defer"),
    ]:
        obs.write_text(json.dumps(records))
        child = subprocess.run([sys.executable, str(adapter), exe, str(claims), str(obs), "--head", "2"],
                               text=True, capture_output=True)
        if child.returncode != int(expected != "verified") or json.loads(child.stdout) != [expected]:
            raise SystemExit(f"bad replay for {expected}: {child.stdout} {child.stderr}")
print("6 LANG adapter checks passed")
