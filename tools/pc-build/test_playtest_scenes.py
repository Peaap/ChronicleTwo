"""Offscreen scene checks. All fixtures use new profiles outside the normal save tree."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

INPUT = Path(__file__).resolve().parents[1] / "input"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--essentials", action="store_true", help="Enable all bundled QoL packages in isolated profiles")
    args = parser.parse_args()
    packages = sorted(path.name for path in (INPUT.parents[1] / "game/official-mods").glob("qol-*"))
    if args.essentials and len(packages) != 12:
        parser.error("Expected twelve bundled QoL packages")
    exe = args.exe.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="scenes-", dir=args.output.resolve()))
    print(root, flush=True)
    report = {}

    def check(name, frames, jump=None, tape=None, **settings):
        profile = root / name
        if args.essentials:
            profile.mkdir()
            (profile / "balance.json").write_text(json.dumps({
                "preset": "Enhanced", "disabled_packages": {"Enhanced": dict.fromkeys(packages, False)}
            }), encoding="utf-8")
            if not jump:
                settings["DC2_PLAYTEST_USE_BALANCE"] = "1"
        settings["DC2_TRACE_BALANCE"] = "1"
        capture = root / (name + ".png")
        cmd = [exe, "--run-dir", profile, "--data", args.data.resolve(),
               "--seed", str(args.seed), "--frames", str(frames), "--screenshot", capture]
        if jump:
            cmd += ["--offscreen", "--window", "960x540" if jump == "town:10" else "640x480",
                    "--jump", jump, "--fast-load"]
        else:
            cmd += ["--ai-playtest", "--timescale=4.0", "--no-present"]
        if tape:
            cmd += ["--input", tape]
        errors = []
        try:
            env = {k: v for k, v in os.environ.items() if not k.upper().startswith("DC2_")}
            result = subprocess.run(cmd, cwd=exe.parent, env=dict(env, **settings),
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=240)
            output = result.stdout
            count = len(packages) if args.essentials else 0
            if f"GeoraMod: {count} QoL modules active".encode() not in output:
                errors.append(f"expected {count} active QoL modules")
            if result.returncode:
                errors.append(f"exit {result.returncode}")
        except subprocess.TimeoutExpired as exc:
            output = exc.stdout or b""
            errors.append("timeout")
        (root / (name + ".log")).write_bytes(output)
        if not capture.is_file():
            errors.append("missing capture")
        for line in output.decode(errors="replace").splitlines():
            if "illegal function call" in line or "init place err" in line.lower():
                errors.append(line)
        if name.startswith("gate"):
            states = [line for line in output.splitlines() if line.startswith(b"gate previous=")]
            expected = b"gate previous=82 map=2 event=100 control=1 fade=0 alpha=0.00"
            if states[-2:] != [expected, expected]:
                errors.append("Veniccio arrival did not settle with control and clear fade")
        if name == "placements":
            if b"QoL undo part 1" not in output or b"QoL redo part 1" not in output:
                errors.append("straw house undo and redo not confirmed")
        if name == "organizer":
            marks = list(profile.rglob("qol-items.txt"))
            if len(marks) != 1 or "1 3" not in marks[0].read_text().splitlines():
                errors.append("favorite and lock not saved on Battle Wrench")
        if name == "route":
            pins = list(profile.rglob("weapon-plan-1.txt"))
            if len(pins) != 1 or pins[0].read_text().split() != ["1", "2", "3", "4"]:
                errors.append("expected Battle Wrench route not pinned")
        if not jump:
            reports = list(profile.glob("playtests/*/run.json"))
            run = json.loads(reports[0].read_bytes()) if len(reports) == 1 else {}
            if run.get("status") != "completed":
                errors.append("playtest did not complete cleanly")
            if name == "combat":
                progress = run.get("progress", {})
                if not progress.get("floor_entries") or not progress.get("monster_defeats"):
                    errors.append("no confirmed dungeon combat")
        report[name] = errors
        (root / "report.json").write_text(json.dumps(report, indent=2))
        print(name, errors or "PASS", flush=True)

    gate = root / "gate.input"
    gate.write_text("500 cross\n506\n", encoding="ascii")
    check("gate", 1400, "town:82", gate, DC2_TRACE_GATE="1")
    skip = root / "gate-skip.input"
    skip.write_text("500 cross\n506\n615 start\n621\n665 triangle\n671\n", encoding="ascii")
    check("gate-skip", 1600, "town:82", skip, DC2_TRACE_GATE="1")
    for area in range(5):
        check(f"geo{area}", 480, f"georama:{area}")
    check("continue", 4250, tape=INPUT / "title-load-empty.input")
    check("sale", 1530, "town:10", INPUT / "area-town-bulk-sale.input")
    check("craft", 1650, "town:10", INPUT / "area-town-batch-crafting.input", DC2_TIMING_REPLAY="batch-crafting")
    if args.essentials:
        def extend(source, cutoff, tail):
            prefix = []
            for line in (INPUT / (source + ".input")).read_text().splitlines():
                if line.strip() and not line.startswith("#") and int(line.split()[0]) < cutoff:
                    prefix.append(line)
            path = root / (source + ".input")
            path.write_text("\n".join(prefix) + "\n" + tail, encoding="ascii")
            return path

        check("organizer", 710, "town:10", extend("inventory-browser", 650,
              "650 r3\n653\n680 r2 r3\n683\n"))
        check("photos", 860, "town:10", extend("area-town-invent", 800, "800 r3\n804\n"))
        check("placements", 800, "georama:0", extend("perf-georama-place", 640,
              "640\n680 circle\n684\n730 r3\n734\n"))
        close = lambda a, b: "".join(f"{n} circle\n{n+5}\n" for n in range(a, b, 100))
        check("route", 2300, "town:10", extend("weapon-build-up-plan", 1200,
              "1200 cross\n1206\n1300 cross\n1306\n" + close(1400, 2100)))
        check("shopping", 1590, "town:10", extend("area-town-batch-crafting", 940,
              "940 r3\n944\n" + close(1000, 1500)), DC2_TIMING_REPLAY="batch-crafting")
    check("combat", 14401)
    return int(any(report.values()))


if __name__ == "__main__":
    raise SystemExit(main())
