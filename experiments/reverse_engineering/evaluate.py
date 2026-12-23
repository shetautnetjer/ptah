import ctypes as C, itertools, random, subprocess, json, pathlib, collections, argparse, hashlib
if not __debug__: raise SystemExit("assertions must remain enabled")
import platform
if platform.system() != "Linux" or platform.machine().lower() not in {"x86_64","amd64"}:
    raise SystemExit("owned binary fixture requires x86-64 Linux SysV ABI")
parser=argparse.ArgumentParser(description="Controlled tests of our four owned synthetic functions.")
parser.add_argument("--work",required=True,type=pathlib.Path)
parser.add_argument("--ptah-verify",required=True,type=pathlib.Path)
args=parser.parse_args()
work=args.work.resolve()
work.mkdir(parents=True,exist_ok=True)
R=random.Random(1212); U=0xffffffff
source=pathlib.Path(__file__).with_name("fixture.cpp")
owner=work/"owner";owner.mkdir(exist_ok=True)
for cc,compiler in (("gcc","g++"),("clang","clang++")):
    so=owner/f"{cc}.so"
    subprocess.run([compiler,"-std=c++20","-O3","-fPIC","-shared",str(source),"-o",str(so)],check=True)
    subprocess.run(["strip","--strip-unneeded",str(so)],check=True)
    with (work/f"{cc}.disasm.txt").open("w") as f:
        subprocess.run(["objdump","-d","-M","intel",str(so)],stdout=f,check=True)
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def context_hash(context):
    return hashlib.sha256(json.dumps(context,sort_keys=True,separators=(",",":")).encode()).hexdigest()
manifest={}
for cc,compiler in (("gcc","g++"),("clang","clang++")):
    context={"abi":"sysv-x86_64-linux-u32-u32", "source_sha256":digest(source),
             "compiler":subprocess.check_output([compiler,"--version"],text=True).splitlines()[0],
             "flags":["-std=c++20","-O3","-fPIC","-shared"],"strip":"--strip-unneeded"}
    manifest[cc]={"binary_sha256":digest(owner/f"{cc}.so"),
                  "disassembly_sha256":digest(work/f"{cc}.disasm.txt"),
                  "context":context,"context_sha256":context_hash(context)}
manifest["candidate_sha256"]=digest(pathlib.Path(__file__))
(work/"binary-manifest.json").write_text(json.dumps(manifest,indent=2))
# Independently supplied blinded reviewer candidate, no adjustment after holdout construction.
def f0(a,b):return int(a<=1_000_000 and b<=1_000_000-a)
def f1(a,b):return U if b==0 else a//b+int(a%b!=0)
def f2(a,b):return int((a&7)==5 and (b&0x80)==0 and (a>>8)==(b>>8))
def f3(a,b):return min(255,max(0,a-b))
candidate=[f0,f1,f2,f3]
wrong=[
 lambda a,b:int((a+b)&U<=1_000_000),
 lambda a,b:U if not b else a//b,
 lambda a,b:int((a&7)==5 and (b&0x80)==0),
 lambda a,b:min(255,(a-b)&U)
]
edges=[0,1,2,5,7,127,128,255,256,257,999999,1000000,1000001,2**31-1,2**31,U-1,U]
pairs=[]
for i in range(4):
 rows=list(itertools.product(edges,repeat=2))
 while len(rows)<4096:
  n=len(rows)
  if i==0 and n%3==0:
   a=R.randrange(1000002);b=max(0,1000000-a+R.randrange(-2,3))
  elif i==1 and n%3==0:
   b=R.randrange(1,65536);q=R.randrange(0,65536);a=min(U,q*b+R.randrange(0,b))
  elif i==2 and n%3==0:
   high=R.randrange(1<<24)<<8;a=high|5|R.randrange(32)*8;b=high|R.randrange(128)
   if n%2: b^=1<<R.randrange(7,32)
  elif i==3 and n%3==0:
   a=R.randrange(U+1);b=max(0,min(U,a+R.randrange(-260,261)))
  else:a=R.randrange(U+1);b=R.randrange(U+1)
  rows.append((a,b))
 pairs.append(rows)
libs={}
for cc in ('gcc','clang'):
 l=C.CDLL(str((owner/f'{cc}.so').resolve()))
 libs[cc]=[]
 for i in range(4):
  f=getattr(l,f'f{i}');f.argtypes=[C.c_uint32,C.c_uint32];f.restype=C.c_uint32;libs[cc].append(f)
lines=[];expected=[];counts={};wrongcounts={};ex={}
for cc,fs in libs.items():
 for i,f in enumerate(fs):
  count=0;miss=0
  for j,(a,b) in enumerate(pairs[i]):
   v=f(a,b);p=candidate[i](a,b);q=wrong[i](a,b)
   assert v==p,(cc,i,a,b,v,p)
   count+=1
   key=hashlib.sha256(json.dumps([manifest[cc],manifest['candidate_sha256'],f'f{i}',a,b],sort_keys=True,separators=(',',':')).encode()).hexdigest()
   lines.append(f'{key}\tread\tindependent\t2\t{key},read,independent,2,settled,v{v}\tv{p}');expected.append('verified')
   key+='mut';lines.append(f'{key}\tread\tindependent\t2\t{key},read,independent,2,settled,v{v}\tv{q}')
   verdict='verified' if q==v else 'refuted';expected.append(verdict)
   if q!=v:
    miss+=1;ex.setdefault(f'f{i}',{'a':a,'b':b,'native':v,'wrong':q})
  counts[f'{cc}f{i}']=count;wrongcounts[f'{cc}f{i}']=miss
# Evidence boundary: same output still cannot release on stale/replaced source.
for state,record in [('stale','stale,read,independent,1,settled,v1'),('wrongsource','wrongsource,read,other,2,settled,v1'),('conflict','conflict,read,independent,2,settled,v1;conflict,read,independent,2,settled,v0')]:
 lines.append(f'{state}\tread\tindependent\t2\t{record}\tv1');expected.append('defer')
native=args.ptah_verify.resolve()
run=subprocess.run([str(native),'--text'],input='\n'.join(lines)+'\n',text=True,capture_output=True,check=True)
actual=run.stdout.splitlines();assert actual==expected
(work/'binary-receipts.txt').write_text(run.stdout)
result={'candidate_matches':counts,'mutated_misses':wrongcounts,'counterexamples':ex,'receipt_counts':dict(collections.Counter(actual)),'native_calls':sum(counts.values())}
(work/'reverse-results.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
