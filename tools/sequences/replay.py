"""Compare native 60 Hz script/camera traces and final frames with a separate reference build."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from timing_replay import CASES


def capture(exe, data, case, directory):
    jump, frames, schedule = CASES[case]
    directory.mkdir(parents=True, exist_ok=False)
    script = directory / "schedule.input"
    script.write_text(schedule or "0\n", encoding="ascii")
    frame = directory / "frame.png"
    log = directory / "trace.log"
    with TemporaryDirectory(dir=directory) as profile:
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("DC2_", "KZ_"))}
        env.update(DC2_NATIVE_60="1", DC2_SCRIPT_TRACE="1", DC2_TIMING_REPLAY=case,
                   DC2_CATALOG_OFFLINE="1", DC2_NATIVE_HOME="0", SDL_AUDIO_DRIVER="dummy",
                   LOCALAPPDATA=profile, APPDATA=profile, TEMP=profile, TMP=profile)
        cmd = [exe, "--offscreen", "--headless", "--fast-load", "--window", "640x360",
               "--jump", jump, "--frames", str(frames), "--input-fields", "--input", script,
               "--seed", "1234", "--run-dir", profile, "--save", Path(profile) / "saves",
               "--data", data, "--screenshot", frame]
        if case in {"combat", "charge", "ridepod", "chest", "chest-key", "mimic"}:
            cmd += ["--skip-events", "--invincible"]
        with log.open("wb") as f:
            subprocess.run(cmd, cwd=exe.parent, env=env, stdout=f, stderr=subprocess.STDOUT,
                           timeout=180, check=True)
    lines = log.read_bytes().splitlines()
    trace = [s for s in lines if s.startswith(b"timing ")]
    if not any(s.startswith(b"timing call ") for s in trace):
        raise RuntimeError(f"No native calls recorded in {log}")
    return trace, hashlib.sha256(frame.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for param in ("reference", "candidate", "data", "results"):
        parser.add_argument(param, type=Path)
    parser.add_argument("cases", nargs="*", default=["opening", "town-walk", "combat", "charge", "chest"])
    args = parser.parse_args()
    report = {}
    failed = False
    for case in args.cases:
        if case not in CASES:
            parser.error(f"Unknown case {case}")
        (a, image_a), (b, image_b) = [capture(getattr(args, build).resolve(), args.data.resolve(), case,
                                               args.results.resolve() / case / build)
                                     for build in ("reference", "candidate")]
        first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        report[case] = dict(lines=[len(a), len(b)], common_prefix=first, trace_equal=a == b,
                            frame_equal=image_a == image_b, frames=[image_a, image_b])
        print(case, len(a), len(b), "trace", a == b, "frame", image_a == image_b, flush=True)
        failed |= a != b or image_a != image_b
        (args.results / "comparison.json").write_text(json.dumps(report, indent=2))
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
