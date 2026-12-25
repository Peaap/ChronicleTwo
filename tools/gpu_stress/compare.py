"""Check the replay against a reference startup run, including fault and marker evidence."""
import json
import re
import sys
from pathlib import Path

def read(path):
    log='\n'.join(p.read_text(errors='replace') for p in (path/'logs').glob('*.log'))
    resources=[row.split() for row in (path/'lab-resources.txt').read_text().splitlines()]
    progress=(path/'lab-progress.txt').read_text().splitlines()
    reached=[row.split() for row in progress if row.startswith('marker ') and ' reached ' in row]
    loss=re.search(r'device lost at (\w+) serial=(\d+) slot=(\d+)',log)
    fault=re.search(r'fault type=(\d+) address=(0x[0-9a-f]+) precision=(\d+)',log)
    info=dict(loss=loss.groups() if loss else None, fault=fault.groups() if fault else None,
              markers=[(row[2],*row[4:6]) for row in reached])
    if fault:
        address=int(fault[2],16)
        labels={r[2]:r[9] for r in resources if r[1]=='asset' and len(r)>9}
        ranges={r[2]:int(r[4],16) for r in resources if r[:2]==['1','nvx'] and
                int(r[4],16)<=address<int(r[4],16)+int(r[5],16)}
        info['initial_owners']=[(labels.get(r[3],r[3]),hex(address-ranges[r[2]]))
                                for r in resources if r[:2]==['1','texture'] and r[2] in ranges]
    return {k:[r[4:9] for r in resources if r[:2]==['1',k]] for k in ('image','texture','copy')},info

if __name__=='__main__':
    (a,x),(b,y)=[read(Path(q)) for q in sys.argv[1:]]
    matched=all(a[k] and a[k]==b[k] for k in a)
    print(json.dumps(dict(ordered_matches={k:len(a[k]) if a[k]==b[k] else False for k in a},
                          reference=x,replay=y),indent=2))
    if not (matched and x==y and x['loss'] and x['fault'] and x['fault'][0]=='2'
            and x.get('initial_owners') and x['markers']):sys.exit(1)
