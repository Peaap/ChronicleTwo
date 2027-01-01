"""Compare ChronicleTwo simulation traces at original cadence and native 60 Hz."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from collections import Counter, defaultdict
import csv
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile


CASES = {
    "opening": ("opening", 1200, ""),
    "combat": ("dungeon:3:1", 300, "8 cross\n18\n"),
    "charge": ("dungeon:0:5", 330, "18 cross\n34\n106 cross\n206\n"),
    "weapon-combat": ("dungeon:3:1", 2760, (Path(__file__).parent / "input" / "weapon-combat.input").read_text(encoding="ascii")),
    "ridepod": ("dungeon:0:5", 290, "18 128 0 128 128\n94\n"),
    "town-walk": ("town:10", 400, "30 128 58 128 128\n130\n"),
    "chest": ("dungeon:3:1", 460, "30 cross\n40\n290 cross\n300\n360 cross\n370\n"),
    "mimic": ("dungeon:4:13", 330, ""),
    "chest-key": ("dungeon:0:5", 460, "30 cross\n40\n290 cross\n300\n360 cross\n370\n"),
    "fish-race": ("town:96", 5500, ""),
    "spheda": ("dungeon:0:1", 1180, (Path(__file__).parent / "input" / "spheda.input").read_text(encoding="ascii")
               + "\n# Answer the prompt to return to the landed Sphere.\n950 cross\n954\n"),
    "spheda-retry": ("dungeon:0:1", 1440, (Path(__file__).parent / "input" / "spheda.input").read_text(encoding="ascii")
                     + "\n1040 left\n1044\n1120 cross\n1124\n1250 cross\n1254\n"),
    "spheda-best": ("dungeon:0:1", 1830, (Path(__file__).parent / "input" / "spheda.input").read_text(encoding="ascii")
                    + "\n1270 cross\n1274\n1410 cross\n1414\n1580 cross\n1584\n"),
    "spheda-score": ("dungeon:0:1", 2000, (Path(__file__).parent / "input" / "spheda.input").read_text(encoding="ascii")
                     + "\n# Advance the cup-in results.\n1350 cross\n1354\n1470 cross\n1474\n1590 cross\n1594\n"),
    "aquarium-feed": ("town:10", 1700, """300 triangle
302
420 cross
422
660 triangle
662
700 down
702
740 cross
742
780 cross
782
820 cross
822
"""),
    "aquarium-battle": ("town:10", 1000, "300 triangle\n302\n420 cross\n422\n"),
    "aquarium-breed": ("town:10", 1250, "300 triangle\n302\n420 cross\n422\n"),
    "georama": ("georama:0", 750, """40 select
48
130 triangle
138
300 circle
308
350 185 128 128 128
376
500 select
508
"""),
    "fishing": ("town:10", 1800, """300 triangle
301
420 cross
421
540 right
545
570 right
575
600 cross
605
670 cross
675
750 circle
755
820 circle
825
1100 cross
1110
1200 cross
1210
1650 cross
1740
"""),
    "fishing-bite": ("town:10", 4800, """300 triangle
301
420 cross
421
540 right
545
570 right
575
600 cross
605
670 cross
675
750 circle
755
820 circle
825
1100 cross
1110
1118 128 0 128 128
1168
1200 cross
1210
# Rod ready at 840, seeded bite 1636 fields later. Pull 12 fields after the bite.
2488 255 128 128 128
2496
""" + "".join(f"{tick} cross\n{tick + 16}\n" for tick in range(2508, 4710, 120))),
}


PLAYER_SAMPLE = re.compile(r"^audio:\s+port 9 program (\d+) note \d+ -> sample \d+ .* gain ([\d.]+),")


# Equip the rod, toggle on/off before the first cast, then enable for two catches.
CASES["fishing-auto"] = ("town:10", 11000, CASES["fishing-bite"][2].split("1100 cross")[0] + """1100 l3
1102
1110 l3
1112
1200 l3
1205
""")
# Cast by hand, then supply no hook, reel, or recast inputs.
CASES["fishing-easy"] = ("town:10", 6000, CASES["fishing-bite"][2].split("# Rod ready")[0])
CASES["fishing-fast"] = ("town:10", 7500, CASES["fishing-auto"][2])
CASES["spheda-repeat"] = CASES["spheda-best"]
# Use the losing retry tee with the normal win acknowledgement inputs.
CASES["spheda-guided"] = CASES["spheda-best"]


def parse_trace(path):
    rows = {}
    field = -1
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if (position := line.find("timing ")) > 0 and line[position:].startswith(("timing spheda-", "timing cut ")):
            # Legacy sprite diagnostics can write to stdout without a newline.
            line = line[position:]
        if line.startswith("timing "):
            _, kind, tick, *values = line.split()
            rows.setdefault(kind, []).append((int(tick), *values))
            if kind == "equipment":
                field = int(tick)
        elif field >= 0 and (sample := PLAYER_SAMPLE.match(line)) and float(sample[2]) > 0:
            rows.setdefault("player_sample", []).append((field, int(sample[1])))
    return rows


def script_summary(trace):
    """Separate request counts from observed outcomes in the native replay."""
    modules = defaultdict(lambda: {"programs": set(), "resumes": Counter(), "calls": Counter()})
    for tick, name, program, status in trace.get("resume", []):
        modules[name]["programs"].add(int(program))
        modules[name]["resumes"][status] += 1
    for tick, name, program, number, command, *_ in trace.get("call", []):
        modules[name]["programs"].add(int(program))
        modules[name]["calls"][number if command == "generic" else command] += 1
    for module in modules.values():
        module["programs"] = sorted(module["programs"])
    repeats = {}
    for kind, offset in (("camera", 3), ("player", 2), ("ridepod", 3)):
        rows = trace.get(kind, [])
        repeats[kind] = sum(a[offset:] == b[offset:] for a, b in zip(rows, rows[1:]) if b[0] > a[0])
    return {"modules": dict(sorted(modules.items())), "repeated_samples_including_idle": repeats,
            "confirmed_hit_fields": [r[0] for r in trace.get("hit", [])]}


def paired(rows_a, rows_b):
    by_field = {row[0]: row[1:] for row in rows_b}
    return [(row[0], row[1:], by_field[row[0]]) for row in rows_a if row[0] in by_field]


def compare_markers(a, b, label, errors):
    if [row[1:] for row in a] != [row[1:] for row in b]:
        errors.append(f"{label} differ in identity or order")
    elif any(abs(x[0] - y[0]) > 2 for x, y in zip(a, b)):
        errors.append(f"{label} differ by more than two simulation fields")


def transitions(rows, column):
    return [
        (row[0], row[column])
        for index, row in enumerate(rows)
        if index == 0 or row[column] != rows[index - 1][column]
    ]


def compare_opening(a, b, errors):
    def opening_timeline(trace):
        # The asset handoff can publish a bootstrap camera before the first
        # scene starts. Compare elapsed scene time from the first event cue.
        start = next((field for field, kind, *_ in trace.get("cue", []) if kind == "event"), None)
        if start is None:
            errors.append("Opening replay did not publish its first event cue")
            start = 0

        def anchored(kind):
            return [(field - start, *data) for field, *data in trace.get(kind, []) if field >= start]

        # Take the final pose if the event engine publishes twice on one field.
        camera = {row[0]: row for row in anchored("camera")}
        return start, camera, anchored("cue"), anchored("cut")

    def cut_intervals(cuts):
        return [(field - previous, *data) for previous, (field, *data)
                in zip([0] + [row[0] for row in cuts], cuts)]

    def camera_error(left, right):
        return max(math.dist(tuple(map(float, left[start:start + 3])),
                             tuple(map(float, right[start:start + 3]))) for start in (2, 5))

    original_start, original_poses, original_cues, original_cuts = opening_timeline(a)
    native_start, native_poses, native_cues, native_cuts = opening_timeline(b)
    original, native = list(original_poses.values()), list(native_poses.values())
    compare_markers(transitions(original, 1), transitions(native, 1), "Event generations", errors)
    compare_markers(original_cues, native_cues, "Script cues", errors)
    compare_markers(cut_intervals(original_cuts), cut_intervals(native_cuts), "Camera cut intervals", errors)
    cut_pairs = [(left[0], right[0]) for left, right in zip(original_cuts, native_cuts) if left[1:] == right[1:]]
    crossed_cut_fields = {field for left, right in cut_pairs for field in range(min(left, right), max(left, right))}
    samples = paired(original, native)
    pose_errors = [(field, camera_error(left, right)) for field, left, right in samples
                   if left[0] == right[0] and field not in crossed_cut_fields]
    moving = sum(a[2:] != b[2:] and b[2:] != c[2:] and b[0] - a[0] == c[0] - b[0] == 1
                 for a, b, c in zip(native, native[1:], native[2:]))
    if len(pose_errors) < 100 or not moving:
        errors.append("Missing shared camera samples or consecutive native motion")
    off_path = [(field, error) for field, error in pose_errors if error > 0.1]
    # Keep the strict comparison above. Diagnose one-field phase shifts
    # separately without allowing a different camera generation to match.
    outside_one_field = []
    for field, error in off_path:
        left = original_poses[field][1:]
        nearby = [native_poses[t][1:] for t in (field - 1, field + 1)
                  if t in native_poses and native_poses[t][1] == left[0] and t not in crossed_cut_fields]
        if not any(camera_error(left, right) <= 0.1 for right in nearby):
            outside_one_field.append(field)
    cut_error = max((camera_error(original_poses[left][1:], native_poses[right][1:])
                     for left, right in cut_pairs if left in original_poses and right in native_poses), default=0)
    return {"shared_camera_samples": len(pose_errors), "native_moving_triplets": moving,
            "original_bootstrap_fields": original_start, "native_bootstrap_fields": native_start,
            "camera_mismatches": len(off_path),
            "outside_one_field": len(outside_one_field),
            "first_camera_difference_field": off_path[0][0] if off_path else None,
            "maximum_cut_offset_fields": max((abs(left - right) for left, right in cut_pairs), default=0),
            "maximum_cut_error": cut_error,
            "maximum_camera_error": max((error for _, error in pose_errors), default=None)}


def combat_checkpoints(trace):
    player = trace.get("player", [])
    enemies = trace.get("enemy", [])
    target = next((row[1] for row in trace.get("target", [])), None)
    for field, slot, damage, guarded in trace.get("hit", []):
        if slot != target:
            continue
        press = next((row[0] for row in reversed(trace.get("attack", [])) if row[0] <= field), None)
        if press is None:
            continue
        before = next((row[1] for row in reversed(player) if row[0] < press), None)
        start = next((row[0] for row in player if press <= row[0] <= field and row[1] != before), None)
        states = transitions([row for row in enemies if row[0] >= field and row[1] == slot], 2)
        reaction = next(((tick, state) for tick, state in states if state in ("500", "700")), None)
        recovery = next((tick for tick, _ in states if reaction and tick > reaction[0]), None)
        return {"slot": int(slot), "damage": int(damage), "guarded": bool(int(guarded)),
                "press": press, "motion": start, "hit": field,
                "reaction": reaction[0] if reaction else None, "recovery": recovery}
    return None


def first_attack_motion(trace):
    for press, in trace.get("attack", []):
        player = trace.get("player", [])
        before = next((row[1] for row in reversed(player) if row[0] < press), None)
        start = next((row[0] for row in player if press <= row[0] <= press + 16 and row[1] != before), None)
        if before is not None and start is not None:
            return {"press": press, "motion": start, "startup_fields": start - press}
    return None


def compare_combat(a, b, errors):
    original, native = combat_checkpoints(a), combat_checkpoints(b)
    original_motion, native_motion = first_attack_motion(a), first_attack_motion(b)
    if not original_motion or not native_motion:
        errors.append("Missing attack animation after the scripted input")
    if original is None or native is None:
        errors.append("Fixture did not observe a confirmed hit in both modes")
    else:
        for key in ("slot", "damage", "guarded"):
            if original[key] != native[key]:
                errors.append(f"Different combat {key}")
        for label, start, stop in (("attack windup", "motion", "hit"),
                                   ("enemy stagger", "reaction", "recovery")):
            if any(sample[key] is None for sample in (original, native) for key in (start, stop)):
                errors.append(f"Missing combat {label}")
                continue
            original_duration = original[stop] - original[start]
            native_duration = native[stop] - native[start]
            if abs(original_duration - native_duration) > 2:
                errors.append(f"Combat {label} took {original_duration} fields originally and {native_duration} at 60 Hz")
    positions = []
    through_recovery = []
    if original and native and original["slot"] == native["slot"]:
        slot = str(original["slot"])
        for field, x, y in paired([row for row in a["enemy"] if row[1] == slot],
                                  [row for row in b["enemy"] if row[1] == slot]):
            distance = math.dist(tuple(map(float, x[3:])), tuple(map(float, y[3:])))
            positions.append(distance)
            if original["recovery"] and native["recovery"] and field <= max(original["recovery"], native["recovery"]):
                through_recovery.append(distance)
    return {"original": original, "native60": native,
            "original_attack_motion": original_motion, "native60_attack_motion": native_motion,
            "maximum_error_through_recovery": max(through_recovery, default=None),
            "maximum_enemy_position_error": max(positions, default=None)}


def compare_georama(a, b, errors):
    original, native = a.get("town", []), b.get("town", [])
    modes_a, modes_b = transitions(original, 1), transitions(native, 1)
    for modes in (modes_a, modes_b):
        states = [mode for _, mode in modes]
        if not states or states[0] != "1" or "2" not in states or "5" not in states or states[-1] != "1":
            errors.append("Missing Georama entry, parts menu, or return to walking")
    compare_markers(modes_a, modes_b, "Georama mode transitions", errors)
    if all(row[3:] for row in original + native):
        compare_markers(transitions(original, 3), transitions(native, 3), "Georama camera changes", errors)
    walking = [(field, float(x[1]), float(y[1])) for field, x, y in paired(original, native) if x[0] == y[0] == "1"]
    differences = [abs((x - y + 12.0) % 24.0 - 12.0) for _, x, y in walking]
    original_step = max((abs((b[1] - a[1] + 12.0) % 24.0 - 12.0)
                         for a, b in zip(walking, walking[1:]) if b[0] - a[0] == 2), default=0)
    if not walking or max(differences) > original_step + 0.0001:
        errors.append("Town clock differs by more than one original update")
    def cursor_distance(trace):
        samples = [(field, (float(x), float(z))) for field, x, z in trace.get("cursor", [])]
        start = next((position for field, position in reversed(samples) if field < 350), None)
        stop = next((position for field, position in samples if field >= 382), None)
        return math.dist(start, stop) if start and stop else None

    cursor_a, cursor_b = cursor_distance(a), cursor_distance(b)
    if cursor_a is None or cursor_b is None or min(cursor_a, cursor_b) < 1.0:
        errors.append("The Georama cursor did not complete its movement checkpoint")
    elif abs(cursor_a - cursor_b) > 5.0:
        errors.append("Georama cursor travel differs by more than five game units")
    return {"original_modes": modes_a, "native60_modes": modes_b,
            "maximum_clock_error": max(differences, default=None),
            "original_cursor_travel": cursor_a, "native60_cursor_travel": cursor_b}


def compare_fishing(a, b, errors):
    def cast_duration(trace):
        modes = transitions(trace.get("fishing", []), 1)
        for (start, mode), (finish, next_mode) in zip(modes, modes[1:]):
            if (mode, next_mode) == ("2", "3"):
                return finish - start
        return None

    if a.get("fishing-bank-unavailable") or b.get("fishing-bank-unavailable"):
        errors.append("The fishing fixture did not find castable water")
    original, native = cast_duration(a), cast_duration(b)
    if original is None or native is None:
        errors.append("Fishing did not complete a cast in both modes")
    elif abs(original - native) > 2:
        errors.append(f"Casting took {original} fields originally and {native} at 60 Hz")
    return {"original_cast_fields": original, "native60_cast_fields": native}


def compare_auto_fishing(trace, errors):
    rows = trace.get("fishing", [])
    modes = transitions(rows, 1)
    if [m for _, m in modes] != ["0"] + ["1", "2", "3", "5", "7", "0"] * 2:
        errors.append(f"Expected two catches and a stop after bait exhaustion, saw {modes}")
    elif modes[1][0] < 350 or rows[-1][-1] != "-1":
        errors.append("Cast while disabled or bait not consumed")
    return {"modes": modes}


def compare_fishing_bite(trace, errors):
    rows = trace.get("fishing", [])
    bite = next((row[0] for row in rows if len(row) > 11 and row[1] == "3"
                 and row[9] == "3" and int(row[11]) > 0), None)
    battle = [row for row in rows if row[1] == "5"]
    outcome = next((row[1] for row in rows if row[1] in ("6", "7")), None)
    if trace.get("fishing-bank-unavailable") or bite is None or not battle:
        errors.append("The 60 Hz fishing replay did not hook a fish from the canal")
    if battle and bite is not None and not 0 < battle[0][0] - bite <= 60:
        errors.append("The hook input missed the fish's pull window")
    moving = sum(a[0] + 1 == b[0] and a[6:9] != b[6:9] for a, b in zip(battle, battle[1:]))
    if moving < 100 or outcome is None:
        errors.append("The 60 Hz fishing battle did not move and reach a result")
    return {"bite_field": bite, "hook_field": battle[0][0] if battle else None,
            "battle_moving_fields": moving, "result": {"6": "escaped", "7": "landed"}.get(outcome)}


def compare_mimic(a, b, errors):
    metrics = {}
    for mode, trace in (("original", a), ("native60", b)):
        boxes = trace.get("mimic_box", [])
        reveal = trace.get("mimic_reveal", [])
        actors = trace.get("mimic_actor", [])
        if len(boxes) != 1 or not reveal or not actors:
            errors.append(f"{mode} missing generated chest, reveal or live Mimic")
            continue
        species, *xyz = boxes[0]
        origin = list(map(float, xyz))
        tick, monster, *coords = actors[0]
        if int(monster) != species or not math.dist(origin, [0, 0, 0]) > 1:
            errors.append(f"{mode} wrong Mimic or unusable test chest")
        # Compare world coordinates rather than comparing two potentially broken runs.
        for stage, pos in (("reveal", reveal[-1][1:]), ("placement", coords[:3]), ("actor", coords[3:])):
            if not math.dist(origin, list(map(float, pos))) < 0.1:
                errors.append(f"{mode} Mimic {stage} at {pos} instead of {origin}")
        metrics[mode] = {"monster": species, "chest": origin, "activation_field": tick}
    return metrics


def compare_chest(a, b, errors):
    def measure(trace):
        poses = [(field, float(angle)) for field, state, angle in trace.get("chest", []) if state == "2"]
        reward = [float(height) for _, height in trace.get("chest_item", [])]
        if len(poses) < 10 or len(reward) < 5:
            return None
        steps = [(current[0] - previous[0], abs(current[1] - previous[1]))
                 for previous, current in zip(poses, poses[1:])]
        return {"reward_rise": max(reward) - min(reward),
                "reward_rest_above_spawn": reward[-1] - min(reward),
                "reward_peak_above_rest": max(reward) - reward[-1],
                "largest_lid_step": max(distance for _, distance in steps),
                "consecutive_lid_steps": sum(span == 1 and distance > 0.00001 for span, distance in steps)}

    original, native = measure(a), measure(b)
    if original is None or native is None:
        errors.append("Chest opening did not present its reward in both modes")
    elif abs(original["reward_rise"] - native["reward_rise"]) > 2.0:
        errors.append("The reward rises to a different height at native 60 Hz")
    if native and native["consecutive_lid_steps"] < 20:
        errors.append("The native chest lid did not advance smoothly across fields")
    if native and (native["largest_lid_step"] > 0.2 or native["reward_peak_above_rest"] < 1.0):
        errors.append("The native chest lid snapped or the reward hop did not arc")
    if any(cadence is not None and cadence["reward_rest_above_spawn"] < 30.0 for cadence in (original, native)):
        errors.append("The reward settled too low to clear the raised lid")
    return {"original": original, "native60": native}


def compare_charge(a, b, errors):
    result = {}
    for label, trace in (("original", a), ("native60", b)):
        rows = trace.get("charge", [])
        armed = [field for field, state, held, _ in rows if state == "1201" and held == "1"]
        attacks = [field for field, state in transitions(rows, 1) if state == "1202"]
        long_release = next((field for field, held in transitions(rows, 2) if held == "0" and field >= 206), None)
        if not armed or len(attacks) != 1 or long_release is None or not 0 <= attacks[0] - long_release <= 4:
            errors.append(f"{label} failed to charge while held and attack once on release")
        result[label] = {"first_armed_field": armed[0] if armed else None, "release_field": long_release,
                         "attack_fields": attacks}
    return result


def check_weapon_combat(trace, errors):
    equipment = trace.get("equipment", [])
    # Chapter four starts Max with the same gun and a different melee weapon.
    swapped = next((field for field, melee, gun, _ in equipment if (melee, gun) == ("90", "27")), None)
    if not equipment or equipment[0][1:3] != ("4", "27") or swapped is None:
        errors.append("Max did not return to combat with the upgraded True Battle Wrench equipped")

    samples = trace.get("player_sample", [])
    sounds = {}
    # These are the playable sample programs in this fixture's Max and gun sound bank.
    for name, program in (("gunshot", 5), ("attack_voice", 24), ("hurt_voice", 36)):
        before = [field for field, part in samples if part == program and field < 300]
        after = [field for field, part in samples if part == program and swapped is not None and field >= swapped]
        if not before or not after:
            errors.append(f"Missing {name.replace('_', ' ')} sample before or after the equipment change")
        sounds[name] = {"before": before, "after": after}

    health_drops = {field for previous, (field, _, _, hp) in zip(equipment, equipment[1:])
                    if swapped is not None and field >= swapped and float(hp) < float(previous[3])}
    if not health_drops.intersection(sounds["hurt_voice"]["after"]):
        errors.append("The hurt voice did not play when Max took damage after the equipment change")

    charge = trace.get("charge", [])
    armed = next((field for field, state, held, _ in charge if field >= 2535 and state == "1201" and held == "1"), None)
    released = next((field for field, held in transitions(charge, 2) if field >= 2630 and held == "0"), None)
    attacks = [field for field, state in transitions(charge, 1) if field >= 2535 and state == "1202"]
    if armed is None or released is None or armed >= released or len(attacks) != 1 or not 0 <= attacks[0] - released <= 4:
        errors.append("The upgraded weapon did not charge while held and attack once on release")
    charge_voice = [field for field, program in samples if program == 33 and attacks and attacks[0] <= field <= attacks[0] + 30]
    if len(charge_voice) != 1:
        errors.append("The charge attack did not play its voice sample once")

    return {"equipped_field": swapped, "sounds": sounds, "damage_fields_after_swap": sorted(health_drops),
            "armed_field": armed, "release_field": released, "attack_fields": attacks, "charge_voice_fields": charge_voice}


def compare_ridepod(a, b, errors):
    result = {}
    pose_windows = []
    for label, trace in (("original", a), ("native60", b)):
        walking = [(field, run, float(frame), float(x), float(z))
                   for field, move_type, run, frame, x, z in trace.get("ridepod", [])
                   if move_type == "1" and 24 <= field <= 84]
        running = [row for row in walking if row[1] == "1"]
        if len(running) < 12 or len({row[2] for row in running}) < 8:
            errors.append(f"{label} failed to play the Ridepod run animation at full stick")
        pose_windows.append(running)
        travel = math.hypot(walking[-1][3] - walking[0][3], walking[-1][4] - walking[0][4]) if walking else 0.0
        if travel < 50.0:
            errors.append(f"{label} did not move the Ridepod through the run segment")
        result[label] = {"samples": len(walking), "running_samples": len(running),
                         "distinct_run_poses": len({row[2] for row in running}), "run_distance": travel}
    shared = paired(*pose_windows)
    matched = sum(abs(a[1] - b[1]) < 0.3 for field, a, b in shared if field >= 42)
    if matched < 15:
        errors.append("The Ridepod run did not maintain its pose cadence at matching timestamps")
    if abs(result["original"]["run_distance"] - result["native60"]["run_distance"]) > 7.0:
        errors.append("The Ridepod travelled a different distance at native 60 Hz")
    result["matching_run_poses"] = matched
    return result


def compare_town_walk(a, b, errors):
    result = {}
    for label, trace in (("original", a), ("native60", b)):
        walk = [(field, float(pose), float(x), float(z)) for field, walking, pose, x, z in trace.get("town_walk", [])
                if walking == "1" and 62 <= field <= 116]
        if len(walk) < 12:
            errors.append(f"{label} did not sustain the town walk animation")
            result[label] = None
            continue
        first, last = walk[0], walk[-1]
        advancement = sum(max(0.0, y[1] - x[1]) for x, y in zip(walk, walk[1:]))
        distance = math.hypot(last[2] - first[2], last[3] - first[3])
        if distance < 20.0:
            errors.append(f"{label} was unable to move through the town walk interval")
        result[label] = {"motion_per_field": advancement / (last[0] - first[0]), "walk_distance": distance}
    original, native = result["original"], result["native60"]
    if original and native and abs(original["motion_per_field"] - native["motion_per_field"]) > 0.025:
        errors.append("Town walk animation plays at a different speed at native 60 Hz")
    return result


def compare_fish_race(a, b, errors):
    baseline = a.get("fish-race", [])
    native = b.get("fish-race", [])
    baseline_stages = transitions(baseline, 1)
    native_stages = transitions(native, 1)
    expected = [str(n) for n in range(6)]
    if [stage for _, stage in baseline_stages] != expected or [stage for _, stage in native_stages] != expected:
        errors.append("Finny Frenzy did not complete all six race stages in both modes")
    else:
        compare_markers(baseline_stages, native_stages, "Finny Frenzy stages", errors)
    race_rows = [row for row in native if row[1] == "2"]
    moving_fields = sum(y[0] - x[0] == 1 and float(y[3]) > float(x[3])
                        for x, y in zip(race_rows, race_rows[1:]))
    if moving_fields < 60:
        errors.append("Finny Frenzy fish did not advance on successive native 60 Hz fields")
    common = paired([row for row in baseline if row[1] == "2"], race_rows)
    max_progress_error = max((abs(float(x[2]) - float(y[2])) for _, x, y in common), default=None)
    if max_progress_error is None or max_progress_error > 0.0001:
        errors.append("Finny Frenzy fish traveled different distances at matching times")
    track = b.get("fish-track", [])
    racers = {int(racer) for _, racer, _, _ in track}
    wall_margin = min((min(float(inside), float(outside)) for _, _, inside, outside in track), default=None)
    if racers != set(range(6)) or len(track) < 6 * len(race_rows):
        errors.append("Missing native 60 Hz wall clearance samples for the six racers")
    if wall_margin is None or wall_margin < -0.01:
        errors.append("A racer crossed the course wall clearance")
    return {"original_stages": baseline_stages, "native60_stages": native_stages,
            "native60_moving_fields": moving_fields, "maximum_progress_error": max_progress_error,
            "track_samples": len(track), "minimum_wall_margin": wall_margin}


def compare_aquarium(a, b, errors, checkpoint, label, minimum_motion=30):
    baseline = a.get("aquarium", [])
    native = b.get("aquarium", [])
    first = next((row[0] for row in baseline if checkpoint(row)), None)
    second = next((row[0] for row in native if checkpoint(row)), None)
    if first is None or second is None:
        errors.append(f"{label} did not complete in both aquarium replays")
    elif abs(first - second) > 4:
        errors.append(f"{label} completed at different times")
    positions = [(row[0], tuple(map(float, row[4:7]))) for row in native]
    moving = sum(y[0] - x[0] == 1 and x[1] != y[1] for x, y in zip(positions, positions[1:]))
    if moving < minimum_motion:
        errors.append("The aquarium fish did not move across successive native updates")
    return {"original_checkpoint": first, "native60_checkpoint": second, "native60_moving_updates": moving}


def compare_spheda(original, native, errors, scored=False):
    def checkpoints(trace, cadence):
        shot = trace.get("spheda-shot", [])
        gauge = trace.get("spheda-gauge", [])
        swing = [(field, float(frame)) for field, frame in trace.get("spheda-swing", [])]
        poses = [(field, float(x), float(y), float(z)) for field, x, y, z, _ in trace.get("spheda-ball", [])]
        scores = trace.get("spheda-score", [])
        par = trace.get("spheda-par", [])
        result = [row for row in gauge if row[1] == "-1" and row[4] not in ("-10", "4", "5")]
        if len(trace.get("spheda-tee", [])) != 1 or len(shot) != 1:
            errors.append(f"{cadence} did not start exactly one shot from the bonus tee")
        if len(result) != 1 or [state for _, state in transitions(gauge, 1)] != ["0", "1", "2", "3", "4", "-1"]:
            errors.append(f"{cadence} power gauge did not charge, set power and judge impact once")
        if len(swing) < 4 or max(frame for _, frame in swing) - min(frame for _, frame in swing) < 1.0:
            errors.append(f"{cadence} did not advance the swing animation")
        if [(before, after) for _, before, after in par] != [("7", "6")]:
            errors.append(f"{cadence} did not consume exactly one stroke")
        if scored and [(hole, score) for _, hole, score in scores] != [("8", "9")]:
            errors.append(f"{cadence} did not write the final hole's cup-in score exactly once")
        elif not scored and scores:
            errors.append(f"{cadence} scored on the open fairway shot")
        if len(poses) < 10 or not all(math.isfinite(value) for row in poses for value in row[1:]):
            errors.append(f"{cadence} did not publish a complete ball path")
            return {}

        tee_height = poses[0][2]
        flight = [row for row in poses[1:] if not swing or row[0] >= swing[0][0]]
        if not flight or max(row[2] for row in flight) <= tee_height + 4.0:
            errors.append(f"{cadence} ball did not rise above the tee")
            return {}
        moving = sum(right[0] - left[0] == 1 and math.dist(left[1:], right[1:]) > 0.01
                     for left, right in zip(flight, flight[1:]))
        if cadence == "60 Hz" and moving < 8:
            errors.append("Ball flight did not update on successive native fields")
        bounced = any(middle[2] <= tee_height + 4.0 and left[2] > middle[2] + 0.1 and right[2] > middle[2] + 0.1
                      for left, middle, right in zip(flight, flight[1:], flight[2:]))
        if not scored and (not bounced or abs(flight[-1][2] - tee_height) > 4.0):
            errors.append(f"{cadence} fairway shot did not bounce and settle on the floor")
        if scored and scores and scores[0][0] <= flight[-1][0]:
            errors.append(f"{cadence} score did not follow the ball flight")

        return {"flight_fields": flight[-1][0] - flight[0][0], "apex": max(row[2] for row in flight),
                "moving_fields": moving, "bounced": bounced, "last_ball_position": flight[-1][1:],
                "impact_to_launch": flight[0][0] - result[0][0] if result else None,
                "score": int(scores[0][2]) if scores else None}

    baseline = checkpoints(original, "Authored cadence")
    converted = checkpoints(native, "60 Hz")
    if baseline and converted:
        original_launch, native_launch = baseline["impact_to_launch"], converted["impact_to_launch"]
        if original_launch is not None and native_launch is not None and abs(original_launch - native_launch) > 4:
            errors.append("Spheda impact-to-launch timing changed by more than four simulation fields")
        # A scoring shot ends at the goal trigger, before the ball settles.
        if not scored:
            distance = math.dist(baseline["last_ball_position"], converted["last_ball_position"])
            converted["settle_distance_error"] = distance
            if distance > 5 or abs(baseline["flight_fields"] - converted["flight_fields"]) > 4:
                errors.append("Spheda settled over five units away or flight changed by over four fields")
    return {"original": baseline, "native60": converted}


COMPARISONS = {
    "mimic": compare_mimic,
    "chest-key": compare_chest,
    "charge": compare_charge,
    "ridepod": compare_ridepod,
    "town-walk": compare_town_walk,
    "opening": compare_opening, "combat": compare_combat, "georama": compare_georama,
    "fishing": compare_fishing, "fishing-bite": compare_fishing_bite, "fishing-auto": compare_auto_fishing,
    "fishing-fast": compare_auto_fishing, "fishing-easy": compare_fishing_bite,
    "chest": compare_chest, "fish-race": compare_fish_race,
    "spheda": compare_spheda, "spheda-score": lambda a, b, e: compare_spheda(a, b, e, scored=True),
    "aquarium-feed": lambda a, b, e: compare_aquarium(a, b, e, lambda row: 0 <= int(row[8]) < 30, "Feeding"),
    "aquarium-battle": lambda a, b, e: compare_aquarium(a, b, e, lambda row: int(row[9]) > 20, "Battle training", 8),
    "aquarium-breed": lambda a, b, e: compare_aquarium(a, b, e, lambda row: row[2] == "4" and row[11] == "0", "Breeding"),
}


def run_case(case, args):
    jump, fields, schedule = CASES[case]
    traces = []
    errors = []
    # These end-to-end input checks exercise native cadence with interpolation off.
    guided = case == "spheda-guided"
    dungeon_golf = guided or case in ("spheda-retry", "spheda-best", "spheda-repeat")
    automatic = case in ("fishing-auto", "fishing-fast")
    modes = (1,) if dungeon_golf or automatic or case in ("fishing-bite", "fishing-easy", "weapon-combat") else (0, 1)
    for mode in modes:
        log = args.output / f"{case}-{mode}.log"
        with tempfile.TemporaryDirectory(prefix=f"dc2-{case}-{mode}-") as directory:
            profile = Path(directory)
            (profile / "config.json").write_text(json.dumps({"video": {"interpolation": False},
                                                              "game": {"autosave": False}}), encoding="utf-8")
            if guided:
                (profile / "balance.json").write_text('{"guaranteed_spheda":true}', encoding="utf-8")
            if case == "fishing-easy":
                (profile / "balance.json").write_text(json.dumps({
                    "georamod": {"Enhanced": {"auto_fishing": False, "easy_fishing": True}}
                }), encoding="utf-8")
            if case == "fishing-fast":
                (profile / "balance.json").write_text(json.dumps({
                    "preset": "Custom", "fast_fishing": True, "custom": {"fp_percent": 1000}
                }), encoding="utf-8")
            script = profile / "schedule.input"
            script.write_text(schedule or "0\n", encoding="ascii")
            env = {key: value for key, value in os.environ.items() if not key.upper().startswith("DC2_")}
            env.update(DC2_NATIVE_60=str(mode), DC2_FIRST_FLOOR_60="0", DC2_TIMING_REPLAY="spheda-retry" if guided else "fishing-auto" if automatic else "fishing-bite" if case == "fishing-easy" else case)
            if args.script_trace:
                env["DC2_SCRIPT_TRACE"] = "1"
            if args.stats or dungeon_golf:
                env["DC2_GAMEPLAY_STATS"] = "1"
            command = [str(args.exe), "--offscreen", "--window", "640x360", "--jump", jump,
                       "--fast-load", "--run-dir", directory, "--save", str(profile / "saves"),
                       "--data", str(args.data), "--input", str(script),
                       "--seed", "1234", "--frames", str(fields if mode or case == "fishing" else fields // 2)]
            if automatic or case in ("fishing", "fishing-bite", "fishing-easy"):
                # Equipping the rod uses the menu before the fishing clock starts.
                command.extend(("--give", "302" if automatic else "302,287"))
            else:
                command.append("--input-fields")
            if case == "mimic":
                command.append("--headless")
            if case in ("combat", "charge", "ridepod", "chest", "chest-key", "mimic"):
                command.extend(("--skip-events", "--invincible"))
            if case == "weapon-combat":
                env.update(DC2_AUDIO_WAV=str(args.output / "weapon-combat.wav"), DC2_AUDIO_TRACE="1")
                command.extend(("--skip-events", "--log-level", "kazarov=debug"))
            with log.open("wb") as raw:
                try:
                    result = subprocess.run(command, cwd=args.exe.parent, env=env, stdout=raw,
                                            stderr=subprocess.STDOUT, timeout=args.timeout)
                    if result.returncode:
                        errors.append(f"Mode {mode} exited with status {result.returncode}")
                except subprocess.TimeoutExpired:
                    errors.append(f"Mode {mode} timed out")
            with log.open("rb") as trace_file:
                for line in trace_file:
                    if b"illegal function call" in line or b"init place err" in line.lower():
                        errors.append(f"Mode {mode} script or placement failure: {line.decode(errors='replace').strip()}")
                        break
            if args.stats or dungeon_golf:
                sessions = list((profile / "saves/gameplay-stats").glob("*.csv"))
                if len(sessions) == 1:
                    log.with_suffix(".csv").write_bytes(sessions[0].read_bytes())
                    with sessions[0].open(newline="") as stream:
                        events = list(csv.DictReader(stream))
                    if not events or events[-1]["event"] != "session_end":
                        errors.append(f"Mode {mode} incomplete gameplay session")
                    if dungeon_golf:
                        results = [e["event"] for e in events if e["event"] in
                                   ("spheda_loss", "spheda_retry", "spheda_win", "spheda_medal")]
                        records = list((profile / "saves/spheda").glob("*.txt"))
                        if case == "spheda-retry":
                            if results != ["spheda_loss", "spheda_retry"] or records:
                                errors.append(f"Unexpected rewards or retry sequence {results}")
                        elif guided:
                            if records or results != ["spheda_win", "spheda_medal"]:
                                errors.append(f"Expected an assisted win and medal without a best, saw {results}, {records}")
                        elif len(records) != 1 or records[0].read_text().strip() != "1":
                            errors.append("Missing one-shot floor record")
                        elif results != (["spheda_win"] if case == "spheda-repeat" else ["spheda_win", "spheda_medal"]):
                            errors.append(f"Unexpected clear sequence {results}")
                    if automatic and sum(e["event"] == "fp" for e in events) != 2:
                        errors.append("Expected exactly two FP awards")
                    if case == "fishing-fast" and any(
                            int(e["fp_percent"]) != 1000 or float(e["amount"]) % 10
                            for e in events if e["event"] == "fp"):
                        errors.append("Expected 10x fishing points")
                    if case == "fishing-bite":
                        # This rod/menu input yields 47 FP with the multiplier set to 100%.
                        awards = [(e["preset"], int(e["fp_percent"]), float(e["amount"]))
                                  for e in events if e["event"] == "fp"]
                        if awards != [("Enhanced", 115, (47 * 115 + 50) // 100)]:
                            errors.append(f"Expected one Enhanced 54 FP catch, saw {awards}")
                    if case == "spheda-score" and [e["event"] for e in events if e["event"] in
                                                   ("spheda_win", "spheda_loss")] != ["spheda_win"]:
                        errors.append(f"Mode {mode} expected exactly one cup-in win")
                    if case == "weapon-combat" and [(e["item"], e["target"]) for e in events
                                                    if e["event"] == "build_up"] != [("1", "90")]:
                        errors.append("Expected one Battle Wrench to True Battle Wrench upgrade")
                else:
                    errors.append(f"Mode {mode} expected one gameplay log")
            trace = parse_trace(log)
            if args.script_trace:
                summary = script_summary(trace)
                log.with_suffix(".scripts.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf8")
                if not summary["modules"]:
                    errors.append(f"Mode {mode} missing requested script diagnostic output")
            if len(trace.get("ready", [])) != 1:
                errors.append(f"Mode {mode} did not reach its ready checkpoint")
            traces.append(trace)
    if dungeon_golf:
        prizes = [int(row[1]) for row in traces[0].get("spheda-prize", [])]
        expected = {"spheda-retry": [], "spheda-guided": [0], "spheda-best": [0], "spheda-repeat": [1]}
        if prizes != expected[case]:
            errors.append(f"Unexpected prize indices {prizes}")
        shots = traces[0].get("spheda-shot", [])
        if len(shots) != (2 if case == "spheda-retry" else 1) or any(
                int(shot[1]) != 1 or shot[1:] != shots[0][1:] for shot in shots):
            errors.append("Expected the same one-shot allowance and tee on every attempt")
        return {"errors": errors, "native60": {"shots": shots, "prize_indices": prizes}}
    metrics = check_weapon_combat(traces[0], errors) if case == "weapon-combat" else COMPARISONS[case](*traces, errors)
    if case == "fishing-easy" and metrics["result"] != "landed":
        errors.append("Easy Fishing failed to land the manual cast")
    if case == "opening" and args.strict_camera:
        if metrics["camera_mismatches"]:
            errors.append(f'{metrics["camera_mismatches"]} shared camera samples exceed 0.1 world units')
        if metrics["maximum_cut_offset_fields"] > 1 or metrics["maximum_cut_error"] > 0.1:
            errors.append("Opening cut timing or pose exceeds tolerance")
    return {"errors": errors, **metrics}


SMOKE_CASES = ("opening", "combat", "charge", "ridepod", "spheda", "chest", "chest-key", "town-walk")


def failed_cases(report):
    if not isinstance(report, dict) or not report:
        raise ValueError("Expected a nonempty timing replay report")
    failed = []
    for name, result in report.items():
        if name not in CASES or not isinstance(result, dict) or not isinstance(result.get("errors"), list):
            raise ValueError(f"Invalid timing replay entry {name}")
        if result["errors"]:
            failed.append(name)
    return failed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--case", choices=CASES, action="append")
    selection.add_argument("--smoke", action="store_true", help="Run eight core paired replays")
    selection.add_argument("--failed-from", type=Path, help="Repeat only failures from an earlier report.json")
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3, 4), default=1,
                        help="Run independent replay cases concurrently with separate profiles")
    parser.add_argument("--strict-camera", action="store_true",
                        help="Fail opening camera pose errors above 0.1 units or cuts over one tick apart")
    parser.add_argument("--script-trace", action="store_true", help="Include coroutine and native command traces")
    parser.add_argument("--stats", action="store_true", help="Keep local gameplay CSVs alongside replay logs")
    parser.add_argument("--timeout", type=float, default=120)
    args = parser.parse_args()
    args.exe, args.data, args.output = (path.resolve() for path in (args.exe, args.data, args.output))
    args.output.mkdir(parents=True, exist_ok=True)
    cases = list(SMOKE_CASES) if args.smoke else list(dict.fromkeys(args.case or CASES))
    if args.failed_from:
        if args.failed_from.resolve() == args.output / "report.json":
            parser.error("Choose a separate output directory to preserve the original report")
        try:
            cases = failed_cases(json.loads(args.failed_from.read_text(encoding="utf8")))
        except (OSError, ValueError) as exc:
            parser.error(str(exc))
        if not cases:
            print("No failing cases to repeat")
            return 0
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        report = dict(zip(cases, pool.map(lambda case: run_case(case, args), cases)))
    serialized = json.dumps(report, indent=2)
    (args.output / "report.json").write_text(serialized + "\n", encoding="utf-8")
    print(serialized)
    return int(any(result["errors"] for result in report.values()))


if __name__ == "__main__":
    raise SystemExit(main())
