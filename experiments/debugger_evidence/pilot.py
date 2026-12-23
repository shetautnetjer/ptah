"""Controlled local debugger spike; no arbitrary binary input or attach."""
import hashlib, json, pathlib, subprocess, re, copy, os, platform, shutil
if not __debug__ or platform.system()!="Linux" or platform.machine()!="x86_64":
    raise SystemExit("requires assertions and Linux x86-64")
root=pathlib.Path(__file__).resolve().parent
binder=root/"bind-receipt"
def digest(b):return hashlib.sha256(b).hexdigest()
def filehash(p):return digest(p.read_bytes())
def encode(d):return json.dumps(d,sort_keys=True,separators=(",",":")).encode()
def run(cmd):
    env=os.environ.copy();env["DEBUGINFOD_URLS"]="";env["LC_ALL"]="C"
    return subprocess.run(cmd,cwd=root,check=True,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=20,env=env).stdout
def expected(rev,a,b):return min(255 if rev==1 else 127,max(0,a-b))
cases=[(0,0),(0,1),(1,0),(127,0),(128,0),(255,0),(256,0),(400,1),(4294967295,0),(4294967295,4294967294)]
tools={"gdb":run(["gdb","--version"]).splitlines()[0],
       "gdb_sha256":filehash(pathlib.Path(shutil.which("gdb"))),
       "zword_sha256":filehash(pathlib.Path(shutil.which("zword"))),
       "compiler":run(["g++","--version"]).splitlines()[0],
       "binder_sha256":filehash(binder)}
binary={r:filehash(root/f"rev{r}") for r in (1,2)}
static={}
for r in (1,2):
    p=root/f"rev{r}.zword.json"
    d=json.loads(p.read_text())
    assert d["binary_id"]==binary[r] and d["function"]["name"]=="f3"
    assert d["analysis_status"]=="complete" and d["decompilation"]["ir_status"]=="complete"
    assert d["graph"]["status"]=="complete" and d["complete_text"]
    static[r]=filehash(p)
def capture(rev,a,b):
    target=root/f"rev{rev}"
    assert filehash(target)==binary[rev]
    log=run(["gdb","-nx","-nh","-batch","-iex","set auto-load off","-iex","set debuginfod enabled off","-ex","set pagination off","-ex","break probe_point","-ex",f"run {a} {b}","-ex","printf \"PTAH_OBS %u %u %u\\n\",a,b,result","-ex","continue",str(target)])
    v=re.findall(r"^PTAH_OBS (\d+) (\d+) (\d+)$",log,re.M)
    assert len(v)==1 and tuple(map(int,v[0][:2]))==(a,b)
    assert "exited normally" in log
    # independent native command-line observation on the same owned executable
    actual=tuple(map(int,run([str(target),str(a),str(b)]).split()))
    assert actual==tuple(map(int,v[0]))
    assert filehash(target)==binary[rev]
    return {"revision":rev,"binary":binary[rev],"static":static[rev],"args":[a,b],"observed":actual[2],"log":log,"log_hash":digest(log.encode())}
def accept(record,rev,a,b,pred):
    # The collector is trusted here; this is not a digital signature or a live-process attestation.
    if filehash(binder)!=tools["binder_sha256"] or record["revision"]!=rev or record["binary"]!=binary[rev] or record["static"]!=static[rev] or record["args"]!=[a,b] or filehash(root/f"rev{rev}")!=binary[rev] or filehash(root/f"rev{rev}.zword.json")!=static[rev] or digest(record["log"].encode())!=record["log_hash"]:
        return ["defer","-"]
    v=re.findall(r"^PTAH_OBS (\d+) (\d+) (\d+)$",record["log"],re.M)
    if len(v)!=1 or tuple(map(int,v[0]))!=(a,b,record["observed"]):
        return ["defer","-"]
    context=digest(encode({"schema":"owned-gdb-pilot/v1","tools":tools,"source":filehash(root/"fixture.cpp"),"limit":255 if rev==1 else 127,"revision":rev,"log":record["log_hash"]}))
    # Reuse PTAH-12 native binder: revision 2 denotes fresh within this check; actual revision is in bound context.
    return run([str(binder),binary[rev],static[rev],filehash(pathlib.Path(__file__)),context,"f3",str(a),str(b),str(pred),str(record["observed"]),"2"]).strip().split()
records={(r,a,b):capture(r,a,b) for r in (1,2) for a,b in cases}
(root/"private-capture.json").write_text(json.dumps(list(records.values()),indent=2))
receipts=[]
for (r,a,b),rec in records.items():
    ok=accept(rec,r,a,b,expected(r,a,b))
    assert ok[0]=="verified" and ok[1]!="-"
    assert accept(rec,r,a,b,expected(r,a,b))==ok
    bad=accept(rec,r,a,b,expected(r,a,b)^1)
    assert bad[0]=="refuted"
    receipts.append({"rev":r,"args":[a,b],"verified":ok,"wrong":bad})
# old revision even if value coincides; wrong input and modified raw log; forged typed value rejected.
for a,b in cases:
    rec=records[1,a,b]
    assert accept(rec,2,a,b,expected(2,a,b))==["defer","-"]
for change in ("log","observed","static","binary","args"):
    rec=copy.deepcopy(records[2,400,1])
    rec[change]={"log":"altered","observed":126,"static":"0"*64,"binary":"0"*64,"args":[400,2]}[change]
    assert accept(rec,2,400,1,127)==["defer","-"]
same=sum(expected(1,a,b)==expected(2,a,b) for a,b in cases)
assert same>0 and same<len(cases)
assert all(accept(records[1,a,b],1,a,b,expected(1,a,b))[1]!=accept(records[2,a,b],2,a,b,expected(2,a,b))[1] for a,b in cases)
# Explicit trust-boundary negative control: a compromised collector that rewrites
# both the value and log and recomputes the hash can still trick this checker.
forged=copy.deepcopy(records[2,400,1])
forged["observed"]=126
forged["log"]=forged["log"].replace("PTAH_OBS 400 1 127","PTAH_OBS 400 1 126")
forged["log_hash"]=digest(forged["log"].encode())
assert accept(forged,2,400,1,126)[0]=="verified"
result={"compromised_collector_can_forge":True,"verified_gdb_observations":len(records),"refuted_wrong_predictions":len(records),"deferred_old_revision":len(cases),"old_revision_same_value":same,"deferred_mutations":5,"distinct_receipts_across_revisions":len(cases),"binary_sha256":binary,"zword_json_sha256":static,"receipts":receipts,"limitations":"owned non-PIE debug fixtures, trusted collector, no live process attestation, no proof of decompiler semantics or ABI"}
(root/"results.json").write_text(json.dumps(result,indent=2))
print(json.dumps({k:v for k,v in result.items() if k!="receipts"},indent=2))
