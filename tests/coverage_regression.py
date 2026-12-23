"""PTAH-15. Strict host contract regression and isolated fixture driver."""
from pathlib import Path
import hashlib, sys, subprocess, json, tempfile
examples=Path(__file__).resolve().parents[1]/'examples'
def fixture(epoch=7,extra=None):
    d={'H':'head dataset read ledger 2','M':'head memory read policy 2','P':'obs memory read policy consent 2 direct settled bool true'}
    d.update({k:'obs dataset read ledger count 2 direct settled i64 9' for k in 'ABC'})
    if extra is not None:d['D']='obs dataset read ledger count 2 direct settled i64 '+str(extra)
    return d
def contract(d,epoch):
    return 'contract 2\ncoverage '+str(epoch)+'\n'+''.join('member '+k+' '+hashlib.sha256(v.encode()).hexdigest()+'\n' for k,v in sorted(d.items()))+(examples/'host.contract').read_text().split('\n',1)[1]
def snapshot(d):
    return ''.join('record '+k+' '+v+'\n' for k,v in d.items())
def run(exe,tmp,c,s,epoch=7):
    p=Path(tmp)
    (p/'contract').write_text(c);(p/'snapshot').write_text(s)
    cmd=[exe,'--run',examples/'budget.ptah',p/'snapshot','--contract',p/'contract']
    if epoch is not None:cmd+=['--epoch',str(epoch)]
    proc=subprocess.run(cmd,text=True,capture_output=True)
    assert proc.returncode in (0,1,2),proc
    if proc.returncode==1:
        assert not proc.stdout
        return 'invalid',proc.stderr,''
    obj=json.loads(proc.stdout)
    if proc.returncode==0:
        assert obj['value']==18 and obj['receipt'] and obj['verdict']=='verified',obj
    else:assert obj['value'] is None and not obj['receipt'],obj
    return obj['verdict'],('conflict' if any(b['reason']=='conflict' for b in obj.get('blockers',[])) else obj['reason']),obj['receipt']
if __name__=='__main__':
    exe=sys.argv[1]
    with tempfile.TemporaryDirectory() as tmp:
        full=fixture(extra=9);bad=fixture(extra=8);partial=fixture()
        c=contract(full,7);s=snapshot(full)
        def go(cs=c,ss=s,e=7):return run(exe,tmp,cs,ss,e)
        v=go()
        assert v[0]=='verified',v
        assert go(c,snapshot(partial))[1]=='incomplete_inventory'
        assert go(c,snapshot(bad))[1]=='record_mismatch'
        assert go(c,s.replace('record D','record A'))[1]=='duplicate_record'
        assert go(c,s.replace('record D','record X'))[1]=='unexpected_record'
        assert go(c,s,8)[1]=='stale_inventory'
        assert go(c,s,None)[0]=='invalid'
        assert go(contract(bad,7),snapshot(bad))[0]=='deferred'
        new=go(contract(full,8),s,8)
        assert new[:2]==('verified','match') and new[2] and new[2]!=v[2],new
        assert go(c,s.replace('ledger 2','ledger 3'))[1]=='record_mismatch'
        assert go(c,'')[0]=='deferred'
        assert go(c.replace('member B','member A'))[0]=='invalid'
        assert go(contract(partial,7),snapshot(partial))[0]=='verified' # trust boundary
        print('PTAH-15 strict coverage controls passed')
