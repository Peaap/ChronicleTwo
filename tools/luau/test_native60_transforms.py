"""Check world-space dungeon targets and gate timing using real Luau modules."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import time

LUA = Path(__file__).resolve().parents[2] / "game/src/luau"


def probes():
    modules = ["lib/vm", "lib/event/dungeon_system_scripts_minigame", "lib/event/rainbow_butterfly_wood",
               "lib/event/moon_flower_palace", "lib/event/mount_gundor"]
    chunks = [HOST]
    for module in modules:
        chunks.extend([f'libs["@{module}"] = (function()', (LUA / (module + ".luau")).read_text(encoding="utf-8-sig"), "end)()"])
    return "\n".join([*chunks, CASES])


HOST = """
local dt, poses, hits, last_pitch = 1, 0, 0, 0
local cmath = {sinf = math.sin, cosf = math.cos}
local vmhost = {skipping = function() return false end, step_fraction = function() return dt end}
local libs = {
    ["@lib/event/object"] = {get_trigger_placement = function() return 0, 0, 0, 0 end},
    ["@lib/event/wait"] = {frames = function() end, background_load = function() end},
}
local function require(k) return assert(libs[k], k) end
local event = setmetatable({
    get_triggered_event_data_5 = function(field)
        assert(field == 8)
        return 1280, 12, -3520, math.pi/2
    end,
    get_triggered_event_data_2 = function(field) return if field == 11 then 0 else 1 end,
    set_follow_camera_target = function(x, y, z) coroutine.yield(x, y, z) end,
    move_object_sequence = function(id, x, y, z)
        if id == 10 then coroutine.yield(x, y, z) end
    end,
    set_object_sequence_rotation = function(id, pitch)
        poses += 1
        last_pitch = pitch
    end,
    play_sound_effect = function(bank, id) if id == 5 then hits += 1 end end,
}, {__index = function() return function() end end})
"""

CASES = """
local wood = require("@lib/event/rainbow_butterfly_wood")
local palace = require("@lib/event/moon_flower_palace")
local gundor = require("@lib/event/mount_gundor")
local function check(fn, arg, expected_x, expected_y)
    local ok, x, y, z = coroutine.resume(coroutine.create(fn), arg)
    assert(ok, tostring(x))
    assert(x == expected_x and y == expected_y and z == -3520, "Wrong world-space target")
end
for _, step in {1, 0.5} do
    dt = step
    check(wood.clear_spider_web, nil, 1280, 52)
    check(wood.cut_spider_web_with_key, nil, 1280, 52)
    check(gundor.play_door_opening, 0, 1280, 52)
    check(gundor.play_door_opening, 1, 1280, 52)
    check(palace.unlock_door_with_key, nil, 1280, 52)
    check(palace.exit_through_door, 0, 1310, 12)

    -- Ignore asynchronous loads and fixed holds. Count only the gate and camera commands.
    local gate = coroutine.create(wood.topple_gate_with_key)
    poses, hits, last_pitch = 0, 0, 0
    local elapsed = 0
    while coroutine.status(gate) ~= "dead" do
        local ok, result = coroutine.resume(gate)
        assert(ok, tostring(result))
        if coroutine.status(gate) ~= "dead" then
            elapsed += if result == "dc2-next-simulation-field" then dt else 1
            assert(elapsed <= 138, "Gate overran the authored sequence")
        end
    end
    assert(elapsed == 138 and poses == 107 / dt + 6 and hits == 1, "Gate cadence or cues changed")
    assert(math.abs(last_pitch + 1.571784735) < 0.000001, "Gate bounced to a different angle")
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    args = parser.parse_args()
    start = time.perf_counter()
    command = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    line = 'assert(loadstring(' + json.dumps(probes(), ensure_ascii=False) + '))();print("TRANSFORMS_OK")\n'
    proc = subprocess.run(command, input=line.encode(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
    if proc.returncode or proc.stdout.strip() != b"TRANSFORMS_OK":
        raise SystemExit(proc.stdout.decode(errors="replace") or "Transform probe failed")
    print(f"Transform and gate probes passed in {time.perf_counter() - start:.3f}s")


if __name__ == "__main__":
    main()
