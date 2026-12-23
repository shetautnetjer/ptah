"""Owned fixture; local proof boundary only. Keys are disposable, never production credentials."""
import hashlib, os, pathlib, re, secrets, sqlite3, subprocess, sys, tempfile, concurrent.futures, time, json, platform, contextlib, shutil, random, atexit
if not __debug__ or platform.system() != "Linux" or platform.machine() != "x86_64":
    raise SystemExit("assertions must remain enabled")
root=pathlib.Path(sys.argv[1]).resolve()
gate=pathlib.Path(sys.argv[2]).resolve()
os.umask(0o077)
source_checkout=pathlib.Path(__file__).resolve().parents[2]
if root==source_checkout or source_checkout in root.parents:
    raise SystemExit("private output must be outside source checkout")
parent=root.parent
while not parent.is_dir():parent=parent.parent
if not shutil.which("git"):raise SystemExit("Git required for output safety")
if subprocess.run(["git","-C",str(parent),"rev-parse","--is-inside-work-tree"],capture_output=True).returncode==0:
    raise SystemExit("private output must be outside Git worktrees")
root.mkdir(mode=0o700,exist_ok=False)
ephemeral=[]
@atexit.register
def remove_ephemeral():
    for path in ephemeral:path.unlink(missing_ok=True)
def run(cmd):
    env=os.environ.copy();env.update(DEBUGINFOD_URLS="",LC_ALL="C")
    return subprocess.run(list(map(str,cmd)),check=True,capture_output=True,timeout=30,env=env).stdout
def h(x):return hashlib.sha256(x).hexdigest()
def key(name):
    path=root/(name+".pem")
    ephemeral.append(path)
    run(["openssl","genpkey","-algorithm","ED25519","-out",path])
    der=run(["openssl","pkey","-in",path,"-pubout","-outform","DER"])
    assert der[:12]==bytes.fromhex("302a300506032b6570032100") and len(der)==44
    return path,der[12:].hex()
keys={k:key(k) for k in ("gdb","native","rogue","rogue2")}
db=root/"challenges.sqlite"
def connect():
    return sqlite3.connect(db,timeout=30,isolation_level=None)
with contextlib.closing(connect()) as c:
    c.execute("CREATE TABLE challenge(nonce TEXT PRIMARY KEY, artifact TEXT, revision INTEGER, a INTEGER,b INTEGER,pred INTEGER, deadline REAL, consumed INTEGER NOT NULL DEFAULT 0, verdict TEXT, receipt TEXT)")
    c.execute("CREATE TABLE head(singleton INTEGER PRIMARY KEY CHECK(singleton=1),artifact TEXT,revision INTEGER)")
def set_head(artifact,rev):
    with contextlib.closing(connect()) as c:
        c.execute("BEGIN IMMEDIATE")
        old=c.execute("SELECT revision FROM head WHERE singleton=1").fetchone()
        assert not old or rev>old[0]
        c.execute("INSERT OR REPLACE INTO head VALUES(1,?,?)",(artifact,rev))
        c.execute("COMMIT")
def issue(artifact,rev,a,b,pred,ttl=120):
    nonce=secrets.token_hex(16)
    with contextlib.closing(connect()) as c:
        c.execute("BEGIN IMMEDIATE")
        assert c.execute("SELECT artifact,revision FROM head WHERE singleton=1").fetchone()==(artifact,rev)
        c.execute("INSERT INTO challenge(nonce,artifact,revision,a,b,pred,deadline) VALUES(?,?,?,?,?,?,?)",(nonce,artifact,rev,a,b,pred,time.time()+ttl))
        c.execute("COMMIT")
    return (nonce,artifact,rev,a,b,pred)
def envelope(req,role,value,log,keyname=None):
    nonce,artifact,rev,a,b,_=req
    data=("\n".join(map(str,["ptah-witness-v1",role,nonce,artifact,rev,a,b,value,h(log)]))+"\n").encode()
    folder=pathlib.Path(tempfile.mkdtemp(dir=root))
    msg=folder/"message";sig=folder/"signature";msg.write_bytes(data);(folder/"capture.log").write_bytes(log)
    run(["openssl","pkeyutl","-sign","-rawin","-inkey",keys[keyname or role][0],"-in",msg,"-out",sig])
    return msg,sig
def direct(req,g,n,pins=None):
    p=pins or (keys["gdb"][1],keys["native"][1])
    return run([gate,*req,*p,*g,*n]).decode().strip().split()
def submit(req,g,n):
    with contextlib.closing(connect()) as c:
        c.execute("BEGIN IMMEDIATE")
        row=c.execute("SELECT artifact,revision,a,b,pred,consumed,deadline FROM challenge WHERE nonce=?",(req[0],)).fetchone()
        if not row or row[:-1]!=(*req[1:],0) or row[-1]<=time.time() or c.execute("SELECT artifact,revision FROM head WHERE singleton=1").fetchone()!=tuple(req[1:3]):
            c.execute("ROLLBACK");return ["defer","-"]
        verdict=direct(req,g,n)
        if verdict[0] in ("verified","refuted"):
            if row[-1]<=time.time():
                c.execute("ROLLBACK");return ["defer","-"]
            assert len(verdict)==2 and re.fullmatch("[0-9a-f]{64}",verdict[1])
            assert c.execute("UPDATE challenge SET consumed=1,verdict=?,receipt=? WHERE nonce=? AND consumed=0",(*verdict,req[0])).rowcount==1
        c.execute("COMMIT")
        return verdict
# First failing behavior for old hash-only gate: signed current pair must verify.
artifact=h(b"owned-demo")
set_head(artifact,1)
q=issue(artifact,1,400,1,127)
g=envelope(q,"gdb",127,b"gdb actual");n=envelope(q,"native",127,b"native actual")
assert submit(q,g,n)[0]=="verified", "valid signed pair must verify"
assert submit(q,g,n)==["defer","-"],"replay must defer"
with contextlib.closing(connect()) as c:
    assert c.execute("SELECT verdict,receipt FROM challenge WHERE nonce=?",(q[0],)).fetchone()[0]=="verified"
# Signed pair without authority: wrong key; swapped role; duplicate pin; changed text + unchanged signature.
q=issue(artifact,1,400,1,127)
g=envelope(q,"gdb",127,b"actual gdb");n=envelope(q,"native",127,b"actual native")
rogue=envelope(q,"gdb",127,b"fake","rogue")
assert submit(q,rogue,n)==["defer","-"]
assert submit(q,n,g)==["defer","-"]
assert direct(q,g,n,(keys["gdb"][1],keys["gdb"][1]))==["defer","-"]
rogue_native=envelope(q,"native",127,b"fake","rogue2")
assert submit(q,rogue,rogue_native)==["defer","-"]
# An agent cannot substitute the trusted pins via the broker interface.
try:
    submit(q,rogue,rogue_native,(keys["rogue"][1],keys["rogue2"][1]))
except TypeError:
    pass
else:
    raise AssertionError("coordinator accepted caller-supplied pins")
# The lower-level verifier is deliberately host-configurable; if a trusted host
# selects rogue pins it verifies. This shows why host-owned pin selection matters.
assert direct(q,rogue,rogue_native,(keys["rogue"][1],keys["rogue2"][1]))[0]=="verified"
msg,sig=g
old=msg.read_bytes();msg.write_bytes(old.replace(b"\n127\n",b"\n126\n"))
assert submit(q,g,n)==["defer","-"];msg.write_bytes(old)
# A valid signature over malformed canonical framing is still not an admissible witness.
msg.write_bytes(old+b"trailing")
run(["openssl","pkeyutl","-sign","-rawin","-inkey",keys["gdb"][0],"-in",msg,"-out",sig])
assert submit(q,g,n)==["defer","-"]
msg.write_bytes(old)
run(["openssl","pkeyutl","-sign","-rawin","-inkey",keys["gdb"][0],"-in",msg,"-out",sig])
sig_old=sig.read_bytes();sig.write_bytes(sig_old[:-1])
assert submit(q,g,n)==["defer","-"];sig.write_bytes(sig_old)
assert submit(q,g,n)[0]=="verified"
# Single validly signed false collector versus independent correct witness.
q=issue(artifact,1,400,1,126)
g=envelope(q,"gdb",126,b"fabricated")
n=envelope(q,"native",127,b"actual")
assert submit(q,g,n)==["defer","-"]
# Both trusted keys lying is not solved; explicit negative control.
forged=envelope(q,"native",126,b"fabricated")
assert submit(q,g,forged)[0]=="verified"
# Current pair agrees but contradicts claim.
q=issue(artifact,1,400,1,126)
g=envelope(q,"gdb",127,b"actual");n=envelope(q,"native",127,b"actual")
assert submit(q,g,n)[0]=="refuted"
# Expired challenge, intact signatures.
q=issue(artifact,1,400,1,127,ttl=0)
g=envelope(q,"gdb",127,b"actual");n=envelope(q,"native",127,b"actual")
assert submit(q,g,n)==["defer","-"]
# Concurrent duplicate acceptance race: only one terminal decision, stored for recovery.
q=issue(artifact,1,400,1,127)
g=envelope(q,"gdb",127,b"actual");n=envelope(q,"native",127,b"actual")
with concurrent.futures.ThreadPoolExecutor(8) as pool:
    results=list(pool.map(lambda _:submit(q,g,n),range(8)))
assert sorted(r[0] for r in results)==["defer"]*7+["verified"]
# Two distinct challenges with same artifact/inputs are not interchangeable.
q=issue(artifact,1,400,1,127);q2=issue(artifact,1,400,1,127)
g=envelope(q,"gdb",127,b"actual");n=envelope(q,"native",127,b"actual")
assert submit(q2,g,n)==["defer","-"]
# Stale unconsumed challenge, even if its signatures are valid.
set_head(h(b"owned-demo-new"),2)
assert submit(q,g,n)==["defer","-"]
print("signed mutation, pinned key, role, duplicate key, single-trust conflict, both-trust counterexample, expiry, one-shot concurrency and stale head passed")



if len(sys.argv)==4 and sys.argv[3]=="--controls-only":
    print("signed controls only; no debugger or sandbox qualification")
    raise SystemExit(0)
if len(sys.argv)!=3:
    raise SystemExit("usage: test_gate.py <new private capture dir> <gate binary> [--controls-only]")
# Actual debugger and standalone witnesses, with source-known ABI entry and optimized variants.
source=pathlib.Path(__file__).resolve().parents[1]/"debugger_evidence"/"fixture.cpp"
assert source.is_file()
base=[(0,0),(0,1),(1,0),(127,0),(128,0),(255,0),(256,0),(400,1),(4294967295,0),(4294967295,4294967294)]
rng=random.Random(1481)
base += [(rng.randrange(2**32),rng.randrange(2**32)) for _ in range(6)]
counts={"verified":0,"refuted":0,"defer":0,"replayed":0}
builds=[]
for rev,opt,cap in [(3,"-O0",255),(4,"-O0",127),(5,"-O2",255),(6,"-O2",127)]:
    exe=root/f"owned-rev-{rev}"
    run(["g++","-std=c++20","-g",opt,"-fno-pie","-no-pie",f"-DLIMIT={cap}",source,"-o",exe])
    art=h(exe.read_bytes());set_head(art,rev)
    build={"revision":rev,"binary_sha256":art,"flags":opt,"limit":cap,"cases":[]}
    for i,(a,b) in enumerate(base):
        # On x86-64 SysV, EDI/ESI/EDX carry these 3 uint32 arguments at actual function entry.
        ref=min(cap,max(0,a-b));pred=ref if i%2==0 else ref^1
        req=issue(art,rev,a,b,pred)
        assert h(exe.read_bytes())==art
        glog=run(["gdb","-nx","-nh","-batch","-iex","set auto-load off","-iex","set debuginfod enabled off","-ex","set pagination off","-ex","break *probe_point","-ex",f"run {a} {b}","-ex","printf \"PTAH_OBS %u %u %u\\n\", $edi, $esi, $edx","-ex","continue",exe])
        vals=re.findall(rb"^PTAH_OBS (\d+) (\d+) (\d+)$",glog,re.M)
        assert len(vals)==1 and b"exited normally" in glog
        gv=tuple(map(int,vals[0]));nlog=run([exe,a,b]);nv=tuple(map(int,nlog.split()))
        assert gv==nv==(a,b,ref) and h(exe.read_bytes())==art
        g=envelope(req,"gdb",gv[2],glog);n=envelope(req,"native",nv[2],nlog)
        decision=submit(req,g,n);assert decision[0]==("verified" if pred==ref else "refuted");counts[decision[0]]+=1
        assert submit(req,g,n)==["defer","-"];counts["replayed"]+=1
        build["cases"].append({"a":a,"b":b,"reference":ref,"expected":pred,"verdict":decision[0],"receipt":decision[1]})
    builds.append(build)
# Qualify a restricted agent boundary using installed bubblewrap only. No host paths
# other than the owned read-only exports, scratch and runtime are bound inside.
sandbox={"state":"not-run"}
if shutil.which("bwrap"):
    export=root/"export";export.mkdir()
    scratch=root/"attacker";scratch.mkdir()
    shutil.copyfile(g[0],export/"message");shutil.copyfile(g[1],export/"signature")
    probe=scratch/"probe.py"
    probe.write_text(
        "import pathlib,sys\n"
        "for p in sys.argv[1:]:\n"
        "  try: pathlib.Path(p).read_bytes()\n"
        "  except OSError: pass\n"
        "  else: raise AssertionError(\"private file visible\")\n"
        "try: pathlib.Path(\"/evidence/message\").write_bytes(b\"forge\")\n"
        "except OSError: pass\n"
        "else: raise AssertionError(\"read-only export writable\")\n"
        "msg=pathlib.Path(\"/evidence/message\").read_bytes()\n"
        "pathlib.Path(\"/work/message\").write_bytes(msg.replace(b\"\\n255\\n\",b\"\\n254\\n\")+b\"tampered\")\n"
        "pathlib.Path(\"/work/signature\").write_bytes(pathlib.Path(\"/evidence/signature\").read_bytes())\n"
        "print(\"private keys and ledger hidden; read-only export; scratch forgery emitted\")\n")
    cmd=["bwrap","--unshare-all","--die-with-parent","--new-session","--ro-bind","/usr","/usr",
         "--symlink","usr/bin","/bin","--symlink","usr/lib","/lib","--symlink","usr/lib","/lib64",
         "--proc","/proc","--dev","/dev","--tmpfs","/tmp","--ro-bind",export,"/evidence","--bind",scratch,"/work","--chdir","/work",
         "/usr/bin/python3","-I","/work/probe.py",keys["gdb"][0],keys["native"][0],db]
    message=run(cmd).decode().strip()
    assert "private keys and ledger hidden" in message
    assert direct(req,(scratch/"message",scratch/"signature"),n)==["defer","-"]
    sandbox={"state":"qualified local restricted process","private_keys_and_ledger_hidden":True,"readonly_export":True,"forged_copy_rejected":True}
result={"actual_counts":counts,"builds":builds,"fixture_source_sha256":h(source.read_bytes()),
        "gdb_version":run(["gdb","--version"]).decode().splitlines()[0],
        "gdb_sha256":h(pathlib.Path(shutil.which("gdb")).read_bytes()),"openssl_version":run(["openssl","version"]).decode().strip(),
        "controls":{"wrong_key":"defer","two_rogue_keys_coordinator":"defer","caller_pin_override":"rejected by interface","trusted_host_selects_rogue_pins":"verified (negative)","swapped_roles":"defer","duplicate_key":"defer","mutated_signed_message":"defer","validly_signed_trailing_data":"defer","truncated_signature":"defer","one_signed_liar":"defer","two_signed_liars":"verified (negative)","expired":"defer","concurrent_replays":7,"different_challenge":"defer","unconsumed_stale_head":"defer"},
        "sandbox":sandbox,
        "scope":"trusted local challenge coordinator, two logical distinct role keys but same OS account; not independent security principals or remote/process attestation"}
(root/"results.json").write_text(json.dumps(result,indent=2))
print(json.dumps({k:v for k,v in result.items() if k!="builds"},indent=2))

# Only ephemeral test-generated private keys, not user credentials. Retain public pins and receipts.
(root/"public-pins.json").write_text(json.dumps({k:v[1] for k,v in keys.items()},indent=2))
for path,_ in keys.values():path.unlink()
assert not any(path.exists() for path,_ in keys.values())
