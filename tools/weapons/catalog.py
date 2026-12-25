"""Index the player weapon tables and glTF metadata in an extracted Chronicle Two archive."""
import argparse
import csv
import json
from collections import Counter
from pathlib import Path
from zipfile import ZipFile

FAMILIES = {1: "Max melee", 2: "Max gun", 3: "Monica sword", 4: "Monica armband"}

def write_csv(path, rows):
    with path.open("w", encoding="utf-8", newline="") as out:
        w = csv.DictWriter(out, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)

def catalog(archive, out):
    out.mkdir(parents=True, exist_ok=True)
    with ZipFile(archive) as z:
        paths = set(z.namelist())
        def read(path): return json.loads(z.read(path))
        def table(name): return read(f"gameplay/menu/cfg7/{name}.cfg.json")
        names = {r["item_no"]: r["name"] for r in table("comdatmes1")["messages"]}
        weapons = table("wepdat")["weapons"]
        items, clips, bodies, seen = [], [], set(), set()
        for r in table("comdat")["records"]:
            family, num, slot = r["type"], r["item_no"], r["list_no"]
            if family not in FAMILIES: continue
            assert slot not in seen and 0 <= slot < len(weapons)
            seen.add(slot)
            w = weapons[slot]
            s = w["special"]
            model = s.get("model_no", 0)
            body = (f"mainchr/c01_base{2+min(3,model)}.gltf" if family == 1 else
                    f"mainchr/c02_base{min(3,model)}.gltf" if family == 3 else "")
            if body: bodies.add(body)
            base = r["file_name"]
            mesh = f"mainchr/{base}.gltf"
            preview = f"wep_t/{base}_item.gltf"
            g = read(mesh) if mesh in paths else {}
            markers = [n["name"] for n in g.get("nodes",[]) if n.get("name","").startswith("dcol")]
            items.append(dict(item_id=num, name=names.get(num,""), family=FAMILIES[family], table_row=slot,
                equipped=mesh if mesh in paths else "", preview=preview if preview in paths else "",
                melee_body=body if body in paths else "", attack_type=s.get("attack_type",0),
                model_no=model, palette=s["pallet_color"], markers=" ".join(markers),
                build_up=" | ".join(f"{v} {names.get(v,chr(63))}" for v in w["buildup_weapon"] if v>0),
                data=json.dumps(w,separators=(",",":"))))
        assert len(seen)==len(weapons)
        for body in sorted(bodies):
            if body not in paths: continue
            g=read(body)
            for anim in g.get("animations",[]):
                times=[g["accessors"][s["input"]] for s in anim["samplers"]]
                lo=[a["min"][0] for a in times if "min" in a]
                hi=[a["max"][0] for a in times if "max" in a]
                clips.append(dict(body=body,clip=anim.get("name",""),duration_s=round(max(hi)-min(lo),4)
                    if lo and len(lo)==len(hi)==len(times) else "",channels=len(anim["channels"])))
    write_csv(out/"weapon-catalog.csv",items)
    write_csv(out/"body-clips.csv",clips)
    print(len(items),Counter(r["family"] for r in items),len(clips),"body/clip entries")
    for k in ("name","equipped","preview"):
        print(k,"missing:",[(r["item_id"],r["name"]) for r in items if not r[k]])

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("archive",type=Path)
    ap.add_argument("out",type=Path)
    args=ap.parse_args()
    catalog(args.archive,args.out)
