"""Fast checks for the offline comparison and failure gates."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import backend_replay as replay


class ReplayTests(unittest.TestCase):
    def test_percentiles_and_budget(self):
        result = replay.stats(range(1, 21))
        self.assertEqual((result["median"], result["p95"], result["over_budget"]), (10.5, 19, 4))
        with self.assertRaises(ValueError):
            replay.stats([])

    def test_actor_identity_and_slot_reuse(self):
        def sample(generations):
            return replay.traces([f"ai {i} 1 {g} 1000 0 2 200 -1 1 0 0 23 30 -9"
                                  for i,g in enumerate(generations)])
        self.assertEqual(sample([5,5,8]), sample([22,22,37]))
        self.assertNotEqual(sample([5,5,8]), sample([5,8,8]))
        with self.assertRaises(ValueError):
            replay.traces(["ai 12 1"])

    def test_script_error_and_warnings(self):
        self.assertEqual(replay.traces(["illegal function call ext 83"])[2], ["83"])
        with self.assertRaises(ValueError):
            replay.traces(["stack traceback"])

    def test_reference_and_failure_exit(self):
        with tempfile.TemporaryDirectory() as d:
            args = ["backend_replay", __file__, "--cases", "combat", "--out", d, "--data", d]
            with patch("sys.argv", args), patch.object(replay,"capture",return_value={"image":"a"}):
                replay.main()
            reference = next(Path(d).glob("verify-*/summary.json"))
            args += ["--reference", str(reference)]
            with patch("sys.argv", args), patch.object(replay,"capture",return_value={"image":"b"}):
                with self.assertRaises(SystemExit):
                    replay.main()
            files = list(Path(d).glob("verify-*/summary.json"))
            self.assertEqual(len(files), 2)
            changed = next(f for f in files if f != reference)
            self.assertEqual(json.loads(changed.read_bytes())["failures"], [["combat-0-candidate",["image"]]])

    def test_budget_failure(self):
        with tempfile.TemporaryDirectory() as d:
            args = ["backend_replay", __file__, "--cases", "combat", "--out", d, "--data", d,
                    "--mode", "bench", "--max-p95", "16.67"]
            with patch("sys.argv", args), patch.object(replay,"capture",return_value={"update":{"p95":18}}):
                with self.assertRaises(SystemExit):
                    replay.main()


if __name__ == "__main__":
    unittest.main()
