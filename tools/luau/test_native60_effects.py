"""Paired effect tests against the existing synthetic CLI host. No native renderer or collision."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
from audit_effect_timing import HOST, LUA  # noqa: E402
from audit_effects import FLAGS  # noqa: E402

FAST = {
    "sun_warp", "sun_warp_static", "monster_heal", "ember_sparks", "rafflesia_pollen_sub",
    "dust_puff", "bomb_explosion", "muzzle_flash", "monster_fire_shot_flight",
    "treasure_chest_explosion", "monica_fire_shot", "thrown_item",
}
MODULE = re.compile(r"^(dungeon/(eff_script|articles|sphida)/|event/tbox/[^/]+/)")
FINISH = re.compile(r"function script\.on_finish\(\)\s*\n\s*(?!end\b)\w")


def effects(full):
    for path in sorted(LUA.rglob("*.luau")):
        if not full and path.stem not in FAST:
            continue
        name = path.relative_to(LUA).with_suffix("").as_posix()
        if MODULE.match(name):
            yield name, path.read_text(encoding="utf-8-sig")


def inventory():
    """Describe conversion candidates by static API use. Runtime ownership still needs review."""
    rows = {}
    for name, text in effects(True):
        body = re.sub(r"--[^\n]*", "", text)
        calls = set(re.findall(r"\beffect\.(\w+)\s*\(", body))
        flags = {k for k, pattern in FLAGS.items() if any(re.search(pattern, c) for c in calls)}
        if "@lib/effect/particles" in body:
            flags.update(("sprite", "rng"))
        if flags & {"model", "command"} or "sprite" not in flags:
            category = "manual"
        # Pure work-vector inputs can be supplied by a generic emitter. Live
        # scene queries, collision, ownership and scripted values need adapters.
        elif flags & {"audio", "child", "gameplay"} or any(
            re.search(FLAGS["external"], call) and "work_vector" not in call for call in calls
        ):
            category = "native-adapter"
        else:
            category = "sprite-candidate"
        rows[name] = dict(category=category, flags=sorted(flags), finish=bool(FINISH.search(text)))
    return rows


def probes(full=False):
    modules = dict(effects(full))
    missing = FAST - {name.rsplit("/", 1)[1] for name in modules}
    if missing:
        raise ValueError(f"Missing effect probe modules: {missing}")
    chunks = [COLLECT, HOST.read_text(encoding="utf-8-sig"), OBSERVE]
    for lib in ("vm", "effect/timing", "effect/motion", "effect/particles"):
        chunks.extend([f'libs["@lib/{lib}"] = (function()',
                       (LUA / f"lib/{lib}.luau").read_text(encoding="utf-8-sig"), "end)()"])
    for name, text in modules.items():
        chunks.extend(['do local function factory()', text, "end",
                       f'check("{name}", factory, {str(bool(FINISH.search(text))).lower()}) end'])
    return "\n".join(chunks)


# The shared host emits a start record followed by API counts for each run.
# Only one-shot event counts must match. Per-field updates and hit polling may double.
COLLECT = """
local finishOnly = false
local samples, current
local function print(tag, a, b, c, d, e)
    if tag == "S" then
        assert(d == "end" or d == "cap", a .. ": " .. tostring(d))
        current = {status=d, elapsed=e, counts={}, once={}}
        samples[b] = samples[b] or {}
        samples[b][c] = current
    elseif tag == "W" then
        local api = string.match(a, "^([^@]+)")
        current.counts[api] = (current.counts[api] or 0) + b
        if api:match("^create_") or api:match("^delete_") or api:match("^play_")
            or api == "set_collision_primitive_damage" then
            current.once[a] = b
        end
    end
end
"""

OBSERVE = """
-- The exploratory host serializes transforms at every call. Here we only need
-- counters at selected sites. Keep the same host state, scheduler and API results.
local count_api = {set_sprite_position=true, offset_sprite_position=true, get_random_number=true,
                   set_effect_character_position=true, set_collision_primitive_damage=true}
effect = setmetatable({}, {__index = function(t, key)
    local once = key:match("^create_") or key:match("^delete_") or key:match("^play_")
        or key == "set_collision_primitive_damage"
    local function call(...)
        calls += 1
        if calls > 3000000 then error("call budget") end
        if once or count_api[key] then
            local id = if once then key .. "@" .. debug.info(2,"l") else key .. "@0"
            local w = writes[id]
            if not w then
                w = {count=0,times={frame},changed=0}
                writes[id] = w
            end
            w.count += 1
        end
        return invoke(key,...)
    end
    t[key] = call
    return call
end})
local original = invoke
local first, rise, drift, spores
invoke = function(key, ...)
    if moduleName == "dungeon/eff_script/ember_sparks" and key == "set_sprite_position" then
        local id, _, y = ...
        if frame == 0 then
            first[id] = y
        else
            rise[id] = y - first[id]
            assert(math.abs(rise[id] - frame * 0.8) < 0.001, "ember travel")
        end
    elseif moduleName == "dungeon/eff_script/rafflesia_pollen_sub" then
        if key == "offset_sprite_position" then
            local id, x, y, z = ...
            local pos = state[id]
            pos[1] += x
            pos[2] += y
            pos[3] += z
            drift += y
            return
        elseif key == "set_sprite_position" then
            local id, x, y, z, count = ...
            if id > 0 and count == nil then
                assert(frame == spores * 2, "pollen emission timestamp")
                spores += 1
            end
        end
    end
    return original(key, ...)
end

local collect = print
-- Observe final state before the host resets the next scenario.
print = function(tag, ...)
    collect(tag, ...)
    if tag ~= "S" then return end
    if moduleName == "dungeon/eff_script/ember_sparks" then
        for id=0,7 do assert(math.abs(rise[id] - 16) < 0.001, "ember endpoint") end
    elseif moduleName == "dungeon/eff_script/rafflesia_pollen_sub" then
        assert(spores == 61 and math.abs(drift - 121 * 3.4) < 0.001, "pollen count or travel")
        current.endpoint = state[0]
    end
    first, rise, drift, spores = {}, {}, 0, 0
end

local function check(name, factory, finish)
    local id = name:match("([^/]+)$")
    local duration = {sun_warp=36, sun_warp_static=36, monster_heal=90, ember_sparks=20, rafflesia_pollen_sub=120}
    for phase=0,(if finish then 1 else 0) do
        finishOnly = phase==1
        first, rise, drift, spores = {}, {}, 0, 0
        samples = {}
        run(name, factory)
        for scenario=0,(if finishOnly then 1 else 2) do
            local a,b = samples[scenario][1],samples[scenario][0.5]
            local label = name .. " phase " .. phase .. " scenario " .. scenario
            assert(a.status == b.status and math.abs(a.elapsed-b.elapsed)<=0.5, label .. " lifetime")
            for site,n in a.once do assert(b.once[site]==n,label.." "..site) end
            for site,n in b.once do assert(a.once[site]==n,label.." "..site) end
            if not finishOnly and duration[id] then
                assert(a.elapsed == duration[id] and b.elapsed == duration[id], label)
                for step,r in samples[scenario] do
                    local n = r.counts
                    if id == "sun_warp" then
                        assert(n.set_effect_character_position==1+36/step and n.delete_collision_primitive==1,label)
                    elseif id == "monster_heal" then
                        assert(n.set_effect_character_position==90/step,label)
                    elseif id == "ember_sparks" then
                        assert(n.set_sprite_position==9+160/step and n.get_random_number==a.counts.get_random_number,label)
                    elseif id == "rafflesia_pollen_sub" then
                        assert(n.get_random_number==64 and n.offset_sprite_position==1+120/step,label)
                        for i=1,3 do assert(math.abs(a.endpoint[i]-b.endpoint[i])<0.001,label) end
                    end
                end
            end
        end
    end
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    parser.add_argument("--full", action="store_true", help="Include all effect scripts and nonempty finish handlers")
    parser.add_argument("--inventory", type=Path, help="Optional JSON classification of all effects")
    args = parser.parse_args()
    start = time.perf_counter()
    if args.inventory:
        rows = inventory()
        args.inventory.write_text(json.dumps(rows, indent=2), encoding="utf-8")
        print(dict(Counter(row["category"] for row in rows.values())))
    command = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    code = probes(args.full)
    line = 'assert(loadstring(' + json.dumps(code, ensure_ascii=False) + '))();print("EFFECTS_OK")\n'
    proc = subprocess.run(command, input=line.encode(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    if proc.returncode or proc.stdout.strip() != b"EFFECTS_OK":
        raise SystemExit(proc.stdout.decode(errors="replace") or "Effect probe failed")
    print(f"{code.count('do local function factory()')} effect modules passed in {time.perf_counter() - start:.3f}s")


if __name__ == "__main__":
    main()
