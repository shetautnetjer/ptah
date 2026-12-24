import json,pathlib,subprocess,tempfile,sys,unittest
BINARY=pathlib.Path(sys.argv.pop(1)).resolve()
subprocess.run([sys.executable,"-B",str(pathlib.Path(__file__).with_name("inventory_regression.py")),str(BINARY)],check=True)
subprocess.run([sys.executable,"-B",str(pathlib.Path(__file__).with_name("require_equal.py")),str(BINARY)],check=True)
subprocess.run([sys.executable,"-B",str(pathlib.Path(__file__).with_name("coverage_regression.py")),str(BINARY)],check=True)
PROGRAM="""ptah 1
observe count i64 dataset read ledger count
let units = count * 2
verify consent_ok = true == true
yield units after consent_ok
"""
CONTRACT="""contract 1
output units i64
require units consent bool memory read policy consent true
derive units i64 dataset read ledger count * 2
"""
HEAD="""head dataset read ledger 2
obs dataset read ledger count 2 direct settled i64 9
head memory read policy 2
"""
class ContractTests(unittest.TestCase):
 def run_it(self,consent='obs memory read policy consent 2 direct settled bool true\n',prog=PROGRAM,contract=CONTRACT,head=HEAD):
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);(p/'prog').write_text(prog);(p/'snap').write_text(head+consent);(p/'contract').write_text(contract)
   r=subprocess.run([str(BINARY),'--run',str(p/'prog'),str(p/'snap'),'--contract',str(p/'contract')],capture_output=True,text=True)
   return r.returncode,[json.loads(x) for x in r.stdout.splitlines()] if r.stdout else [],r.stderr
 def test_tautology_can_not_bypass_host_consent(self):
  rc,rows,err=self.run_it();self.assertEqual(rc,0,err);self.assertEqual(rows[-1]['value'],18);self.assertEqual(len(rows[-1]['contract_sha256']),64);self.assertEqual(rows[-1]['blockers'],[])
  for c in ['obs memory read policy consent 2 direct settled bool false\n','','obs memory read policy consent 1 direct settled bool true\n','obs memory read policy consent 2 direct settled bool true\nobs memory read policy consent 2 direct settled bool false\n','obs other read policy consent 2 direct settled bool true\n','obs memory read policy consent 2 predicted settled bool true\n','obs memory write policy consent 2 direct settled bool true\n','obs memory read policy consent 3 direct settled bool true\n']:
   rc,rows,_=self.run_it(c);self.assertEqual(rc,2,c);self.assertIsNone(rows[-1]['value']);self.assertEqual(rows[-1]['verdict'],'deferred');self.assertTrue(any(x['id']=='__contract.units.consent' and x['scope']=='read' and x['subject']=='memory' for x in rows[-1]['blockers']))
 def test_output_relation(self):
  rc,rows,_=self.run_it(prog=PROGRAM.replace('count * 2','count * 3'));self.assertEqual(rc,2);self.assertIsNone(rows[-1]['value']);self.assertTrue(any(x['id']=='__contract.units.relation' and x['verdict']=='refuted' for x in rows[-1]['blockers']))
  rc,rows,_=self.run_it(head=HEAD.replace('i64 9','i64 9223372036854775807'));self.assertEqual(rc,2);self.assertIsNone(rows[-1]['value'])
 def test_contract_coverage_type_and_digest(self):
  a=self.run_it()[1][-1];b=self.run_it(contract=CONTRACT+'# approved revision two\n')[1][-1];self.assertNotEqual(a['receipt'],b['receipt'])
  for c in [CONTRACT.replace('output units i64','output units bool'),CONTRACT.replace('output units i64','output other i64'),CONTRACT.replace('derive units i64 dataset read ledger count * 2\n',''),CONTRACT+'output extra bool\n',CONTRACT+'require units consent bool memory read policy consent true\n']:
   self.assertEqual(self.run_it(contract=c)[0],1)
 def test_no_hidden_host_claims_as_program_symbols(self):
  p=PROGRAM.replace('after consent_ok','after __contract.units.consent');self.assertEqual(self.run_it(prog=p)[0],1)
 def test_host_bound_numeric_domain(self):
  con=CONTRACT+'require units nonnegative i64 dataset read ledger count >= 0\n'
  rc,rows,_=self.run_it(contract=con,head=HEAD.replace('i64 9','i64 -1'));self.assertEqual(rc,2);self.assertIsNone(rows[-1]['value']);self.assertTrue(any(x['id']=='__contract.units.nonnegative' and x['verdict']=='refuted' for x in rows[-1]['blockers']))
  rc,rows,err=self.run_it(contract=con);self.assertEqual(rc,0,err);self.assertEqual(rows[-1]['value'],18)
 def test_atomic_release_and_snapshot_binding(self):
  multi=PROGRAM+'let other = count + 1\nyield other after consent_ok\n'
  con=CONTRACT+'output other i64\nderive other i64 dataset read ledger count copy\n'
  rc,o,_=self.run_it(prog=multi,contract=con);self.assertEqual(rc,2);self.assertEqual([x['value'] for x in o],[None,None]);self.assertEqual(o[0]['reason'],'contract_atomic_release');self.assertTrue(any(x['id']=='__contract.other.relation' for x in o[0]['blockers']))
  a=self.run_it()[1][-1];b=self.run_it(head=HEAD+'head other read owner 1\n')[1][-1];self.assertNotEqual(a['snapshot_sha256'],b['snapshot_sha256']);self.assertNotEqual(a['receipt'],b['receipt'])
  c=self.run_it(head=HEAD.replace('i64 9','i64 10'))[1][-1];self.assertEqual(c['value'],20);self.assertNotEqual(a['receipt'],c['receipt'])
if __name__=='__main__':unittest.main(verbosity=2)
