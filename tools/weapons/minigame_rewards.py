"""Project repeat rewards from native simulation fields, never offscreen wall time."""
import argparse
import csv
import json
import re
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "game/gameplay"


def read(path):
    return json.loads(path.read_text(encoding="utf8"))


def report(timing, ceremony):
    results = read(timing / "report.json")
    for case in ("spheda-repeat", "fishing-bite", "fish-race"):
        if results[case]["errors"]:
            raise ValueError(results[case]["errors"])
    prices = {r["item"]: r["sell"] for r in read(GAME / "menu/shoplst1.cfg.json")["prices"]}
    floors = [f["info"] for file in sorted((GAME / "menu/dngmap").glob("dflr*.cfg.json"))
              for f in read(file)["floors"] if f.get("info", {}).get("spheda") == 1]
    # Third and subsequent clears clamp to index 2. Zero records carry no prize.
    paid = [f for f in floors if f["spheda_prize_item"][2]]
    loot = [prices[f["spheda_prize_item"][2]] * f["spheda_prize_num"][2] for f in paid]
    gates = [f["fast_destroy_time"] / 60 for f in paid if f["fast_destroy_time"] > 0]

    def log(case):
        return (timing / (case + "-1.log")).read_text(errors="replace")

    fishing = log("fishing-bite")
    caught = re.search(r"timing fishing (\d+) 7 (.+)", fishing)
    if not caught or int(caught[2].split()[-2]) != 16:
        raise ValueError("Expected fish 16 (Den) in the seeded bait replay")
    fish_seconds = int(caught[1]) / 60
    with (timing / "fishing-bite-1.csv").open(encoding="utf8") as stream:
        points, = [float(e["amount"]) for e in csv.DictReader(stream) if e["event"] == "fp"]
    golf = log("spheda-repeat")
    hole = int(re.search(r"timing spheda-par (\d+) ", golf)[1]) / 60
    heat = int(re.search(r"timing fish-race (\d+) 5 ", log("fish-race"))[1]) / 60
    full = (ceremony / "full.log").read_text(errors="replace")
    award = int(re.search(r"finny overflow=1 tick=(\d+)", full)[1]) / 60
    tournament = 3 * heat + award
    base = prices[334] * 3600 / fish_seconds
    output = [
        "# v0.3 repeat reward comparison", "",
        "All rates are projected gross Gilda per hour of successful play using the shop sell table. "
        "The source runs use 60 simulation fields per second. Fast-forward wall time would inflate the rates. "
        "FP, medals and item utility are separate from resale value.", "",
        "| Activity | Reward value | Time used | Previous Gilda/h | Enhanced Gilda/h |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]

    def row(name, seconds, old, new):
        output.append(f"| {name} | {new:.1f} | {seconds:.1f}s | {old*3600/seconds:,.0f} | {new*3600/seconds:,.0f} |")

    row("Fishing, seeded Den", fish_seconds, prices[334], prices[334])
    average = statistics.mean(loot)
    row("Spheda, one-shot lane", hole, average, average)
    row("Spheda, three-stroke proxy", 3 * hole, average, average)
    groups = read(GAME / "gyop.cfg.json")["groups"]
    rules = (ROOT / "game/src/platform/aquarium_balance.hpp").read_text(encoding="utf8")
    caps = {(int(r), int(i)): int(n) for r, i, n in re.findall(
        r"race == (\d+) && item == (\d+)\) return std::min\(quantity, (\d+)\)", rules)}
    if len(caps) != 3 or "? 3 + race :" not in rules:
        raise ValueError("Review the reward model against Aquarium rules")
    for race, name in enumerate(("Beginner", "Junior", "Senior", "Master")):
        item, num = groups[race * 3 + 2]["prizes"][0]["ranks"][0]
        old = prices[item] * num
        new = prices[item] * min(num, caps.get((race, item), num))
        row("Finny " + name + ", keep", tournament, old, new)
        row("Finny " + name + ", exchange", tournament, prices[183] * (3 + 2 * race), prices[183] * (3 + race))
    output.extend([
        "", "## What the timing covers", "",
        f"- Fishing starts at rod readiness and ends at the first catch state. The catch earned {points:.0f} FP "
        f"({points*3600/fish_seconds:,.0f} FP/h at that pace). It assumes a kept fish and excludes bait cost and equipping.",
        f"- Spheda uses the tee replay through the return of the par indicator. The three-stroke row budgets three such "
        f"intervals. Average campaign loot covers {len(paid)} equally weighted repeat prize tables "
        f"({len(floors)-len(paid)} empty records excluded), with a median of {statistics.median(loot):.0f} Gilda. "
        f"The fixed lane tests timing, not actual chest collection. Adding the mean nonzero floor time target "
        f"({statistics.mean(gates):.0f}s) to the three-stroke estimate yields {average*3600/(3*hole+statistics.mean(gates)):,.0f} "
        "Gilda/h from chests alone. Dungeon loot is excluded.",
        f"- Finny uses three copies of a {heat:.1f}s heat and {award:.1f}s to accept the prize. "
        "Only unlimited repeat first-place prizes are compared. Keep and exchange are alternatives. "
        "The model excludes raising the fish, qualifying menus, festival availability and losses.",
        "", "## Interpretation", "",
        f"At the Den rate, a 75-Gilda crystal represents {75*3600/base:.0f}s of successful fishing. "
        "A three-crystal Beginner exchange is close to that pace for three heats. Master pays a premium "
        "for winning a harder class. A perfect streak still earns more than fishing. These are scenario estimates, "
        "not observed hour-long sessions or drop-rate estimates.",
    ])
    return "\n".join(output) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("timing", type=Path)
    parser.add_argument("ceremony", type=Path)
    print(report(**vars(parser.parse_args())), end="")
