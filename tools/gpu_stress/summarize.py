"""Report actual cycle denominators when a failed process ended early."""
from collections import defaultdict
from pathlib import Path
from statistics import median
import json, sys

root=Path(__file__).resolve().parents[3]/'windows-native-build/fault-runs'
for batch in sys.argv[1:]:
    print(batch)
    arms=defaultdict(list)
    for path in sorted((root/batch).glob('*/result.json')):
        d=path.parent
        r=json.loads(path.read_text())
        env=json.loads((d/'launch.json').read_text())['environment']
        arm=r['arm']
        if 'CT_STRESS_NEW' in env and arm!='new':arm+='+new'
        rows=[line.split() for line in (d/'lab-resources.txt').read_text().splitlines()]
        imgs={x[2]:x for x in rows if x[:2]==['1','image']}
        sampled=[imgs[x[2]] for x in rows if x[:2]==['1','texture'] and 3<=int(x[8])<=94]
        alloc=len(set(x[3] for x in imgs.values()))
        aligned=sum(int(x[4],16)%65536==0 for x in sampled)
        assert len(sampled)==92 and len(imgs)==100,(d,len(sampled),len(imgs))
        if arm=='aligned':assert aligned==92
        if arm=='page':assert all(int(x[4],16)%4096==0 for x in sampled)
        if arm in ('private','dedicated'):assert alloc==100
        if r['status']=='lost':
            marker=[l for l in (d/'lab-progress.txt').read_text().splitlines() if ' reached ' in l][-1]
            owner=(d/'owner.txt').read_text().splitlines()
            print(d.name,'cycle',r['cycles_started'],next((l for l in owner if 'serial 1 texture' in l),'unknown'),marker)
        arms[arm].append((r,alloc,aligned))
    for arm,group in arms.items():
        stats=[x[0] for x in group]
        times=[r['seconds']/r['cycles_started'] for r in stats if r['status']=='pass']
        assert all(r['status'] in ['pass','lost'] for r in stats)
        print(arm,'processes',len(group),'cycles',sum(r['cycles_started'] for r in stats),
              'losses',sum(r['status']=='lost' for r in stats),
              'memory objects',sorted(set(x[1] for x in group)),
              'aligned / 92',sorted(set(x[2] for x in group)),
              'median seconds/cycle',round(median(times),3) if times else 'n/a')
