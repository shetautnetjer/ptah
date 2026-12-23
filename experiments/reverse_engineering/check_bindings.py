import argparse,ctypes,json,pathlib,subprocess,hashlib,copy
if not __debug__: raise SystemExit("assertions must remain enabled")
import platform
if platform.system() != "Linux" or platform.machine().lower() not in {"x86_64","amd64"}:
    raise SystemExit("owned binary fixture requires x86-64 Linux SysV ABI")
p=argparse.ArgumentParser()
p.add_argument("--work",required=True,type=pathlib.Path)
p.add_argument("--binder",required=True,type=pathlib.Path)
a=p.parse_args();work=a.work.resolve();exe=a.binder.resolve()
manifest=json.loads((work/"binary-manifest.json").read_text())
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def validate_manifest(m):
    if m["candidate_sha256"]!=digest(pathlib.Path(__file__).with_name("evaluate.py")):
        raise ValueError("candidate digest mismatch")
    for cc,compiler in (("gcc","g++"),("clang","clang++")):
        entry=m[cc]; context=entry["context"]
        if entry["binary_sha256"]!=digest(work/"owner"/f"{cc}.so") or entry["disassembly_sha256"]!=digest(work/f"{cc}.disasm.txt"):
            raise ValueError("artifact digest mismatch")
        expected_context={"abi":"sysv-x86_64-linux-u32-u32",
                          "source_sha256":digest(pathlib.Path(__file__).with_name("fixture.cpp")),
                          "compiler":subprocess.check_output([compiler,"--version"],text=True).splitlines()[0],
                          "flags":["-std=c++20","-O3","-fPIC","-shared"],"strip":"--strip-unneeded"}
        if context!=expected_context or entry["context_sha256"]!=hashlib.sha256(json.dumps(context,sort_keys=True,separators=(",",":")).encode()).hexdigest():
            raise ValueError("build context mismatch")
validate_manifest(manifest)
tamper=copy.deepcopy(manifest)
tamper["gcc"]["binary_sha256"]=manifest["clang"]["binary_sha256"]
try:
    validate_manifest(tamper)
except ValueError:
    pass
else:
    raise AssertionError("replaced artifact digest accepted")
def run(cc,expected,revision):
    native=ctypes.CDLL(str(work/"owner"/f"{cc}.so"))
    f=native.f1;f.argtypes=(ctypes.c_uint32,ctypes.c_uint32);f.restype=ctypes.c_uint32
    observed=f(1,2)
    r=subprocess.run([str(exe),manifest[cc]["binary_sha256"],manifest[cc]["disassembly_sha256"],manifest["candidate_sha256"],manifest[cc]["context_sha256"],"f1","1","2",str(expected),str(observed),str(revision)],check=True,text=True,capture_output=True)
    return r.stdout.strip().split()
gcc=run("gcc",1,2);clang=run("clang",1,2)
assert gcc[0]==clang[0]=="verified" and gcc[1]!=clang[1] and gcc[2]!=clang[2]
assert run("gcc",1,2)==gcc
assert run("gcc",0,2)[0]=="refuted"
assert run("gcc",1,1)[:2]==["defer","-"]
r={"replaced_artifact_digest_rejected_before_load":True,"same_output_distinct_artifacts":True,"deterministic_replay":True,"wrong_candidate_refuted":True,"stale_no_receipt":True,"gcc":gcc,"clang":clang}
(work/"bound-receipts.json").write_text(json.dumps(r,indent=2))
print(json.dumps(r,indent=2))
