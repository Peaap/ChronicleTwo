"""Export the texture stream preceding submission 6 from a KZ startup lab trace."""
import sys
from pathlib import Path

def export(folder):
    rows=[line.split() for line in (folder/'lab-resources.txt').read_text().splitlines()]
    names={r[2]:r[9] for r in rows if r[1]=='asset' and len(r)>9}
    images,slots={},{}
    depth=False
    commands=[]
    for r in rows:
        serial,kind,image,handle=r[:4]
        if not 1<=int(serial)<=5: continue
        if kind=='image':
            images[image]=r
            depth=r[8]=="130"
        elif kind=='texture':
            assert images[image][8]=='37', 'only RGBA8 in this fixture'
            slots[image]=int(handle,16)
            w,h=map(int,r[6:8])
            typ='target' if depth else 'create'
            commands.append((serial,typ,slots[image],w,h,names.get(handle,'-')))
        elif kind=='copy':
            assert r[8]=='0' and image in slots
            commands.append((serial,'copy',slots[image],*r[6:8],'-'))
        elif kind=='free-image' and image in slots:
            # Observed retirement in slot 1 after serial 5. Queue for deletion
            # in the corresponding first draw, before that slot is submitted.
            assert serial=='5'
            commands.append(('1','drop',slots.pop(image),0,0,'-'))
    for i,n in enumerate([2,2,67,2,111],1):
        for cmd in commands:
            if int(cmd[0])==i: print(*cmd)
        print(i,'draw',0,n,0,'-')

if __name__=='__main__':
    export(Path(sys.argv[1]))
