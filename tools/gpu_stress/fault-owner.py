"""Match GPU fault pages against this launch's own allocation history."""
from pathlib import Path
import re,sys
root=Path(sys.argv[1])
log=next((root/'logs').glob('*.log')).read_text(errors='replace')
faults=re.findall(r'fault type=(\d+) address=(0x[0-9a-f]+) precision=(\d+)',log)
if not faults: sys.exit('No GPU fault in this launch')
r=[l.split(maxsplit=9) for l in (root/'lab-resources.txt').read_text().splitlines()]
base={l[3]:int(l[4],16) for l in r if l[1]=='base'}
labels={l[2]:l[-1] for l in r if l[1]=='asset' and len(l)>9}
for kind,hexaddr,prec in faults:
    addr=int(hexaddr,16)
    print(root,'fault',kind,hexaddr,prec)
    live={}
    for row in r:
        serial,k,obj,mem,off,size,w,h,fmt=row[:9]
        if k==('image' if base else 'nvx'):
            start=base.get(mem,0)+int(off,16)
            end=start+int(size,16)
            if (mem in base or k=='nvx') and start < addr+int(prec) and addr < end:
                live[obj]=start
                print('image',obj,w,h,hex(start),hex(end),'byte offset',hex(addr-start))
        if obj in live and k!='asset':
            print('serial',serial,k,labels.get(mem,'') if k=='texture' else '',mem,fmt)
            if k=='free-image':del live[obj]
