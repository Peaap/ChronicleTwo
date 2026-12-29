import csv
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from balance import ROOT, BENCHMARKS, analyze, effective_attack, load, paths, requirement, simulate, threshold


class BalanceTest(unittest.TestCase):
    def test_planner_crystal_stock_and_base_prices(self):
        expected = {item: 150 if item != 183 else 200 for item in range(175, 184)}
        for prefix in ("shoplst", "shopusa"):
            for chapter in range(1, 9):
                path = ROOT / "gameplay/menu" / f"{prefix}{chapter}.cfg.json"
                with self.subTest(shop=path.name):
                    data = json.loads(path.read_text(encoding="utf-8"))
                    stock = next(shop["items"] for shop in data["shops"] if shop["id"] == 5)
                    self.assertTrue(expected.keys() <= set(stock))
                    self.assertEqual({p["item"]: p["buy"] for p in data["prices"]
                                      if p["item"] in expected}, expected)

    def test_integer_growth_and_first_two_bars(self):
        self.assertEqual([requirement(32, n, 25) for n in range(5)], [32, 32, 40, 48, 56])
        self.assertEqual(requirement(33, 4, 50), 81)
        self.assertEqual(requirement(33, 3, 25), 50)
        self.assertEqual(requirement(2000, 98, 100), 99999)

    def test_aga_sword_routes_fit_stat_caps(self):
        weapons, _, _ = load(ROOT)
        self.assertEqual(weapons[75]["targets"], [430])
        self.assertEqual(weapons[430]["targets"], [78, 83, 57])
        self.assertIn(88, weapons[78]["targets"])
        for source in (75, 430):
            for target in weapons[source]["targets"]:
                with self.subTest(source=source, target=target):
                    for need, cap in zip(threshold(weapons[target]), weapons[source]["caps"]):
                        self.assertLessEqual(need, cap)

    def test_battle_to_drill(self):
        weapons, crystals, _ = load(ROOT)
        self.assertFalse({302, 303} & weapons.keys())
        self.assertEqual(threshold(weapons[2]), [15, 2, 0, 0, 0, 9, 0, 5, 0])
        # +2 twice gets 8 to 12. Two power, two destruction and two hunter
        # crystals cost 6 of the 7 synthesis points then available.
        step = simulate(weapons, crystals, (1, 2), 25)
        self.assertEqual((step["levels"], step["abs"], step["crystals"], step["final_attack"]),
                         (2, 64, 6, 17))
        weapons[1]["caps"][0] = 14
        self.assertIsNone(simulate(weapons, crystals, (1, 2), 25))

    def test_enhanced_melee_fork(self):
        items, crystals, growth = load(ROOT)
        self.assertEqual(threshold(items[19], False)[4], 108)
        self.assertEqual(threshold(items[19]), [91, 0, 0, 108, 42, 0, 0, 90, 86])
        self.assertEqual(items[19]["gates"], [45, 30])
        self.assertEqual(items[21]["gates"], [174, 166, 213])
        for a, b in ((4, 6), (5, 7), (19, 8), (20, 21)):
            wrench, hammer = items[a], items[b]
            for field in ("base", "caps"):
                self.assertGreater(effective_attack(wrench, wrench[field][0]),
                                   effective_attack(hammer, hammer[field][0]))
            self.assertGreater(wrench["branch"]["wear_percent"], hammer["branch"]["wear_percent"])
        steps = []
        wrench = (1, 2, 3, 4, 5, 19, 20)
        hammer = (1, 2, 3, 6, 7, 8, 21)
        w = simulate(items, crystals, wrench, growth["Enhanced"], steps)
        h = simulate(items, crystals, hammer, growth["Enhanced"])
        self.assertLess(abs(w["abs"] - h["abs"]), 0.10 * w["abs"])
        self.assertLess(steps[-2]["abs"], w["abs"] * 0.4)
        self.assertEqual(simulate(items, crystals, wrench, 25, enhanced=False)["abs"], 21728)
        self.assertEqual(simulate(items, crystals, wrench, 50, enhanced=False)["abs"], 32960)

    def test_graph_handles_cycles_merges_and_missing_ids(self):
        graph = {1: {"targets": [2, 3]}, 2: {"targets": [1, 4, 99]},
                 3: {"targets": [4]}, 4: {"targets": []}}
        self.assertEqual(list(paths(graph, 1, 4)), [(1, 2, 4), (1, 3, 4)])
        self.assertEqual(list(paths(graph, 1, 99)), [])

    def test_every_link_and_benchmark(self):
        with TemporaryDirectory() as directory:
            out = Path(directory)
            self.assertEqual(analyze(ROOT, out), [])
            with (out / "routes.csv").open(encoding="utf-8", newline="") as f:
                routes = list(csv.DictReader(f))
            self.assertTrue(set(BENCHMARKS) <= {(int(r["source"]), int(r["target"])) for r in routes})
            self.assertTrue(all(int(r["Enhanced"]) <= int(r["Original"]) for r in routes))
            with (out / "edges.csv").open(encoding="utf-8", newline="") as f:
                edges = {(int(r["source"]), int(r["target"])) for r in csv.DictReader(f)}
            weapons, _, _ = load(ROOT)
            self.assertEqual(edges, {(i, t) for i, w in weapons.items() for t in w["targets"]})


if __name__ == "__main__":
    unittest.main()
