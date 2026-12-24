"""Exercise installed CLI, bound fixture and fail-closed stale control."""
import json, subprocess, sys
from pathlib import Path
root=Path(__file__).resolve().parents[1]
prefix=Path(sys.argv[1]).resolve()
exe=prefix/"bin/ptah"; verifier=prefix/"bin/ptah-verify"
for script, target in [("ptah_regression.py",verifier),("ptah_frontend_regression.py",exe),("ptah_contract_regression.py",exe)]:
    subprocess.run([sys.executable,"-B",str(root/"tests"/script),str(target)],check=True)
example=prefix/"share/ptah/examples"
for name,rc,verdict,value in [("current.snapshot",0,"verified",18),("stale.snapshot",2,"deferred",None)]:
    r=subprocess.run([str(exe),"--run",str(example/"budget.ptah"),str(example/name),"--contract",str(example/"host.contract")],text=True,capture_output=True)
    if r.returncode!=rc: raise SystemExit(f"example {name} exit={r.returncode}: {r.stderr}")
    data=json.loads(r.stdout)
    if data["verdict"]!=verdict or data["value"]!=value: raise SystemExit(f"incorrect example release {name}: {data}")
print("Installed contract fixture: current 18, stale null")
trace=prefix/"bin/ptah-trace"
if "--git-trace" in sys.argv[2:] and not trace.is_file():
    raise SystemExit(f"missing installed trace binary: {trace}")
if trace.is_file():
    subprocess.run([sys.executable,"-I",str(root/"tests"/"trace_git.py"),str(trace)],check=True)
