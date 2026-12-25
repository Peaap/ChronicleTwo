"""Make an opt-in Battle Wrench visual replacement from the player's extracted files."""
import argparse
import json
import math
import struct
from pathlib import Path
from zipfile import ZipFile
from PIL import Image
import numpy as np

COLORS=[(43,44,47),(183,119,47),(231,187,94),(241,221,171),(135,46,37),(92,61,53)]
def gauge():
    pos,norm,uv=[],[],[]
    def tri(a,b,c,k):
        u=[b[i]-a[i] for i in range(3)]
        v=[c[i]-a[i] for i in range(3)]
        n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        length=math.sqrt(sum(t*t for t in n))
        for p in (a,b,c):
            pos.append(p);norm.append([t/length for t in n]);uv.append([(k+.5)/8,.5])
    def cylinder(origin,r,depth,axis,k,sides):
        def pt(i,d):
            a=i*2*math.pi/sides
            x,y,z=origin
            return ((x+r*math.cos(a),y+d,z+r*math.sin(a)) if axis=="y" else
                    (x+r*math.cos(a),y+r*math.sin(a),z+d))
        for i in range(sides):
            a,b,c,d=pt(i,0),pt(i+1,0),pt(i+1,depth),pt(i,depth)
            high=list(origin);high[1 if axis=="y" else 2]+=depth
            faces=[(a,b,c),(a,c,d),(tuple(high),d,c),(origin,b,a)]
            for aa,bb,cc in faces:
                tri(aa,cc,bb,k) if axis=="y" else tri(aa,bb,cc,k)
    for sign in (-1,1):
        # Matching dials on both faces stay readable as Max turns his wrist.
        for r,y,d,k in ((1.67,.58,.42,0),(1.58,1,.28,1),(1.39,1.28,.13,2),(1.23,1.41,.09,3)):
            cylinder((0,sign*y,8.5),r,sign*d,"y",k,20)
        y=sign*1.52
        for i in range(9):
            t=math.radians(20+i*17.5)
            def mark(r,da): return (r*math.cos(t+da),y,8.5+r*math.sin(t+da))
            tri(mark(.9,0),mark(1.14,-.055),mark(1.14,.055),0)
        tri((-.16,y,8.5),(.16,y,8.5),(.71,y,9.22),4)
        cylinder((0,y,8.5),.14,.05*sign,"y",1,8)
    # Side exhaust pipe, collars, and dark bore. Keep the authored jaw and hand grip clear.
    cylinder((-1.27,0,2.1),.41,6.1,"z",1,10)
    for z in (2.1,3.0,7.75):
        cylinder((-1.27,0,z),.53,.4,"z",2,10)
    cylinder((-1.27,0,8.15),.33,.02,"z",0,10)
    return pos,norm,uv

def build(archive,out):
    pack=out/"Boiler Wrench"
    pack.mkdir(parents=True,exist_ok=True)
    with ZipFile(archive) as z:
        equipped_positions = None
        for path in ("mainchr/wm001.gltf","wep_t/wm001_item.gltf"):
            dest=pack/path
            dest.parent.mkdir(exist_ok=True)
            g=json.loads(z.read(path))
            buf=bytearray(z.read(str(Path(path).parent.as_posix()+"/"+g["buffers"][0]["uri"])))
            # The inventory model has its own authored presentation pose.
            original=[]
            for prim in g["meshes"][0]["primitives"]:
                acc=g["accessors"][prim["attributes"]["POSITION"]]
                v=g["bufferViews"][acc["bufferView"]]
                start=v.get("byteOffset",0)+acc.get("byteOffset",0)
                original.extend(struct.unpack_from("<3f",buf,start+i*v.get("byteStride",12)) for i in range(acc["count"]))
            coordinates=np.c_[original,np.ones(len(original))]
            geometry=list(gauge())
            if equipped_positions is None:
                equipped_positions=coordinates
            else:
                transform=np.linalg.lstsq(equipped_positions,original,rcond=None)[0]
                if np.abs(equipped_positions@transform-original).max() > 0.002:
                    raise ValueError("Preview and equipped model vertices no longer correspond")
                geometry[0]=(np.c_[geometry[0],np.ones(len(geometry[0]))]@transform).tolist()
                normals=np.array(geometry[1])@np.linalg.inv(transform[:3]).T
                geometry[1]=(normals/np.linalg.norm(normals,axis=1)[:,None]).tolist()
            attrs={}
            for semantic,rows in zip(("POSITION","NORMAL","TEXCOORD_0"),geometry):
                while len(buf)%4: buf.append(0)
                start=len(buf)
                for row in rows: buf.extend(struct.pack("<"+"f"*len(row),*row))
                view=len(g["bufferViews"])
                g["bufferViews"].append(dict(buffer=0,byteOffset=start,byteLength=len(buf)-start,target=34962))
                acc=dict(bufferView=view,componentType=5126,count=len(rows),type="VEC"+str(len(rows[0])))
                if semantic=="POSITION":
                    acc.update(min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows))))
                attrs[semantic]=len(g["accessors"]);g["accessors"].append(acc)
            palette=Image.new("RGB",(64,8))
            for i,c in enumerate(COLORS): palette.paste(c,(8*i,0,8*i+8,8))
            palette.save(dest.parent/"boiler_palette.png")
            image=len(g["images"]);g["images"].append(dict(uri="boiler_palette.png",name="boiler_palette"))
            texture=len(g["textures"]);g["textures"].append(dict(source=image,sampler=0))
            material=len(g["materials"]);g["materials"].append(dict(name="boiler_enamel",doubleSided=True,
                pbrMetallicRoughness=dict(baseColorTexture=dict(index=texture),metallicFactor=0,roughnessFactor=1)))
            g["meshes"][0]["primitives"].append(dict(attributes=attrs,material=material,mode=4))
            g["buffers"][0]["byteLength"]=len(buf)
            (dest.parent/g["buffers"][0]["uri"]).write_bytes(buf)
            dest.write_text(json.dumps(g,separators=(",",":")),encoding="utf-8")
    return pack

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("archive",type=Path);ap.add_argument("datapacks",type=Path)
    a=ap.parse_args();print(build(a.archive,a.datapacks))
