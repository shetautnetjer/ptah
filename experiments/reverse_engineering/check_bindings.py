import argparse,ctypes,json,pathlib,subprocess
p=argparse.ArgumentParser()
p.add_argument("--work",required=True,type=pathlib.Path)
p.add_argument("--binder",required=True,type=pathlib.Path)
a=p.parse_args();work=a.work.resolve();exe=a.binder.resolve()
manifest=json.loads((work/"binary-manifest.json").read_text())
def run(cc,expected,revision):
    native=ctypes.CDLL(str(work/"owner"/f"{cc}.so"))
    f=native.f1;f.argtypes=(ctypes.c_uint32,ctypes.c_uint32);f.restype=ctypes.c_uint32
    observed=f(1,2)
    r=subprocess.run([str(exe),manifest[cc]["binary_sha256"],manifest[cc]["disassembly_sha256"],manifest["candidate_sha256"],"f1","1","2",str(expected),str(observed),str(revision)],check=True,text=True,capture_output=True)
    return r.stdout.strip().split()
gcc=run("gcc",1,2);clang=run("clang",1,2)
assert gcc[0]==clang[0]=="verified" and gcc[1]!=clang[1] and gcc[2]!=clang[2]
assert run("gcc",1,2)==gcc
assert run("gcc",0,2)[0]=="refuted"
assert run("gcc",1,1)[:2]==["defer","-"]
r={"same_output_distinct_artifacts":True,"deterministic_replay":True,"wrong_candidate_refuted":True,"stale_no_receipt":True,"gcc":gcc,"clang":clang}
(work/"bound-receipts.json").write_text(json.dumps(r,indent=2))
print(json.dumps(r,indent=2))
