import pathlib,subprocess,tempfile,json,unittest,sys,random
BINARY=pathlib.Path(sys.argv.pop(1)).resolve()
PROGRAM="""ptah 1
observe count i64 dataset read ledger count
observe alive bool file read observer exists
let allocated = count * 2
verify memory_ok = count == 9
verify world_ok = alive == true
verify plan_ok = allocated == 18 after memory_ok world_ok
emit memory_ok
emit world_ok
emit plan_ok
"""
HEAD="""head dataset read ledger 2
head file read observer 4
obs dataset read ledger count 2 direct settled i64 9
obs file read observer exists 4 direct settled bool true
"""
class TestPtah(unittest.TestCase):
 def run_lang(self,prog=PROGRAM,snap=HEAD,check=False):
  with tempfile.TemporaryDirectory() as d:
   f=pathlib.Path(d);(f/'a.ptah').write_text(prog);(f/'snapshot').write_text(snap)
   p=subprocess.run([str(BINARY), '--check' if check else '--run',str(f/'a.ptah')]+([] if check else [str(f/'snapshot')]),capture_output=True,text=True)
   data=[json.loads(x) for x in p.stdout.splitlines()] if not check and p.stdout else []
   return p.returncode,data,p.stderr
 def test_initial_program(self):
  rc,out,err=self.run_lang();self.assertEqual(rc,0,err);self.assertEqual([r['verdict'] for r in out],['verified']*3);self.assertTrue(all(len(r['receipt'])==64 for r in out));self.assertEqual(self.run_lang()[1],out)
 def test_false_and_dependency(self):
  rc,out,_=self.run_lang(snap=HEAD.replace('i64 9','i64 8'))
  self.assertEqual(rc,2);self.assertEqual([r['verdict'] for r in out],['refuted','verified','deferred'])
 def test_stale_missing_prediction_conflict(self):
  for changed in [HEAD.replace('count 2 direct','count 1 direct'),HEAD.replace('count 2 direct','count 2 predicted'),HEAD.replace('obs dataset read ledger count 2 direct settled i64 9\n',''),HEAD+'obs dataset read ledger count 2 direct settled i64 8\n',HEAD.replace('head dataset read ledger 2','head dataset read ledger 0'),HEAD.replace('count 2 direct settled','count 2 direct pending')]:
   rc,out,_=self.run_lang(snap=changed);self.assertEqual(rc,2);self.assertEqual([r['verdict'] for r in out],['deferred','verified','deferred'])
 def test_receipt_changes_revision_program(self):
  a=self.run_lang()[1];b=self.run_lang(snap=HEAD.replace('head dataset read ledger 2','head dataset read ledger 3').replace('count 2 direct','count 3 direct'))[1];c=self.run_lang(PROGRAM+'# new program\n')[1]
  self.assertNotEqual(a[0]['receipt'],b[0]['receipt']);self.assertNotEqual(a[2]['receipt'],b[2]['receipt']);self.assertEqual(a[1]['receipt'],b[1]['receipt']);self.assertNotEqual(a[2]['receipt'],c[2]['receipt'])
 def test_arithmetic_guards(self):
  for expr in ['9223372036854775807 + 1','-9223372036854775808 - 1','9223372036854775807 * 2','7 / 0','-9223372036854775808 / -1']:
   p='ptah 1\nlet x = '+expr+'\nverify v = x == 0\nemit v\n';rc,out,_=self.run_lang(p,'');self.assertEqual(rc,2);self.assertEqual(out[0]['verdict'],'deferred')
 def test_compile_errors(self):
  for p in ['ptah 2\n','ptah 1\nlet x = unknown + 1\n','ptah 1\nlet x = true + 1\n','ptah 1\nverify x = true == 1\nemit x\n','ptah 1\nverify x = true == true after future\nemit x\n','ptah 1\nlet x = 1 + 2\nlet x = 2 + 2\n','ptah 1\nexec rm something\n','ptah 1\nverify x = true == true\nemit unknown\n','ptah 1\nobserve __x i64 data read ledger count\n']:
   rc,_,_=self.run_lang(p,'',True);self.assertEqual(rc,1,p)
 def test_text_and_order(self):
  p='ptah 1\nobserve branch text repo read git branch\nverify correct = branch == s:main\nverify cheap = 5 < 8 after correct\nemit cheap\n';s='head repo read git 1\nobs repo read git branch 1 direct settled text s:main\n';rc,out,_=self.run_lang(p,s);self.assertEqual(rc,0);self.assertEqual(out[0]['verdict'],'verified')
 def test_bad_snapshot(self):
  for s in [HEAD+'head dataset read ledger 5\n',HEAD.replace('i64 9','i64 notnum'),HEAD.replace('count 2 direct','count 2 madeup')]:
   rc,_,_=self.run_lang(snap=s);self.assertEqual(rc,1)
 def test_checked_yield(self):
  p=PROGRAM+'yield allocated after plan_ok\n';rc,out,_=self.run_lang(p);self.assertEqual(rc,0);self.assertEqual(out[-1]['value'],18);self.assertEqual(out[-1]['type'],'i64');self.assertEqual(out[-1]['verdict'],'verified');self.assertEqual(len(out[-1]['receipt']),64)
  rc,out,_=self.run_lang(p,HEAD.replace('i64 9','i64 8'));self.assertEqual(rc,2);self.assertIsNone(out[-1]['value']);self.assertEqual(out[-1]['verdict'],'deferred')
  p='ptah 1\nlet x = 9 + 1\nyield x\n';self.assertEqual(self.run_lang(p,'',True)[0],1)
 def test_reserved_symbols_and_heads(self):
  self.assertEqual(self.run_lang('ptah 1\nlet true = 1 + 2\nverify x = true == true\nemit x\n','',True)[0],1)
  self.assertEqual(self.run_lang(snap=HEAD.replace('head dataset read ledger 2','head dataset read ledger 02'))[0],1)
 def test_independent_integer_oracle(self):
  rng=random.Random(40404);lo=-(1<<63);hi=(1<<63)-1;pool=[lo,lo+1,-1,0,1,2,hi-1,hi]
  for batch in range(10):
   lines=['ptah 1'];expected=[]
   for j in range(60):
    i=batch*60+j;op=['+','-','*','/'][i%4]
    a=rng.choice(pool) if i%3==0 else rng.randint(lo,hi);b=rng.choice(pool) if i%5==0 else (rng.randint(-1000,1000) if i%2 else rng.randint(lo,hi))
    if op=='+':x=a+b
    elif op=='-':x=a-b
    elif op=='*':x=a*b
    else:x=None if b==0 else (abs(a)//abs(b))*(-1 if (a<0)!=(b<0) else 1)
    if x is not None and not lo<=x<=hi:x=None
    expected.append(x);lines += [f'let x{j} = {a} {op} {b}',f'verify v{j} = x{j} == {x if x is not None else 0}',f'yield x{j} after v{j}']
   rc,rows,err=self.run_lang('\n'.join(lines)+'\n','');self.assertIn(rc,[0,2],err);self.assertEqual(len(rows),60)
   for row,x in zip(rows,expected):self.assertEqual(row['verdict'],'deferred' if x is None else 'verified');self.assertEqual(row['value'],x)
if __name__=='__main__':unittest.main(verbosity=2)
