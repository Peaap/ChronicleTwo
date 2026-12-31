"""Run the affected Windows tests from an isolated WSL2 cross-build."""
import argparse
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
STAGE = ROOT.parent / "windows-native-build" / "validation-stage"
REPORTS = STAGE / "reports"
TESTS = "game/src/tests"
ENGINE = "tools/kazarov"
WSL_ROOT = Path(r"\\wsl.localhost\Ubuntu-24.04")
HOOK = """#!/bin/sh
# ChronicleTwo local WSL validation
if [ "$1" = private ]; then
    exec python.exe -B tools/pc-build/validate.py --pre-push
fi
"""


def install_hook():
    if subprocess.run(["git", "config", "--get", "core.hooksPath"], cwd=ROOT).returncode == 0:
        raise RuntimeError("Custom hooksPath in use. Keep the existing hooks and run validate.bat directly.")
    path = ROOT / git("rev-parse", "--git-path", "hooks/pre-push")
    if path.exists() and path.read_text(encoding="utf-8") == HOOK:
        print("Validation hook already installed")
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(HOOK)
    path.chmod(0o755)
    print("Installed", path)


def write(path, text):
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8", newline="\n")


def export_tests(wsl, home, rust):
    """Called under the regular build lock. Use CMake's real labels and fixtures."""
    prefix = home + "/ct-pre"
    build = WSL_ROOT / prefix.lstrip("/") / "build"
    cmake_root = next(line.split("=", 1)[1] for line in
                      (build / "CMakeCache.txt").read_text().splitlines()
                      if line.startswith("CMAKE_ROOT:INTERNAL="))
    module = "GoogleTestAddTests.cmake"
    modules = WSL_ROOT / cmake_root.lstrip("/") / "Modules"
    write(STAGE / module, (modules / module).read_text(encoding="utf-8"))
    if (modules / "GoogleTest").is_dir():
        shutil.copytree(modules / "GoogleTest", STAGE / "GoogleTest", dirs_exist_ok=True)
    replacements = {
        prefix + "/src": ROOT.as_posix(),
        prefix + "/build": STAGE.as_posix(),
        cmake_root + "/Modules/" + module: (STAGE / module).as_posix(),
        "/usr/bin/cmake": Path(shutil.which("cmake")).as_posix(),
        "/usr/bin/python3": Path(sys.executable).as_posix(),
    }
    # Only project tests, never third-party build directories or CMake install scripts.
    files = [build / "compile_commands.json", build / "tools/dc2data/CTestTestfile.cmake"]
    files.extend((build / TESTS).glob("*.cmake"))
    for path in files:
        if path.name == "cmake_install.cmake":
            continue
        text = path.read_text(encoding="utf-8")
        for old, new in replacements.items():
            text = text.replace(old, new)
        write(STAGE / path.relative_to(build), text)
    write(STAGE / "CTestTestfile.cmake", 'subdirs("game/src/tests")\nsubdirs("tools/dc2data")\n')

    # Filter system headers on ext4 before sending the Ninja dependency graph to Windows.
    command = r"""set -eo pipefail
cd ~/ct-pre/build
ninja -t deps | awk -v root="$HOME/ct-pre/src/" '
/^[^ ]/ { test = /darkchronicle_tests.dir\// && /\(VALID\)$/; if (test) print "@"; next }
test && index($1, root) == 1 { print substr($1, length(root)+1) }'
"""
    lines = subprocess.check_output(wsl + ["bash", "-c", command], timeout=60).decode()
    graph = {}
    for block in lines.split("@\n"):
        paths = block.splitlines()
        if paths and paths[0].endswith(".cpp"):
            graph[paths[0]] = paths[1:]
    write(REPORTS / "dependencies.json", json.dumps(graph, indent=1))
    if rust:
        executables = []
        for line in (build / "validation-rust.json").read_text(encoding="utf-8").splitlines():
            item = json.loads(line)
            if item.get("profile", {}).get("test") and item.get("executable"):
                exe = WSL_ROOT / item["executable"].lstrip("/")
                if not exe.is_relative_to(build.parent / "cache/validation-rust") or exe.suffix != ".exe":
                    raise ValueError(exe)
                shutil.copy2(exe, STAGE / exe.name)
                executables.append(exe.name)
        if not executables:
            raise RuntimeError("Cargo produced no Windows test executables")
        write(REPORTS / "rust.json", json.dumps(executables))


def git(*args, repo=ROOT):
    return subprocess.check_output(["git", *args], cwd=repo, timeout=60).decode("utf-8").strip("\0\n")


def edits(repo, base):
    tracked = git("diff", "--name-only", "--no-renames", "-z", base, "--", repo=repo)
    others = git("ls-files", "-z", "--others", "--exclude-standard", repo=repo)
    return set(filter(None, (tracked + "\0" + others).split("\0")))


def changed(base):
    # Compare both checkouts to the gitlink in the chosen base, including dirty files.
    rev = git("rev-parse", "--verify", "--end-of-options", base + "^{commit}")
    paths = edits(ROOT, rev)
    link = git("ls-tree", rev, "--", ENGINE)
    if link and (ROOT / ENGINE / ".git").exists():
        old = link.split()[2]
        try:
            sub = edits(ROOT / ENGINE, old)
        except subprocess.CalledProcessError:
            paths.add(ENGINE)
        else:
            paths.update(f"{ENGINE}/{name}" for name in sub)
    return paths


def push_base(lines):
    for line in lines:
        _, commit, ref, previous = line.split()
        if ref == "refs/heads/windows-native" and commit.strip("0"):
            if commit != git("rev-parse", "HEAD") or changed("HEAD"):
                raise RuntimeError("Push the checked-out commit from a clean tree so validation tests the exact changes.")
            return previous if previous.strip("0") else ""
    return None


# Implementation files rarely appear in a test's include graph. Pin the adjacent
# behavioral coverage by test translation unit. Multiple matching rules are additive.
RULES = {
    r"camera|cameracontrol": "camera_ first_person_walk town_eye_mouse action_input",
    r"^input/|^platform/input_startup": "action_input platform_pad input_startup gamepad_ camera_ menu_input",
    r"^ui/|^object/menu/|^menu_|^item_icon": "menu_ game_menu_layout native_menu invent_ weapon_build_up_plan pc_options",
    r"^options/|^platform/config\.": "platform_config pc_options menu_input action_input player_profile",
    r"^platform/(georamod_review|native_plugins|pack_manager|datapacks)\.": "datapacks native_game asset_catalog player_profile save_slots",
    r"^object/dun/(actionchara|combat|monster|battle)": "native_game native_dungeon monster_ collision_ projectile_ timing_sites",
    r"^audio/|^platform/home_music\.": "audio_ scene_audio sound ezbgm ezmidi pc_options_audio",
    r"^object/dun/(dng_hud|minimap_layout)": "dng_ native_dungeon game_menu_layout",
    r"^object/menu/weapon_build_up": "weapon_build_up_plan upgrade_tracking repair_native",
}


def docs_only(paths):
    return bool(paths) and all(p in {"README.md", "CHANGELOG.md"} or
                               (p.startswith(("docs/", ".github/ISSUE_TEMPLATE/")) and p.endswith(".md"))
                               for p in paths)


def affected(paths, graph, test_files):
    """Return test translation units, or None to run every non-GPU case."""
    selected = set()
    if not graph or not test_files.issubset(graph):
        return None, "missing test dependencies"
    for path in sorted(paths):
        if docs_only([path]):
            continue
        if path in test_files:
            selected.add(path)
            continue
        if not path.startswith("game/src/") or path.startswith(TESTS + "/"):
            return None, path
        local = path.removeprefix("game/src/")
        if re.search(r"save|profile|memcard|userdata|gameplay_services|mainloop", local):
            return None, path
        matches = [names for rule, names in RULES.items() if re.search(rule, local)]
        if not matches or PurePosixPath(local).suffix not in {".cpp", ".hpp", ".h"}:
            return None, path
        for names in matches:
            units = {t for t in test_files if t.startswith(TESTS + "/")
                     and PurePosixPath(t).stem.startswith(tuple(names.split()))}
            if not units:
                return None, "unmatched rule for " + path
            selected.update(units)
        candidates = {str(PurePosixPath(path).with_suffix(ext)) for ext in (".hpp", ".h")}
        selected.update(unit for unit, deps in graph.items() if candidates.intersection(deps))
    return (selected, "affected") if selected else (None, "no matching test files")


def isolated_env():
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "GTEST_"))}
    # Setting DC2_DATA opts into tests requiring a complete retail extraction.
    env.update(DC2_SAVE=str(REPORTS / "profile/saves"), LOCALAPPDATA=str(REPORTS / "appdata"),
               DC2_GAME_SRC=str(ROOT / "game/src"))
    return env


def catalog():
    discovery = REPORTS / "discovery.json"
    discovery.unlink(missing_ok=True)
    env = isolated_env()
    subprocess.run([STAGE / "darkchronicle_tests.exe", "--gtest_list_tests",
                    f"--gtest_output=json:{discovery}"], cwd=STAGE, env=env,
                   stdout=subprocess.DEVNULL, check=True, timeout=60)
    suites = json.loads(discovery.read_text(encoding="utf-8"))["testsuites"]
    files = {suite["name"] + "." + case["name"]: case["file"].replace("\\", "/").split("/ct-pre/src/")[-1]
             for suite in suites for case in suite["testsuite"]}
    raw = subprocess.check_output(["ctest", "--show-only=json-v1", "-LE", "gpu"],
                                  cwd=STAGE, env=env, timeout=180)
    tests = json.loads(raw)["tests"]
    if not files or not tests:
        raise RuntimeError("Empty Windows test discovery")
    return files, tests


def select(paths, full):
    files, tests = catalog()
    graph = json.loads((REPORTS / "dependencies.json").read_text())
    units, reason = (None, "requested") if full else affected(paths, graph, set(files.values()))
    selected = []
    if units:
        for test in tests:
            for flag in test.get("command", []):
                if flag.startswith("--gtest_filter="):
                    name = flag.split("=", 1)[1]
                    if name not in files:
                        return tests, "all (catalog mismatch)"
                    if files[name] in units:
                        selected.append(test)
    if not selected:
        return tests, f"all ({reason})"
    return selected, f"affected ({len(units)} test files)"


def execute(paths, args):
    if not args.full and docs_only(paths):
        print("Documentation only. No native changes.")
        return 0
    rust = args.full or any(p == ENGINE or p.startswith((ENGINE + "/", "tools/dc2data/", "game/gameplay/"))
                            or p in {"tools/pc-build/ct-wsl.sh", "tools/pc-build/validate.py"}
                            for p in paths)
    if not args.plan:
        subprocess.run([sys.executable, Path(__file__).with_name("build_ct_wsl.py"),
                        "--validation", "--jobs", str(args.jobs), "--target", "darkchronicle",
                        "--target", "darkchronicle_tests", "--target", "dc2data_bridge_test",
                        *(["--target", "dc2data", "--rust-tests"] if rust else [])],
                       cwd=ROOT, check=True)
    if not (REPORTS / "dependencies.json").exists():
        raise RuntimeError("Build the validation stage with validate.bat before previewing a plan")
    tests, reason = select(paths, args.full)
    names = [test["name"] for test in tests]
    listing = REPORTS / ("preview.txt" if args.plan else "selected.txt")
    listing.write_text("".join(name + "\n" for name in names), encoding="utf-8")
    print(f"Selected {len(names)} non-GPU tests: {reason}. See {listing}", flush=True)
    if rust:
        print("Including Kazarov Rust publisher tests.")
    if args.plan:
        print("Preview from last build only. No tests executed.")
        return 0
    if rust:
        for exe in json.loads((REPORTS / "rust.json").read_text()):
            subprocess.run([STAGE / exe, "--quiet"], cwd=STAGE, env=isolated_env(),
                           check=True, timeout=600)
    result = REPORTS / "tests.xml"
    result.unlink(missing_ok=True)
    command = ["ctest", "-LE", "gpu", "--no-tests=error", "-j", str(args.parallel),
               "--tests-from-file", str(listing), "--output-on-failure", "--output-junit", str(result)]
    log = REPORTS / "ctest.log"
    with log.open("w", encoding="utf-8") as stream:
        with subprocess.Popen(command, cwd=STAGE, env=isolated_env(), stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, errors="replace") as proc:
            for line in proc.stdout:
                stream.write(line)
                stream.flush()
                if (("***" in line and "Skipped" not in line) or "tests passed" in line or "Total Test time" in line or
                        re.search(r"\b\d*00/\d+ Test", line)):
                    print(re.sub(r"\.{4,}", "", line.rstrip()), flush=True)
    if proc.returncode:
        print("See", log, file=sys.stderr)
        return proc.returncode
    cases = ET.parse(result).findall("testcase")
    passed = sum(case.get("status") == "run" for case in cases)
    if not passed or len(cases) != len(names):
        raise RuntimeError(f"Incomplete CTest run: {len(cases)}/{len(names)} entries, {passed} ran")
    print(f"{passed} passed, {len(cases)-passed} skipped or disabled. See {result}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install-hook", action="store_true", help="install the local private/windows-native pre-push check")
    parser.add_argument("--base", help="compare the working tree against this Git ref")
    parser.add_argument("--full", action="store_true", help="all local non-GPU CTest cases")
    parser.add_argument("--plan", action="store_true", help="preview against the existing test stage")
    parser.add_argument("--pre-push", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--jobs", type=int, default=8, choices=range(1, 33))
    parser.add_argument("--parallel", type=int, default=4, choices=range(1, 17))
    args = parser.parse_args()
    if args.install_hook:
        install_hook()
        return 0
    start = time.perf_counter()
    if args.pre_push:
        # Git exports repository-local variables to hooks. Do not redirect
        # git -C tools/kazarov (or the mirror sync) back into the parent repo.
        for name in git("rev-parse", "--local-env-vars").splitlines():
            os.environ.pop(name, None)
        args.base = push_base(sys.stdin)
        if args.base is None:
            return 0
        args.full = not args.base
    paths = set() if args.full else changed(args.base or "HEAD")
    if not args.full and not args.base and not paths:
        paths = changed("HEAD^")
    print("Changed paths:", len(paths), *sorted(paths)[:10], flush=True)
    REPORTS.mkdir(parents=True, exist_ok=True)
    import msvcrt
    with (REPORTS / "validation.lock").open("a+b") as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        code = execute(paths, args)
    print(f"Local validation took {time.perf_counter()-start:.1f}s")
    return code


if __name__ == "__main__":
    sys.exit(main())
