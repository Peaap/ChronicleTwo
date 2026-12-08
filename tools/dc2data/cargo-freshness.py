"""Skip Cargo's freshness process for Corrosion's locked Windows library build."""

import hashlib
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path


def option(args, name):
    for index, argument in enumerate(args):
        if argument.startswith(name + "="):
            return argument.split("=", 1)[1]
        if argument == name and index + 1 < len(args):
            return args[index + 1]
    return None


def dependency_paths(depfile):
    # Cargo emits a Make-style rule and escapes spaces while retaining Windows backslashes.
    first = depfile.read_text(encoding="utf-8").splitlines()[0]
    _, separator, inputs = first.partition(": ")
    if not separator or not inputs:
        raise ValueError("missing Cargo dependency rule")
    return {Path(item.replace(r"\ ", " ")) for item in re.findall(r"(?:\\ |[^ \t])+", inputs)}


def fingerprint(command, manifest):
    env = {key: value for key, value in os.environ.items()
           if key.upper().startswith(("CARGO", "RUST", "KAZAROV_", "CC", "CXX", "AR", "CFLAGS", "PATH",
                                      "LIB", "INCLUDE", "PKG_CONFIG", "DEP_", "HOST_", "TARGET_"))}
    # Repeated calls to the PowerShell build script prepend the same tool paths.
    if "PATH" in env:
        env["PATH"] = os.pathsep.join(dict.fromkeys(env["PATH"].split(os.pathsep)))
    config_roots = [directory / ".cargo" for directory in (manifest.parent, *manifest.parent.parents)]
    if cargo_home := os.environ.get("CARGO_HOME"):
        config_roots.append(Path(cargo_home))
    configs = [directory / name for directory in config_roots for name in ("config", "config.toml")]
    configs.extend(directory / name for directory in (manifest.parent, *manifest.parent.parents)
                   for name in ("rust-toolchain", "rust-toolchain.toml"))
    config_contents = {str(path): path.read_bytes().hex() for path in configs if path.is_file()}
    return hashlib.sha256(json.dumps([command, env, config_contents], sort_keys=True).encode()).hexdigest()


def latest_input(depfile, manifest, cargo, target_dir, outputs):
    inputs = dependency_paths(depfile)
    inputs.update((manifest, manifest.with_name("Cargo.lock"), manifest.with_name("build.rs"), cargo, Path(__file__)))
    for key in ("CARGO_BUILD_RUSTC", "KAZAROV_FFMPEG"):
        if path := os.environ.get(key):
            inputs.add(Path(path))

    for key, value in os.environ.items():
        if key.upper().startswith(("CC_", "CXX_", "AR_", "CARGO_TARGET_")):
            path = Path(value)
            if path.is_absolute() and path.is_file():
                inputs.add(path)
    # On Windows scandir supplies timestamps from the directory listing. Reuse
    # them instead of making thousands of additional calls for gameplay files.
    scanned = {}
    directories = [os.environ[key] for key in ("KAZAROV_GAMEPLAY_ROOT", "KAZAROV_FFMPEG_INCLUDE", "KAZAROV_FFMPEG_LIB")
                   if os.environ.get(key)]
    for directory in directories:
        scanned[os.path.normcase(directory)] = os.stat(directory).st_mtime_ns
    while directories:
        with os.scandir(directories.pop()) as entries:
            for entry in entries:
                scanned[os.path.normcase(entry.path)] = entry.stat().st_mtime_ns
                if entry.is_dir(follow_symlinks=False):
                    directories.append(entry.path)

    latest = max(scanned.values(), default=0)
    for path in inputs:
        modified = scanned.get(os.path.normcase(path))
        if modified is None:
            modified = path.stat().st_mtime_ns
        if path not in outputs and not path.is_relative_to(target_dir):
            latest = max(latest, modified)
    return latest


def output_state(outputs):
    return {str(path): path.stat().st_mtime_ns for path in outputs}


def main(command):
    args = command[1:]
    manifest_arg = option(args, "--manifest-path")
    target = option(args, "--target")
    target_arg = option(args, "--target-dir")
    if (not args or args[0] != "rustc" or option(args, "--package") != "kazarov_core"
            or not (manifest_arg and target and target_arg) or "--locked" not in args
            or option(args, "--profile")):
        return subprocess.call(command)

    manifest = Path(manifest_arg)
    target_dir = Path(target_arg)
    profile = "release" if "--release" in args else "debug"
    directory = target_dir / target / profile
    depfile = directory / "libkazarov_core.d"
    stamp = directory / ".ct-cargo-freshness.json"
    outputs = {directory / "libkazarov_core.a", directory / "libkazarov_core.rlib", depfile}
    if archive := os.environ.get("KAZAROV_GAMEPLAY_ARCHIVE"):
        outputs.add(Path(archive))
    try:
        key = fingerprint(command, manifest)
    except OSError:
        return subprocess.call(command)
    try:
        receipt = json.loads(stamp.read_text(encoding="utf-8"))
        if (receipt["key"] == key and receipt["outputs"] == output_state(outputs)
                and latest_input(depfile, manifest, Path(command[0]), target_dir, outputs) <= receipt["started"]):
            print("ChronicleTwo: Cargo inputs unchanged", flush=True)
            return 0
    except (OSError, ValueError, IndexError, KeyError, TypeError):
        pass

    stamp.unlink(missing_ok=True)
    started = time.time_ns()
    status = subprocess.call(command)
    if not status and all(path.is_file() for path in outputs):
        stamp.write_text(json.dumps({"key": key, "started": started, "outputs": output_state(outputs)}), encoding="utf-8")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
