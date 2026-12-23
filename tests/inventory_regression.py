"""Integration tests for the installed or build-tree Ptah CLI."""
import sys,json,subprocess,tempfile
from pathlib import Path
exe=sys.argv[1]
ex=Path(__file__).resolve().parents[1]/'examples'
assert 3 in json.loads(subprocess.check_output([exe,'--capabilities']))['contracts']
with tempfile.TemporaryDirectory() as root:
    d=Path(root)
    c=(ex/'covered.contract').read_text().replace('contract 2','contract 3').replace('coverage 7','coverage 7\nauthority west\nauthority east\ndependency archive 5')
    (d/'policy').write_text(c)
    snap=(ex/'covered.snapshot').read_text()
    m=''.join(x+'\n' for x in c.splitlines() if x.startswith('member '))
    def views(members=m,version=5):
        for a in ['west','east']:
            (d/(a+'.inventory')).write_text(f'inventory {a} 7\ndependency archive {version}\n'+members)
    def run(w=1,expected=0,s=snap):
        (d/'input').write_text(s)
        p=subprocess.run([exe,'--run',ex/'budget.ptah',d/'input','--contract',d/'policy','--inventories',d,'--workers',str(w)],capture_output=True,text=True)
        assert p.returncode==expected,p
        if expected==1:
            assert not p.stdout
            return
        j=json.loads(p.stdout)
        if expected==2:assert j['value'] is None and not j['receipt']
        else:assert j['value']==18 and j['verdict']=='verified'
        return j
    views()
    assert run()==run(4)==run(16)==run("auto")==run("auto:2")
    run("auto:0",1);run("auto:33",1)
    run(0,1);run(33,1)
    (d/'east.inventory').write_text('unavailable east')
    assert run(2,2)['reason']=='authority_unavailable'
    views(version=6)
    assert run(2,2)['reason']=='dependency_changed'
    views(''.join(x+'\n' for x in m.splitlines() if not x.startswith('member D ')))
    assert run(2,2)['reason'].startswith('authority_')
    assert run(2,2,'\n'.join(x for x in snap.splitlines() if not x.startswith('record D ')))['reason']=='incomplete_inventory'
    views()
    (d/'east.inventory').write_text((d/'west.inventory').read_text())
    run(2,1)
    (d/'west.inventory').unlink()
    run(2,1)
print('Inventory CLI controls passed')
