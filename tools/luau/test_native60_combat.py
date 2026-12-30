"""Exercise real combat loops against a deterministic Luau host without a game launch."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time

LUA = Path(__file__).resolve().parents[2] / "game/src/luau"


def probes():
    chunks = [HOST]
    for module in (
        "lib/vm", "lib/timing", "lib/action/timing", "lib/action/attack", "lib/action/movement",
        "lib/monster/state", "lib/monster/timer", "mainchr/max", "mainchr/monica",
        "mainchr/monica_variant", "dungeon/act_script/ridepod", "dungeon/monster/linda", "dungeon/monster/shingala",
    ):
        body = (LUA / (module + ".luau")).read_text(encoding="utf-8-sig")
        if module == "dungeon/monster/shingala":
            # Expose its local wait routine in this process only.
            body = body.replace("\nreturn script\n", "\nreturn wait_frames\n")
        chunks.append(f'libs["@{module}"] = (function()\n{body}\nend)()')
    return "\n".join(chunks + [CASES])


HOST = """
local dt, tick, program, weapon, progress, motion = 1, 0, 0, 0, 0, 0
local interval, instant, shots, finished, held, resets = 3, true, {}, 0, {}, 0
local vars, events, sensed, selected, attacked, light, guarded = {}, {}, 0, 0, 0, 0, 0
local function authored() return tick * dt % 1 == 0 end
local vmhost = {
    skipping = function() return false end,
    step_fraction = function() return dt end,
    authored_tick = authored,
    gun_timing = function() return interval, 3 end,
    -- Standalone CLI reference for the native Swing bridge. The C++ tests
    -- invoke the actual host binding in the gameplay VM.
    swing_window = function(p, delta, first, last, speed)
        if speed == nil then
            local grace = if dt < 1 then 2 * delta / dt else 0
            return p >= first and p <= math.min(1, last + grace)
        end
        if dt < 1 and delta > 0 then
            local covered = math.min(p, last) - math.max(p - delta, first)
            if covered > 0 then return speed * math.min(1, covered / delta) end
        elseif p >= first and p <= last then
            return speed
        end
        return nil
    end,
    instant_spells = function() return instant end,
}
local function noop() end
local host = {__index = function() return noop end}
local action = setmetatable({
    get_program_value = function() return program end,
    set_program_value = function(n) program = n end,
    get_button_state_2 = function(id) return if held[id] then 1 else 0 end,
    get_equipped_item = function() return 1 end,
    get_attack_type = function() return weapon end,
    get_sub_weapon_attack_type = function() return weapon end,
    get_motion_status = function() return motion end,
    get_motion_progress = function() return progress end,
    reset_motion = function() resets += 1 end,
    fire_shot = function(slot, name, _, cooldown, power)
        assert(slot == 6 and cooldown == 5)
        table.insert(shots, {name = name, power = power, time = tick * dt})
    end,
    fire_ridepod_weapon = function() table.insert(shots, {time = tick * dt}) end,
    finish_effect = function() finished += 1 end,
}, host)
local monster = setmetatable({
    get_variable = function(i) return vars[i] or 0 end,
    set_variable = function(i, v) vars[i] = v end,
    get_dungeon_timer = function() return math.floor(tick * dt) end,
    get_no_damage_hit_count = function() return 1 end,
    request_event_script = function(id) table.insert(events, {id = id, time = tick * dt}) end,
}, host)
local libs = {
    ["@lib/monster/calc"] = {},
    ["@lib/monster/death"] = {},
    ["@lib/monster/movement"] = {},
    ["@lib/monster/lighting"] = {update_from_rage_hits = function() light += 1 end},
    ["@lib/monster/reaction"] = {update_for_step = function() guarded += 1 end},
    ["@lib/monster/sense"] = {store_target_range_flags = function() sensed += 1 end},
    ["@lib/monster/combat"] = {
        choose_next_attack = function() selected += 1 end,
        run_selected_attack = function() attacked += 1 end,
    },
}
local function require(k) return (assert(libs[k], k)) end
"""


CASES = """
local vm = require("@lib/vm")
local max = require("@mainchr/max")
local monica = require("@mainchr/monica")
local ridepod = require("@dungeon/act_script/ridepod")
local linda = require("@dungeon/monster/linda")
local timer = require("@lib/monster/timer")
local function step(co, field)
    local ok, token = coroutine.resume(co)
    assert(ok, tostring(token))
    if coroutine.status(co) == "dead" then return false end
    assert(token == (if field then "dc2-next-simulation-field" else nil))
    tick += 1
    return true
end
local function start(script, attackType, keys)
    program, weapon, progress, motion, tick = 0, attackType, 0, 0, 0
    shots, finished, held, resets = {}, 0, keys, 0
    local co = coroutine.create(script.loop)
    assert(step(co))
    return co
end
local function run(fn, field)
    local co = coroutine.create(fn)
    tick = 0
    while step(co, field) do assert(tick < 2000) end
    return tick * dt
end

local function guns()
    for _, attackType in {0, 10} do
        local co = start(max, attackType, {[53] = true, [56] = true})
        local aim = if attackType == 0 then 800 else 840
        assert(program == aim)
        step(co)
        assert(program == aim + 1)
        for i = 0, 40 / dt do
            progress = vm.f32(i * dt / 40)
            step(co)
        end
        assert(#shots == 1 and shots[1].name == "n_gun")
        motion = 4
        local started = tick
        step(co)
        while program ~= aim do
            assert(tick - started <= 3 / dt)
            step(co)
        end
        assert((tick - started - 1) * dt == 3)
    end
    for _, rate in {2, 3, 4.5} do
        interval = rate
        local co = start(max, 30, {[53] = true, [56] = true})
        step(co)
        assert(program == 821)
        local first = tick
        for i = 1, 90 / dt do step(co) end
        assert(#shots == 90 / rate)
        for i, shot in shots do
            local due = i * rate
            local actual = shot.time - first * dt + dt
            assert(actual >= due and actual < due + dt)
        end
        held[56] = false
        step(co)
        assert(program == 820 and #shots == 90 / rate)
    end
end

local function robot()
    for attackType, duration in {[40] = 15, [70] = 30} do
        local co = start(ridepod, attackType, {[50] = true, [56] = true})
        step(co)
        motion = 4
        step(co)
        assert(program == 102)
        for i = 1, (duration + 1) / dt do
            step(co)
            assert(#shots == math.min(duration, math.floor(i * dt)))
        end
        assert(program == 110)
    end
    local co = start(ridepod, 30, {[50] = true, [56] = true})
    step(co)
    for i = 1, 30 / dt do step(co) end
    assert(#shots == 10 and program == 101)
end

local function magic(enhanced, actor)
    instant = enhanced
    local co = start(actor, 0, {[53] = true})
    assert(program == 800)
    for i = 1, 30 / dt do
        held[50] = (i == 30 / dt)
        step(co)
    end
    assert(program == 801)
    for i = 0, 24 / dt do
        progress = vm.f32(i * dt / 40)
        step(co)
    end
    assert(#shots == 1 and shots[1].name == "spell01")
    assert(finished == (if enhanced then 0 else 1))
    local power = vm.f32(0.8)
    for i = 1, 30 do power = vm.f32(power + vm.f32(0.008333334)) end
    assert(shots[1].power == (if enhanced then vm.f32(1.3) else power))
    -- A held button may restart a cast. The last motion sample can persist one field.
    progress = 0.7
    step(co)
    step(co)
    assert(resets == 1)
    for i = 0, 24 / dt do
        progress = vm.f32(i * dt / 40)
        step(co)
    end
    assert(#shots == 2 and shots[2].time - shots[1].time >= 5)
    assert(math.abs(shots[2].power - (if enhanced then 1.3 else 0.8)) < 1e-5)
    assert(finished == (if enhanced then 0 else 2))
    -- Interrupt a fresh charge before release, then re-enter the main loop.
    co = start(actor, 0, {[53] = true, [50] = true})
    step(co)
    progress = 0.2
    step(co)
    assert(#shots == 0)
    assert(run(actor.on_small_damage, false) == 8 and program == 0 and #shots == 0)
    co = start(actor, 0, {[53] = true})
    for i = 1, 70 / dt do
        held[50] = (i == 70 / dt)
        step(co)
    end
    assert(program == 801)
    progress = 0.25
    step(co)
    assert(#shots == 1 and shots[1].power == vm.f32(1.3))
    if not enhanced and dt == 0.5 then
        co = start(actor, 0, {[53] = true, [50] = true})
        step(co)
        progress = 0.25
        step(co)
        assert(#shots == 1 and shots[1].power == vm.f32(vm.f32(0.8) + vm.f32(0.008333334) * dt))
    end
end

local function melee(actor, opening, steps)
    local co = start(actor, 0, {[50] = true})
    assert(program == 100)
    local impulses = 0
    action.set_move_impulse = function(speed)
        if speed > 0 then impulses += 1 end
    end
    action.get_button_history = function() return 1 end
    for i = 0, steps / dt do
        progress = vm.f32(i * dt / steps)
        step(co)
        if program == 101 then
            assert(impulses > 0 and math.abs(progress - opening) < 1e-5)
            action.get_button_history = nil
            action.set_move_impulse = nil
            return
        end
    end
    error("Melee did not advance")
end

local function monsters()
    vars, events, light, guarded = {}, {}, 0, 0
    for _, duration in {0, 1, 2.5, 30} do
        assert(run(function() timer.wait_frames(duration) end, true) == math.ceil(duration))
    end
    vars[5] = 13
    assert(run(timer.wait_cooldown_and_reset, true) == 13 and vars[5] == 20)
    assert(run(function() timer.wait_frame_with_lighting(nil) end, true) == 1)
    assert(light == 1 / dt and guarded == light)
    guarded = 0
    assert(run(function()
        timer.start(1)
        timer.start_primary()
        for i = 1, 12 do timer.wait_frame_with_reaction(nil) end
    end, true) == 12)
    assert(vars[7] == 12 and guarded == 12 / dt)
    assert(timer.get_elapsed_time(1) == 12 and timer.get_primary_elapsed() == 12)
    tick, sensed, selected, attacked = 0, 0, 0, 0
    local boss = coroutine.create(linda.loop)
    for i = 1, 910 / dt do assert(step(boss, true)) end
    assert(#events == 1 and events[1].id == 501 and events[1].time == 900)
    assert(sensed == 910 / dt and selected == 910 and attacked == selected)

    vars, events = {[12] = 120}, {}
    monster.get_monster_life = function() return if tick * dt >= 100 then 92 else 120 end
    local shingalaWait = require("@dungeon/monster/shingala")
    assert(run(function() shingalaWait(910) end, true) == 910)
    assert(vars[11] == 28 and vars[13] == 28)
    assert(#events == 1 and events[1].id == 550 and events[1].time == 901)
end

for _, rate in {1, 0.5} do
    dt = rate
    guns()
    melee(max, 0.33, 100)
    melee(monica, 0.5, 40)
    robot()
    for _, actor in {monica, require("@mainchr/monica_variant")} do
        magic(true, actor)
        magic(false, actor)
    end
    monsters()
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    args = parser.parse_args()
    start = time.perf_counter()
    command = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    line = 'assert(loadstring(' + json.dumps(probes(), ensure_ascii=False) + '))();print("COMBAT_OK")\n'
    proc = subprocess.run(command, input=line.encode(), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=30)
    if proc.returncode or proc.stdout.strip() != b"COMBAT_OK":
        raise SystemExit(proc.stdout.decode(errors="replace") or "Combat probe failed")
    print(f"Combat timing probes passed in {time.perf_counter() - start:.3f}s")


if __name__ == "__main__":
    main()
