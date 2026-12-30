import unittest

from scene_memory import LIMITS, MIB, STAGES, assess


def checkpoints(rounds=5):
    rows = []
    for visit in range(2 * rounds):
        _, loop, map_id, floor = STAGES[visit % 2]
        for phase in ("play", "exit"):
            rows.append(dict(dict.fromkeys(LIMITS, 200 if loop == 1 else 100),
                             loop=loop, map=map_id, floor=floor, phase=phase, visit=visit + 1,
                             over_budget=0, rss=300, startup_peak=0, scene_peak=10))
    return rows


class SceneMemoryTest(unittest.TestCase):
    def test_different_scenes_and_warmup(self):
        rows = checkpoints()
        rows[0]["active"] = 1
        rows[9]["textures"] = 300
        self.assertFalse(assess(rows, 5, 2)["failures"])

    def test_missing_or_reordered_samples(self):
        rows = checkpoints()
        with self.assertRaises(ValueError):
            assess(rows[:-1], 5, 2)
        rows[1], rows[2] = rows[2], rows[1]
        with self.assertRaises(ValueError):
            assess(rows, 5, 2)

    def test_spike_and_retained_growth(self):
        for key in LIMITS:
            with self.subTest(key=key):
                rows = checkpoints()
                rows[14][key] += LIMITS[key] + 1
                self.assertIn("town-play " + key, assess(rows, 5, 2)["failures"][0])

    def test_capacity_failure_even_during_warmup(self):
        rows = checkpoints()
        rows[0]["over_budget"] = 1
        self.assertTrue(assess(rows, 5, 2)["failures"])

    def test_long_run_detects_slow_growth_below_spike_limit(self):
        rows = checkpoints(16)
        for i, row in enumerate(rows):
            row["private"] += (i // 4) * 2 * MIB
        self.assertEqual(len(assess(rows, 16, 6)["failures"]), 4)

    def test_small_allocator_variance(self):
        rows = checkpoints()
        rows[-1]["private"] += 32 * MIB
        self.assertFalse(assess(rows, 5, 2)["failures"])


if __name__ == "__main__":
    unittest.main()
