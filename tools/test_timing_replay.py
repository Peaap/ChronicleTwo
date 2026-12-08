import unittest

from timing_replay import check_weapon_combat, compare_combat, compare_markers, compare_opening, paired


class TimingReplayTests(unittest.TestCase):
    def test_matches_by_simulation_field_instead_of_row_index(self):
        self.assertEqual(
            paired([(0, "a"), (2, "b")], [(0, "c"), (1, "d"), (2, "e")]),
            [(0, ("a",), ("c",)), (2, ("b",), ("e",))],
        )

    def test_missing_and_duplicate_cues_fail(self):
        for markers in ([], [(2, "event"), (4, "event")]):
            errors = []
            compare_markers([(2, "event")], markers, "Cues", errors)
            self.assertEqual(errors, ["Cues differ in identity or order"])

    def test_detects_camera_drift_with_matching_cut_generations(self):
        def pose(field, x):
            return field, "4", "0", str(x), "0", "0", "0", "0", "0"

        original = [pose(field, field) for field in range(0, 210, 2)]
        native = [pose(field, field + (1 if field == 10 else 0)) for field in range(210)]
        errors = []
        report = compare_opening({"camera": original, "cue": [(0, "event", "500")]},
                                 {"camera": native, "cue": [(0, "event", "500")]}, errors)
        self.assertEqual(report["camera_mismatches"], 1)
        self.assertEqual(report["first_camera_difference_field"], 10)
        self.assertEqual(errors, [])

    def test_opening_uses_event_start_and_compares_each_shot_duration(self):
        def trace(start, cuts, interval):
            camera = [(0, "2", "0", "999", "0", "0", "0", "0", "0")] if start else []
            for field in range(0, 260, interval):
                # The camera jumps at the cue. Comparing opposite sides of
                # that cue would incorrectly report a very large path error.
                x = field + 100 * sum(cut <= field for cut in cuts)
                camera.append((field + start, "4", "0", str(x), "0", "0", "0", "0", "0"))
            return {"camera": camera, "cue": [(start, "event", "500")],
                    "cut": [(start + field, "eye") for field in cuts]}

        errors = []
        report = compare_opening(trace(0, [10, 100, 190], 2), trace(1, [10, 99, 187], 1), errors)
        self.assertEqual(errors, [])
        self.assertEqual(report["native_bootstrap_fields"], 1)
        self.assertEqual(report["maximum_cut_offset_fields"], 3)
        self.assertEqual(report["maximum_camera_error"], 0)

    def test_faster_input_does_not_count_as_shorter_enemy_stagger(self):
        def trace(press, motion, hit, reaction, recovery):
            return {
                "target": [(0, "18")],
                "attack": [(press,)],
                "player": [(0, "idle"), (motion, "swing")],
                "hit": [(hit, "18", "27", "0")],
                "enemy": [(hit, "18", "200", "203", "0", "0"),
                          (reaction, "18", "500", "203", "0", "0"),
                          (recovery, "18", "200", "203", "0", "0")],
            }

        errors = []
        compare_combat(trace(10, 12, 32, 34, 62), trace(9, 10, 29, 30, 57), errors)
        self.assertEqual(errors, [])

    def test_weapon_combat_needs_a_gunshot_after_equipping_and_one_charge_after_release(self):
        trace = {
            "equipment": [(0, "4", "27", "300"), (2251, "90", "27", "300"), (2296, "90", "27", "290")],
            "player_sample": [(59, 5), (74, 36), (163, 24), (2296, 36), (2314, 5), (2443, 24), (2667, 33)],
            "charge": [(2593, "1201", "1", "20.0"), (2661, "1202", "0", "0.0")],
        }
        errors = []
        check_weapon_combat(trace, errors)
        self.assertEqual(errors, [])

        trace["player_sample"].remove((2314, 5))
        trace["charge"].insert(1, (2660, "1202", "1", "0.0"))
        errors = []
        check_weapon_combat(trace, errors)
        self.assertEqual(errors, ["Missing gunshot sample before or after the equipment change",
                                  "The upgraded weapon did not charge while held and attack once on release"])


if __name__ == "__main__":
    unittest.main()
