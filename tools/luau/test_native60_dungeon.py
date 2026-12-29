"""Check dungeon motion and input in one Luau process without loading a save."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time

LUA = Path(__file__).resolve().parents[2] / "game/src/luau"


def read(name):
    return (LUA / (name + ".luau")).read_text(encoding="utf-8-sig")


def probes():
    # Load the real VM, helpers and private d05 gauge. The host events are stubs.
    dungeon = read("dungeon/sys_script/d05")
    start = dungeon.index("local function run_power_gauge(")
    end = dungeon.index("\nend\n", start) + 4
    return "\n".join([
        HOST,
        "local vm = (function()", read("lib/vm"), "end)()",
        'libs["@lib/vm"] = vm',
        "local M = (function()", read("lib/event/dungeon_system_scripts_minigame"), "end)()",
        "M.draw_shot_guide = function() end",
        dungeon[start:end],
        CASES,
    ])


HOST = """
local dt, tick, yaw, sounds, hints, button = 1, 0, 0, 0, 0, 0
local poses, brightness = {}, {}
local hidden, skipped, skip_at = 0, 0, math.huge
local vmhost = {
    skipping = function() return tick >= skip_at end,
    step_fraction = function() return dt end,
}
local function pressed(mask)
    return if tick >= button and mask == 32 then 32 else 0
end
local wait = {
    get_button_state = function() return if tick >= button then 1 else 0 end,
    is_button_pressed = pressed,
}
local libs = {
    ["@lib/event/wait"] = wait,
    ["@lib/event/dungeon_system_scripts"] = {get_pressed_buttons = function(mask) return pressed(mask) end},
    ["@lib/event/visual_effect"] = {
        hide_all_sprites = function() hidden += 1 end,
        hide_all_sprites_skipping = function() skipped += 1 end,
    },
    ["@lib/event/map"] = {check_arc_clearance = function() return 1 end},
    ["@lib/event/minigame"] = {sphida_camera_speed = function(speed) return speed end},
}
local function require(k) return assert(libs[k], k) end
local event = setmetatable({
    get_character_rotation = function() return 0, yaw, 0 end,
    set_character_rotation = function(id, x, y, z)
        yaw = y
        table.insert(poses, y)
    end,
    get_analog_sticks_2 = function() return 1, 1 end,
    wrap_angle = function(a) return vector.create((a+math.pi)%(2*math.pi)-math.pi, 0, 0).x end,
    play_sound_effect = function() sounds += 1 end,
    set_dungeon_brightness_rate = function(rate) table.insert(brightness, rate) end,
    set_object_sequence_rotation = function(id, pitch) table.insert(poses, pitch) end,
}, {__index = function() return function() end end})
"""


CASES = """
local function run(fn)
    tick, yaw, sounds, hints, hidden, skipped = 0, 0, 0, 0, 0, 0
    poses, brightness = {}, {}
    local co = coroutine.create(fn)
    while tick < 2000 do
        local ok, a, b, c = coroutine.resume(co)
        assert(ok, tostring(a))
        if coroutine.status(co) == "dead" then return a, b, c end
        assert(a == "dc2-next-simulation-field", "Unexpected authored wait")
        tick += 1
    end
    error("Script did not complete")
end

local function hint() hints += 1 end
local function spin()
    local speed = vm.f32(0.6)
    local a = M.spin_until_stop(0, speed, 2, hint, 7, true)
    for j = 1, 45 do
        a = M.spin_coin_frame(a, speed, 9)
        if speed > vm.f32(0.08) then speed = vm.f32(speed * vm.f32(0.9)) end
    end
    return a
end
for _, stop in {30, 51, 100, 300, 301, 600} do
    dt, button = 1, stop
    local angle = run(spin)
    local n, authored = tick, poses
    assert(n == math.min(stop, 301) + 46)
    for phase = 0, 1 do
        dt, button = 0.5, stop * 2 + phase
        assert(angle == run(spin), "Coin landing angle changed")
        assert(n * 2 == tick and sounds == 2 and hints == 1 and #poses == tick)
        for i, v in authored do assert(poses[i * 2] == v, "Unexpected coin rotation") end
    end
end
button = 700
run(function() return M.spin_until_stop(0, 0.6, 2, hint, 6, false) end)
assert(hints == 1 and sounds == 1 and tick == 702, "D05 timed out or restarted audio")

for _, sign in {-1, 1} do
    dt = 1
    run(function() M.circle_brightness(sign, 13) end)
    local old = brightness
    dt = 0.5
    run(function() M.circle_brightness(sign, 13) end)
    assert(tick == 60 and #brightness == 60)
    for i, v in old do assert(brightness[i * 2 - 1] == v) end
    assert(brightness[60] == old[30])
    local function gate() M.tip_gate(sign, 0, 6, if sign < 0 then 1 else nil) end
    dt = 1
    run(gate)
    local p = poses
    assert(tick == 107 and #p == 113)
    dt = 0.5
    run(gate)
    assert(tick == 214 and #poses == 220 and poses[#poses] == p[#p])
    assert(math.abs(poses[#poses] - sign * 1.5717847347259521) < 1e-6)
    assert(sounds == (if sign < 0 then 1 else 0))
end

local custom = {min_pitch = 1, max_pitch = 15, check_clearance = function() return 1 end}
for _, rule in {false, true} do
    for _, step in {1, 0.5} do
        dt, button = step, 24 / step - 1
        local flag, angle, pitch = run(function()
            return M.run_aim_phase(0, 8, 1, if rule then custom else nil)
        end)
        assert(angle == -0.75 and pitch == (if rule then 15 else 30) and flag == 0)
        assert(tick == button + 1 / step, "Aim settle duration changed")
    end
end
button = 1
for stop = 1, 3 do
    skip_at = stop
    run(function()
        local ok, result = pcall(M.run_aim_phase, 0, 8, 1)
        assert(not ok and result.site == (if stop == 1 then 1 else 2))
        assert(result.values[1] == 0 and hidden + skipped == 1)
    end)
end
skip_at = math.huge

local function poll(mask)
    return if mask == 32 and (tick == 3 or tick == 7) then 32 else 0
end
wait.is_button_pressed = poll
pressed = poll
for i, gauge in {M.run_shot_power_gauge, run_power_gauge} do
    local presses = {}
    event.advance_sphida_power_gauge = function() table.insert(presses, tick) end
    event.get_sphida_power_gauge_result = function() return if #presses == 2 then 5 else -10 end
    dt = 0.5
    local flag = run(function() return gauge(1, 0, 1, 0, 0, 8, 0) end)
    assert(flag == 1 and sounds == 2 and #presses == 2)
    assert(presses[1] == 3 and presses[2] == 7, "Gauge missed field input")
    assert(tick == (if i == 1 then 8 else 7), "Gauge order changed")
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    args = parser.parse_args()
    start = time.perf_counter()
    command = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    line = 'assert(loadstring(' + json.dumps(probes(), ensure_ascii=False) + '))();print("DUNGEON_OK")\n'
    proc = subprocess.run(command, input=line.encode(), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=30)
    if proc.returncode or proc.stdout.strip() != b"DUNGEON_OK":
        raise SystemExit(proc.stdout.decode(errors="replace") or "Dungeon probe failed")
    print(f"Dungeon timing probes passed in {time.perf_counter() - start:.3f}s")


if __name__ == "__main__":
    main()
