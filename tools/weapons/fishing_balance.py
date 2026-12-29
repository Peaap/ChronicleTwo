"""Generate deterministic FP comparisons from the Windows game tables."""
import json
from pathlib import Path
import re
from struct import pack, unpack

ROOT = Path(__file__).resolve().parents[2]


def f32(value):
    return unpack("f", pack("f", value))[0]


def report():
    game = ROOT / "game"
    source = (game / "src/object/subgame/fishing.cpp").read_text(encoding="utf-8")
    ids = dict(re.findall(r"(FISH_ITEM_\w+)\s*=\s*(\d+)", (game / "include/fishing.hpp").read_text(encoding="utf-8")))
    messages = json.loads((game / "gameplay/menu/cfg7/comdatmes1.cfg.json").read_bytes())
    names = {m["item_no"]: m["name"] for m in messages["messages"]}
    rules = json.loads((game / "src/platform/balance-presets.json").read_bytes())["presets"]["Enhanced"]
    rows = []
    for key, fields in re.findall(r'"f\d+",\s*(FISH_ITEM_\w+),\s*([\d.f,\s]+)\{', source):
        if key == "FISH_ITEM_NONE":
            continue
        _, low, high, _, _, rate, pull = [f32(float(v.strip().rstrip("f"))) for v in fields.split(",") if v.strip()]
        size = (low + high) / 2
        width = f32(1.15)
        base = int(f32(width * f32(rate * size)))
        fp = (base * rules["fp_percent"] + 50) // 100
        strength = pull * size * width / 80
        rows.append((strength, names[int(ids[key])], size, base, fp, fp * rules["lure_multiplier"]))
    if len(rows) != 18 or len({r[1] for r in rows}) != 18:
        raise ValueError("Check fish table and name mappings")
    lines = ["# Fishing rewards by pull strength", "",
             "Each example uses the midpoint of the species size range, neutral cast distance and width 1.15. "
             "These are modeled catches. Pull strength excludes encounter rarity and player technique.", "",
             "| Fish | Size | Pull | Original bait FP | Enhanced bait FP | Enhanced lure FP |",
             "|---|---:|---:|---:|---:|---:|"]
    for strength, name, size, base, fp, lure in sorted(rows):
        lines.append(f"| {name} | {size:g} | {strength:.2f} | {base} | {fp} | {lure} |")
    lines += ["", "The lure rod halves both 240-step waiting terms before location bias. "
              "The lure also requires active input. Measuring FP per hour needs timed sessions that include "
              "misses, equipment changes and retrieval. The scripted Mardan encounter bypasses ordinary scoring.", ""]
    return "\n".join(lines)


if __name__ == "__main__":
    path = ROOT / "docs/weapons/v0.3/fishing.md"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(report(), encoding="utf-8")
