import z3 as z
import ctypes as C, json, pathlib, argparse
if not __debug__: raise SystemExit("assertions must remain enabled")
import platform
if platform.system() != "Linux" or platform.machine().lower() not in {"x86_64","amd64"}:
    raise SystemExit("owned binary fixture requires x86-64 Linux SysV ABI")
parser=argparse.ArgumentParser(description="Manually transcribed bounded instruction models; not a machine-code verifier.")
parser.add_argument("--work",required=True,type=pathlib.Path)
work=parser.parse_args().work.resolve()
x,y=z.BitVecs('x y',32)
v=lambda k:z.BitVecVal(k,32)
B=lambda cond:z.If(cond,v(1),v(0))
# Models transcribed from listed branches/condition-code and word operations.
q=z.UDiv(x,y);r=z.URem(x,y)
sbb=q-v(0xffffffff)-B(z.ULT(r,v(1)))
g0=z.If(z.UGT(x,v(1000000)),v(0),B(z.UGE(v(1000000)-x,y)))
c0=B(z.And(z.ULT(x,v(1000001)),z.ULE(y,v(1000000)-x)))
g1=z.If(y==0,v(0xffffffff),sbb);c1=g1
g2=z.If((x&7)!=5,v(0),z.If((y&128)!=0,v(0),B(z.LShR(x,8)==z.LShR(y,8))))
c2=B(z.And((((x&7)^5)|(y&128))==0,z.ULT(x^y,v(256))))
tmp=z.If(z.ULT(y,x),x-y,v(0))
g3=z.If(z.ULT(y,x),z.If(z.ULE(tmp,v(255)),tmp,v(255)),v(0))
c3=z.If(z.UGT(x,y),z.If(z.ULT(x-y,v(255)),x-y,v(255)),v(0))
candidate=[B(z.And(z.ULE(x,v(1000000)),z.ULE(y,v(1000000)-x))),
 z.If(y==0,v(0xffffffff),q+B(r!=0)),
 B(z.And(x&7==5,y&128==0,z.LShR(x,8)==z.LShR(y,8))),
 z.If(z.ULE(x,y),v(0),z.If(z.UGT(x-y,v(255)),v(255),x-y))]
mutations=[B(z.ULE(x+y,v(1000000))),z.If(y==0,v(0xffffffff),q),B(z.And(x&7==5,y&128==0)),z.If(z.UGT(x-y,v(255)),v(255),x-y)]
results=[]
for cc,model in [('gcc',[g0,g1,g2,g3]),('clang',[c0,c1,c2,c3])]:
 for i,(m,p,wrong) in enumerate(zip(model,candidate,mutations)):
  s=z.Solver();s.set(timeout=10000);s.add(m!=p);got=s.check();assert got==z.unsat,(cc,i,got)
  t=z.Solver();t.set(timeout=10000);t.add(m!=wrong);got=t.check();assert got==z.sat,(cc,i,got)
  model0=t.model();a,b=[model0.eval(k,model_completion=True).as_long() for k in (x,y)]
  lib=C.CDLL(str((work/'owner'/f'{cc}.so').resolve()));fn=getattr(lib,f'f{i}');fn.argtypes=[C.c_uint32,C.c_uint32];fn.restype=C.c_uint32
  truth=fn(a,b);val=model0.eval(m,model_completion=True).as_long();bad=model0.eval(wrong,model_completion=True).as_long();assert truth==val and truth!=bad
  results.append(dict(compiler=cc,function=f'f{i}',candidate='UNSAT difference in transcribed model',mutant='SAT difference replayed on native binary',a=a,b=b,native=truth,wrong=bad))
print(json.dumps(results,indent=2));(work/'proof-results.json').write_text(json.dumps(results,indent=2))
