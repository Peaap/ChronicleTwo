"""Real Windows swapchain and automatic repair restart, isolated on a private desktop.

Requires pywin32 and psutil. Supply the unpacked candidate, its signed local
component feed and a converted data archive. Retains the disposable run for inspection.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import uuid

import psutil
import win32con
import win32event
import win32gui
import win32process
import win32service


def wait_for(check, what, timeout=60):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        found = check()
        if found:
            return found
        time.sleep(.2)
    raise TimeoutError(what)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("client", "feed", "data", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    run = Path(tempfile.mkdtemp(prefix="restart-", dir=args.out.resolve()))
    print(run, flush=True)
    root = run / "client"
    shutil.copytree(args.client, root)
    launcher = root / "DarkChronicle.Launcher.exe"
    game = root / "Game" / "darkchronicle-raster.exe"
    profile = run / "chronicletwo" / "playtest"
    (profile / "saves").mkdir(parents=True)
    (profile / "config.json").write_text('{"video":{"width":-1,"height":0,"render_height":-720}}')
    (profile / "launcher.json").write_text('{"language":1,"discord_enabled":false}')
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    env.update(LOCALAPPDATA=str(run), APPDATA=str(run), TMP=str(run), TEMP=str(run),
               DC2_DATA=str(args.data.resolve()), DC2_SAVE=str(profile / "saves"),
               DC2_UPDATE_SOURCE=str(args.feed.resolve()), SDL_AUDIO_DRIVER="dummy",
               SDL_JOYSTICK_HIDAPI="0")
    token = uuid.uuid4().hex
    work = root / (".ct-update-" + token)
    work.mkdir()
    guide = root / "START HERE.txt"
    original = guide.read_bytes()
    guide.write_bytes(b"damaged copy")

    def prepare(action, arg, expected):
        subprocess.run([launcher, action, token, arg], cwd=root, env=env, timeout=120, check=True)
        result = json.loads((work / "status.json").read_bytes())
        if result["phase"] != expected:
            raise RuntimeError(result)
        return result

    offer = prepare("--check", "Playtest", "offer")
    ready = prepare("--download", offer["digest"], "ready")
    helper = work / "apply.exe"
    shutil.copy2(launcher, helper)
    name = "CT" + token
    desktop = win32service.CreateDesktop(name, 0, 0x1ff, None)

    def start(exe, *argv):
        info = win32process.STARTUPINFO()
        info.lpDesktop = name
        return win32process.CreateProcess(str(exe), subprocess.list2cmdline([str(exe), *argv]),
                                          None, None, False, win32con.CREATE_NO_WINDOW,
                                          env, str(exe.parent), info)[0]

    def clients():
        for proc in psutil.process_iter(["exe"]):
            if proc.info["exe"] and Path(proc.info["exe"]) == game:
                yield proc

    def opened(phase):
        active = next(clients(), None)
        if not active:
            return
        for report in root.glob(".ct-update-*/status.json"):
            if report.parent == work or json.loads(report.read_bytes())["phase"] != phase:
                continue
            for hwnd in desktop.EnumDesktopWindows():
                if (win32process.GetWindowThreadProcessId(hwnd)[1] == active.pid
                        and win32gui.IsWindowVisible(hwnd) and win32gui.GetClassName(hwnd) == "SDL_app"):
                    print(phase, active.pid, win32gui.GetWindowText(hwnd), flush=True)
                    return active, hwnd

    def close(proc, hwnd):
        if proc.is_running() and win32process.GetWindowThreadProcessId(hwnd)[1] == proc.pid:
            win32gui.PostMessage(hwnd, win32con.WM_CLOSE, 0, 0)
        if proc.wait(45) != 0:
            raise RuntimeError("Game exit failed")

    installer = None
    try:
        start(launcher)
        before, window = wait_for(lambda: opened("offer"), "Initial Home")
        installer = start(helper, "--install", str(before.pid), ready["digest"], ready["installed"])
        wait_for((work / "waiting").exists, "Helper acknowledgement")
        close(before, window)
        if win32event.WaitForSingleObject(installer, 90000) or win32process.GetExitCodeProcess(installer):
            raise RuntimeError("Installation failed")
        after, window = wait_for(lambda: opened("current"), "Restarted Home")
        close(after, window)
        if before.pid == after.pid or guide.read_bytes() != original or (root / ".ct-installing").exists():
            raise RuntimeError("Incomplete repair")
        print("PASS windowed startup, clean handoff, repair and automatic restart")
    finally:
        for proc in clients():
            proc.terminate()
        if installer and win32event.WaitForSingleObject(installer, 5000):
            win32process.TerminateProcess(installer, 1)
        desktop.CloseDesktop()


if __name__ == "__main__":
    main()
