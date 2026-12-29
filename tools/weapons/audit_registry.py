"""Check the Windows item ID ledger and the weapon graph. No game data import needed."""
import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLES = ROOT / "game/gameplay/menu/cfg7"
LEDGER = Path(__file__).with_name("item_ids.csv")
RESERVED = {0, 143, 144, 164, 171, 429}
LIMIT = 1 << 15  # Exclusive upper bound of positive signed 16-bit save IDs.


def require(ok, message):
    if not ok:
        raise ValueError(message)


def audit(tables=TABLES, ledger=LEDGER):
    def read(name):
        return json.loads((tables / (name + ".cfg.json")).read_bytes())

    records = read("comdat")["records"]
    stats = read("wepdat")
    weapons = stats["weapons"]
    require(len(weapons) == stats["count"] <= LIMIT, "Weapon count mismatch or overflow")
    names = {r["item_no"]: r["name"] for r in read("comdatmes1")["messages"]}
    items = {}
    slots = {}
    for row in records:
        key, family, slot = row["item_no"], row["type"], row["list_no"]
        require(0 < key < LIMIT and key not in RESERVED, f"Reserved or invalid item ID {key}")
        require(key not in items, f"Duplicate item ID {key}")
        items[key] = (family, slot)
        if family in (1, 2, 3, 4):
            require(0 <= slot < len(weapons) and slot not in slots, f"Invalid or reused weapon slot {slot}")
            require(names.get(key) and row.get("file_name"), f"Missing weapon name or model for {key}")
            slots[slot] = key
    require(len(slots) == len(weapons), "Orphan weapon stats")
    with ledger.open(encoding="utf-8", newline="") as stream:
        locked = {}
        for row in csv.DictReader(stream):
            key = int(row["id"])
            require(key not in locked, f"Duplicate ledger ID {key}")
            locked[key] = (int(row["family"]), int(row["slot"]))
            require(items.get(key) == locked[key], f"Removed or remapped {key} ({row['label']})")
    require(items.keys() == locked.keys(), f"Add new IDs to the ledger: {sorted(items.keys() - locked.keys())}")
    for slot, key in slots.items():
        targets = [n for n in weapons[slot]["buildup_weapon"] if n not in (-1, 0)]
        require(len(set(targets)) == len(targets), f"Duplicate branch from {key}")
        for target in targets:
            require(target != key and target in items and items[target][0] == items[key][0],
                    f"Broken or cross-family Build Up {key} -> {target}")
    return sorted(set(range(430, LIMIT)) - items.keys() - names.keys())


if __name__ == "__main__":
    free = audit()
    print(f"Registry OK. {len(free)} unassigned extension IDs. Next candidate: {min(free, default=None)}")
