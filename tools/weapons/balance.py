"""Read the Windows game tables without touching saves or extracted game files."""
import argparse
import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "game"
BENCHMARKS = [(1, 20), (15, 21), (22, 34), (41, 81), (44, 88), (91, 109)]
STATS = ("attack", "flame", "chill", "lightning", "cyclone", "smash", "exorcism", "beast", "scale")


def load(root):
    def table(name):
        return json.loads((root / "gameplay/menu/cfg7" / (name + ".cfg.json")).read_bytes())

    catalog = json.loads((root / "official-mods/weapons/chronicle.gameplay.json").read_bytes())["balance"]
    rules = {key: json.loads((root / "official-mods" / key.lower() / "chronicle.gameplay.json").read_bytes())["rules"]
             for key in ("Enhanced", "Original", "Hardcore")}
    names = {r["item_no"]: r["name"] for r in table("comdatmes1")["messages"]}
    weapons = table("wepdat")["weapons"]
    attachments = table("atdat")["attachments"]
    items, crystals = {}, {}
    for row in table("comdat")["records"]:
        n, slot = row["item_no"], row["list_no"]
        if row["type"] in (1, 2, 3, 4):
            w = weapons[slot]
            items[n] = dict(name=names[n], family=row["type"], base=[w["status"][0], *w["attribute"]],
                            caps=[w["status_max"][0], *w["attribute_max"]], whp=w["durability"],
                            durability=w["status"][1], durability_cap=w["status_max"][1],
                            exp=w["levelup_exp"], sp=w["special"]["fusion_point"],
                            start=int(w["special"]["initial_fusion_point"]), ability=w["special"]["special"],
                            targets=[i for i in w["buildup_weapon"] if i > 0],
                            gates=[i for i in w["buildup_monster"] if i >= 0])
        if 175 <= n <= 183:
            a = attachments[slot]
            for i, value in enumerate([a["status"][0], *a["attribute"]]):
                if value > 0:
                    crystals[i] = (names[n], value)
    if len(items) != len(weapons) or len(crystals) != len(STATS):
        raise ValueError("Weapon or crystal table changed. Check item mappings.")
    # CGameDataUsed::IsFishingRod excludes both rods from weapon ABS.
    for rod in (302, 303):
        del items[rod]
    melee = catalog["enhanced_melee"]
    for branch in melee["branches"] + catalog["enhanced_monica"]:
        for item in branch["items"]:
            items[item]["branch"] = branch
    for gun in catalog["enhanced_guns"]:
        items[gun["item"]]["branch"] = gun
    for n, limits in melee["requirements"].items():
        items[int(n)]["limits"] = limits
    return items, crystals, {name: r["abs_growth_percent"] for name, r in rules.items()}


def requirement(base, level, growth):
    steps = max(0, level - 1)
    extra = base // 2 * steps if growth == 50 else (base * growth * steps + 50) // 100
    return min(99999, base + extra)


def threshold(target, enhanced=True):
    values = [(9 * x + 9) // 10 for x in target["base"]]
    if enhanced:
        for name, cap in target.get("limits", {}).items():
            index = STATS.index(name)
            values[index] = min(values[index], cap)
    return values


def effective_attack(item, raw):
    branch = item.get("branch", {})
    cap = branch.get("soft_cap", 999)
    effective = min(raw, cap) + max(0, raw - cap) // branch.get("excess_divisor", 1)
    return (effective * branch.get("attack_percent", 100) + 50) // 100


def paths(items, start, goal, seen=()):
    if start in seen or start not in items:
        return
    chain = seen + (start,)
    if start == goal:
        yield chain
        return
    for child in items[start]["targets"]:
        yield from paths(items, child, goal, chain)


def simulate(items, crystals, path, growth, steps=None, *, enhanced=True):
    # Take the earliest affordable upgrade, carrying spare SP and capped stats forward.
    values = items[path[0]]["base"].copy()
    sp = items[path[0]]["start"]
    total = levels = 0
    used = [0] * len(values)
    for src, dst in zip(path, path[1:]):
        a, b = items[src], items[dst]
        starting_abs = total
        need = threshold(b, enhanced)
        if any(x > cap for x, cap in zip(need, a["caps"])):
            return None
        for lv in range(100):
            counts = [(max(0, x - values[i]) + crystals[i][1] - 1) // crystals[i][1]
                      for i, x in enumerate(need)]
            if sum(counts) <= sp:
                break
            if lv == 99:
                return None
            total += requirement(a["exp"], lv, growth)
            levels += 1
            sp = min(999, sp + a["sp"])
            gain = (2 if values[0] < 100 else 3) if lv < 5 else 1
            values[0] = min(a["caps"][0], values[0] + gain)
        sp -= sum(counts)
        for i, count in enumerate(counts):
            used[i] += count
            raised = min(a["caps"][i], values[i] + count * crystals[i][1])
            values[i] = min(b["caps"][i], raised + b["base"][i] // 10)
        if steps is not None:
            steps.append(dict(start=path[0], goal=path[-1], source=src, target=dst, name=b["name"],
                              levels=lv, abs=total-starting_abs, cumulative_abs=total,
                              points_spent=sum(counts), points_left=sp, attack_after=values[0],
                              gates=" ".join(map(str, b["gates"])),
                              supplies=" | ".join(f"{crystals[i][0]} x{v}" for i, v in enumerate(counts) if v)))
    return dict(abs=total, levels=levels, crystals=sum(used), final_attack=values[0],
                supplies=" | ".join(f"{crystals[i][0]} x{v}" for i, v in enumerate(used) if v))


def write(path, rows):
    with path.open("w", encoding="utf-8", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def analyze(root, out):
    items, crystals, growths = load(root)
    out.mkdir(parents=True, exist_ok=True)
    nodes, edges, routes, warnings, steps = [], [], [], [], []
    for n, a in sorted(items.items()):
        node = dict(id=n, **{k: v for k, v in a.items() if k not in ("base", "caps", "targets", "gates", "branch", "limits")},
                    terminal=not a["targets"], gates=" ".join(map(str, a["gates"])))
        for i, key in enumerate(STATS):
            node[key], node[key + "_cap"] = a["base"][i], a["caps"][i]
        for preset, growth in growths.items():
            node[preset + "_to_plus_5"] = sum(requirement(a["exp"], lv, growth) for lv in range(5))
        node["enhanced_attack"] = effective_attack(a, a["base"][0])
        node["enhanced_max_attack"] = effective_attack(a, a["caps"][0])
        node["enhanced_wear_percent"] = a.get("branch", {}).get("wear_percent", 100)
        node["auto_interval_steps"] = a.get("branch", {}).get("interval", "")
        node["post_motion_recovery_steps"] = a.get("branch", {}).get("recovery", "")
        nodes.append(node)
        for dst in a["targets"]:
            if dst not in items:
                warnings.append(f"Dangling edge {n} -> {dst}")
                continue
            b = items[dst]
            if next(paths(items, dst, n), None):
                warnings.append(f"Cycle via {n} -> {dst}")
            if b["family"] != a["family"]:
                warnings.append(f"Family change {n} -> {dst}")
            edge = dict(source=n, source_name=a["name"], target=dst, target_name=b["name"],
                        monster_ids=" ".join(map(str, b["gates"])),
                        base_attack_delta=b["base"][0] - a["base"][0], whp_delta=b["whp"] - a["whp"])
            for i, x in enumerate(threshold(b)):
                edge[STATS[i] + "_required"] = x
                edge[STATS[i] + "_gap"] = max(0, x - a["base"][i])
                if x > a["caps"][i]:
                    warnings.append(f"{n} -> {dst} needs {x} {STATS[i]}, cap {a['caps'][i]}")
            edges.append(edge)
    write(out / "weapons.csv", nodes)
    write(out / "edges.csv", edges)
    summary = ["# Weapon progression baseline", "",
               f"{len(nodes)} weapons, {len(edges)} resolved upgrades, {sum(n['terminal'] for n in nodes)} terminal weapons.",
               "", "Each row uses the lowest modeled Enhanced ABS route. Original uses that same path.",
               "", "| Route | Alternatives including selected | Levels | Crystals | Enhanced ABS | Original ABS |",
               "|---|---:|---:|---:|---:|---:|"]
    roots = sorted(set(items) - {t for w in items.values() for t in w["targets"]})
    leaves = sorted(i for i, w in items.items() if not w["targets"])
    pairs = [(s, d) for s in roots for d in leaves if s != d and (s, d) not in BENCHMARKS]
    for src, dst in BENCHMARKS + pairs:
        choices = []
        for path in paths(items, src, dst):
            costs = {name: simulate(items, crystals, path, g, enhanced=name == "Enhanced")
                     for name, g in growths.items()}
            if not costs["Enhanced"]:
                warnings.append(f"No crystal-only solution for {path}")
                continue
            row = dict(source=src, target=dst, ids=" ".join(map(str, path)),
                       route=" → ".join(items[n]["name"] for n in path),
                       gates=" ".join(map(str, sorted({g for n in path[1:] for g in items[n]["gates"]}))),
                       **costs["Enhanced"])
            row.update({name: result["abs"] for name, result in costs.items()})
            choices.append(row)
        if not choices:
            if (src, dst) in BENCHMARKS:
                warnings.append(f"No benchmark route {src} -> {dst}")
            continue
        choices.sort(key=lambda r: (r["Enhanced"], r["crystals"]))
        routes.extend(choices)
        if (src, dst) not in BENCHMARKS:
            continue
        best = choices[0]
        simulate(items, crystals, list(map(int, best["ids"].split())), growths["Enhanced"], steps)
        summary.append(f"| {best['route']} | {len(choices)} | {best['levels']} | {best['crystals']} | {best['Enhanced']} | {best['Original']} |")
    summary += ["", f"Across all trees, {len(routes)} paths connect starting weapons to final upgrades. Fishing rods use FP and are excluded.",
                "", "Standalone entries without incoming or outgoing upgrades are " +
                ", ".join(f"{items[n]['name']} ({n})" for n in roots if n in leaves) + "."]
    if steps:
        write(out / "steps.csv", steps)
    else:
        (out / "steps.csv").unlink(missing_ok=True)
    if routes:
        write(out / "routes.csv", routes)
    else:
        (out / "routes.csv").unlink(missing_ok=True)
    summary.extend(["", "## Enhanced melee", "",
        "Both paths below begin with Battle Wrench → Drill Wrench → Smash Wrench. The benchmark above also considers the True Battle Wrench detour.",
        "", "| Destination | Previous Enhanced ABS | Current Enhanced ABS | Levels | Crystals |",
        "|---|---:|---:|---:|---:|"])
    for path in [(1, 2, 3, 4, 5, 19, 20), (1, 2, 3, 6, 7, 8, 21)]:
        if path not in paths(items, path[0], path[-1]):
            warnings.append(f"Lost direct fork {path}")
            continue
        previous = simulate(items, crystals, path, growths["Enhanced"], enhanced=False)
        current = simulate(items, crystals, path, growths["Enhanced"])
        if previous and current:
            summary.append(f"| {items[path[-1]]['name']} | {previous['abs']} | {current['abs']} | "
                           f"{current['levels']} | {current['crystals']} |")
    summary.extend(["",
        "Attack below is physical attack before defense and elemental modifiers. Wear is the branch multiplier on normal WHP loss. Stored stats, synthesis and monster gates are unchanged.",
        "LEGEND gains one effective point per three raw points over 300 before its branch modifier. The other presets use raw attack and the original requirements.",
        "", "| Weapon | Base → effective attack | Max effective attack | Wear |", "|---|---:|---:|---:|"])
    for n in (4, 6, 5, 7, 19, 8, 20, 21):
        a = items[n]
        summary.append(f"| {a['name']} | {a['base'][0]} → {effective_attack(a, a['base'][0])} | "
                       f"{effective_attack(a, a['caps'][0])} | {a['branch']['wear_percent']}% |")
    summary.extend(["", "## Enhanced guns", "",
                    "Automatic rates assume uninterrupted fire. Single-shot recovery is added after the animation. "
                    "Wear scales the existing WHP cost, including the projectile's hit divisor.", "",
                    "| Gun | Base → effective attack | Max effective attack | Cadence | Wear |",
                    "|---|---:|---:|---|---:|"])
    for n in (33, 34, 38, 40, 30, 39):
        a = items[n]
        gun = a["branch"]
        cadence = (f"{30 / gun['interval']:.2f} shots/s" if "interval" in gun else
                   f"{1000 * gun['recovery'] / 30:.0f} ms recovery")
        summary.append(f"| {a['name']} | {a['base'][0]} → {effective_attack(a, a['base'][0])} | "
                       f"{effective_attack(a, a['caps'][0])} | {cadence} | {gun['wear_percent']}% |")
        if "soft_cap" in gun:
            summary.append(f"| ↳ Above {gun['soft_cap']} raw attack | 1 per {gun['excess_divisor']} points | | | |")
    summary.extend(["", "## Monica's swords and armbands", "",
                    "Enhanced casts at full power on every release. Attack here excludes the spell multiplier and innate abilities.",
                    "", "| Weapon | Base → effective attack | Max effective attack | Wear |", "|---|---:|---:|---:|"])
    for n, a in sorted(items.items()):
        if a["family"] in (3, 4) and "branch" in a:
            summary.append(f"| {a['name']} | {a['base'][0]} → {effective_attack(a, a['base'][0])} | "
                           f"{effective_attack(a, a['caps'][0])} | {a['branch']['wear_percent']}% |")
    summary.extend(["", "## Interpretation", "",
        "Start from a fresh weapon with its initial synthesis points. Spend one point per crystal, level until each upgrade is affordable and carry surplus points forward. Assume exact ABS gains, all monster gates met, unlimited crystals and no specialist, gems or sacrificed weapons. Results model this strategy only. Play time and damage dealt require gameplay measurements. Edge requirements and step costs use Enhanced.",
        "", "Edge gaps start from factory stats. Routes carry capped stats forward. See [weapons](weapons.csv) for terminal weapons and stat caps, [edges](edges.csv) for requirements and monster IDs, [routes](routes.csv) for alternative paths and supplies, and [steps](steps.csv) for individual Enhanced upgrades on the six selected routes.",
        "", "## Checks", "", *(warnings or ["No missing targets, cycles, family changes, impossible stat gates or blocked benchmark routes detected."])])
    (out / "baseline.md").write_text("\n".join(summary) + "\n", encoding="utf-8")
    return warnings


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args()
    issues = analyze(args.root, args.out)
    print(args.out / "baseline.md")
    raise SystemExit(int(bool(issues)))
