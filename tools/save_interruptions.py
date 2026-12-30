"""Kill the native test writer at deterministic boundaries, then restart it in isolation."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time


def scenario(exe, data, directory, stage, auto, first=False, missing=False):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("DC2_", "KZ_", "GTEST_"))}
    for key in ("TEMP", "TMP", "APPDATA", "LOCALAPPDATA", "DC2_SAVE", "DC2_RUN_DIR"):
        folder = directory / ("temp" if key in ("TEMP", "TMP") else key)
        folder.mkdir(parents=True, exist_ok=True)
        env[key] = str(folder)
    env.update(DC2_NATIVE_60="1", DC2_DATA=str(data), KZ_RENDER_THREAD="off", DC2_TEST_WRITE_ACTION=stage)
    if auto:
        env["DC2_TEST_AUTO"] = "1"
    if first:
        env["DC2_TEST_FIRST"] = "1"
    temp = directory / "temp"
    marker = temp / "checkpoint"
    command = [str(exe), "--gtest_also_run_disabled_tests",
               "--gtest_filter=SaveSlotTest.DISABLED_InterruptedWriteWorker"]
    with (directory / "test.log").open("wb") as log:
        options = dict(env=env, cwd=exe.parent, stdout=log, stderr=subprocess.STDOUT,
                       creationflags=subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        with subprocess.Popen(command, **options) as writer:
            try:
                deadline = time.monotonic() + 35
                while not marker.exists() or marker.read_text() != stage:
                    if writer.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"Missing checkpoint {stage} in {directory}")
                    time.sleep(0.025)
            finally:
                if writer.poll() is None:
                    writer.kill()
                writer.wait(timeout=10)
        if not writer.returncode:
            raise RuntimeError("Writer exited successfully before interruption")
        profile = temp / "power-test"
        name = "autosave.json" if auto else "BESCES-51190dkcl0.json"
        primary = profile / "saves" / name
        if missing:
            # Simulate lost directory metadata only within the disposable test profile.
            primary.rename(directory / "displaced.json")
        if first or missing or stage == "published":
            env["DC2_TEST_NEW"] = "1"
        env["DC2_TEST_WRITE_ACTION"] = "restart"
        report = directory / "restart.json"
        subprocess.run(command + ["--gtest_output=json:" + str(report)], timeout=60, check=True, **options)
        result = json.loads(report.read_bytes())
        if result["tests"] != 1 or result["failures"] or result.get("errors"):
            raise RuntimeError(f"Invalid restart result in {directory}")
        if json.loads(primary.read_bytes())["header"]["unique_counter"] != 3:
            raise RuntimeError("Restart did not publish the next save")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="power-", dir=args.out.resolve()))
    print(root, flush=True)
    checks = {}
    for auto in (False, True):
        for stage, first, missing in (("protected", False, False), ("prepared", False, False),
                                      ("published", False, False), ("prepared", True, False),
                                      ("prepared", False, True)):
            name = ("auto-" if auto else "manual-") + stage
            name += "-first" if first else "-missing" if missing else ""
            try:
                scenario(args.exe.resolve(strict=True), args.data.resolve(), root / name, stage, auto, first, missing)
                checks[name] = "passed"
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
                checks[name] = str(exc)
            print(name, checks[name], flush=True)
            (root / "summary.json").write_text(json.dumps(checks, indent=2), encoding="utf8")
    return int(any(value != "passed" for value in checks.values()))


if __name__ == "__main__":
    raise SystemExit(main())
