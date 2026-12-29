"""Exercise actual cinematic loops at both clocks with synthetic scene data.

Run directly with --luau PATH, adding --wsl for a Linux CLI on Windows.
One stdin session, no game data, build, or scene launches required.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time

LUA = Path(__file__).resolve().parents[2] / "game/src/luau"

# Pin the complete locale list. A missing variant must fail the check.
LOCALES = ("", "_1", "_2", "_3", "_4", "_5")
CASES = (
    ("map/s/s05/s05", LOCALES, "while i < 121 do", "orbit", 121, ""),
    ("map/s/s11/s11", LOCALES, "while frame < 300 do", "hologram", 300, ""),
    ("map/i/i03/h03/i03h03", LOCALES, "while swing_amplitude >", "scale", 193, ""),
    ("map/s/s19/s19", ("",), "while i < 440 do", "pan", 440, "0-4080040,150-4080043,324-4080046"),
    ("lib/event/cave_of_ancient_murals", ("",), "while i < 440 do", "pan", 440, "0-4080040,180-4080045"),
)


def read(module):
    return (LUA / (module + ".luau")).read_text(encoding="utf-8-sig")


def extract_loop(module, marker):
    lines = read(module).splitlines()
    starts = [i for i, line in enumerate(lines) if line.lstrip().startswith(marker)]
    if len(starts) != 1:
        raise ValueError(f"{module}: expected exactly one {marker!r} loop")
    start = starts[0]
    indent = lines[start][:lines[start].index(marker)]
    for end in range(start + 1, len(lines)):
        if lines[end].rstrip() == indent + "end":
            return "\n".join(lines[start:end + 1])
    raise ValueError(f"{module}: missing matching end for {marker!r}")


# Mock the native event API only. The real coroutine yield, f32 rounding and
# script arithmetic run in Luau. math.sin/cos stand in for native sinf/cosf.
PROBE = """
local kind = "%KIND%"
local wait_sites = { orbit = 2, hologram = 84, scale = 19, pan = 7 }
local function measure(dt, skip_after)
    local samples, cues = {}, {}
    local cmath = { sinf = math.sin, cosf = math.cos }
    local vmhost = {
        skipping = function() return #samples == skip_after end,
        step_fraction = function() return dt end,
    }
    local vm = (function()
%VM%
    end)()

    local positions = {}
    for k = 1, 14 do positions[k] = {25 + k, 100, 10 + k} end
    local function get_position(slot) return unpack(positions[slot]) end
    local function set_position(slot, x, y, z) positions[slot] = {x, y, z} end
    local function noop() end
    local sample
    local event = {
        get_character_position = get_position,
        get_object_handle_position = get_position,
        set_character_position = set_position,
        set_object_handle_position = set_position,
        get_object_handle_rotation = function() return 0, 0, 0 end,
        set_object_handle_rotation = function(slot, x, y, z)
            if slot == 9 then sample = z end
        end,
        offset_character_rotation = noop,
        get_arc_tangent = math.atan2,
        get_vector_length = function(x, y, z) return math.sqrt(x*x + y*y + z*z) end,
        add_vectors = function(a, b, c, d, e, f) return a+d, b+e, c+f end,
        subtract_vectors = function(a, b, c, d, e, f) return a-d, b-e, c-f end,
        scale_vector = function(x, y, z, scale) return x*scale, y*scale, z*scale end,
        copy_vector = function(...) return ... end,
        set_camera_sequence_look_at = function(x) sample = x end,
        set_camera_sequence_position = function(x) sample = x end,
        open_voice_stream_wave = function(_, id)
            table.insert(cues, tostring(#samples * dt) .. "-" .. id)
        end,
        get_voice_stream_open_state = function() return 0 end,
        ready_voice_stream = noop, open_message_window_2 = noop,
        play_voice_stream = noop, close_voice_stream = noop,
        is_camera_sequence_running = function() return 1 end,
    }
    local message = { open = noop, close = noop }
    local camera_angle, camera_angle_step = 3, vm.f32(0.0066666664)
    local monica_slot, max_slot, mints_slot = 1, 2, 3
    local offset_y, i, frame = 0, 0, 0
    local fish_weight = 3100
    local swing_amplitude = vm.f32(vm.f32(vm.f32(0.0031400002) * fish_weight) * 0.25)
    local weight_swing, swing_count = fish_weight * 0.25, 0
    local camera_look_x, camera_look_speed, camera_look_deceleration = -140, vm.f32(1.9), vm.f32(-0.044)
    local is_voice_opening, is_voice_ready = 0, 0
    local routine = coroutine.create(function()
%BODY%
    end)
    while true do
        local ok, result = coroutine.resume(routine)
        if #samples == skip_after then
            assert(not ok and type(result) == "table" and result.site == wait_sites[kind],
                   "unexpected skip continuation")
            return
        end
        assert(ok, tostring(result))
        if coroutine.status(routine) == "dead" then break end
        assert(result == "dc2-next-simulation-field", "ordinary event wait in continuous movement")
        assert(#samples < %COUNT% / dt, "loop overran expected duration")
        local value = if kind == "hologram" then positions[7][1] else sample
        assert(value ~= nil, "missing transform")
        table.insert(samples, value)
    end
    assert(#samples == %COUNT% / dt, "wrong tick count " .. #samples)
    assert(table.concat(cues, ",") == "%CUES%", "voice cues changed")
    return samples, positions[7][2]
end

local authored, original_y = measure(1)
local native, native_y = measure(0.5)
-- Both halves of an authored interval must return to the same skip site.
measure(0.5, 1)
measure(0.5, 2)
assert(math.abs(original_y - native_y) < 0.001, "hologram height changed")
for i, value in authored do
    -- Hologram applies the displacement before yielding. Camera and scale
    -- display the start of each interval, with a hold at the final target.
    local index = if kind == "hologram" then i*2 else i*2-1
    assert(math.abs(value - native[index]) < 0.01, "transform drift at frame " .. i)
    if i < #authored then
        assert(native[i*2] ~= native[i*2-1], "repeated transform at frame " .. i)
    end
end
"""


def probes():
    template = PROBE.replace("%VM%", read("lib/vm"))
    for stem, suffixes, marker, kind, count, cues in CASES:
        for suffix in suffixes:
            module = stem + suffix
            body = extract_loop(module, marker)
            chunk = (template.replace("%KIND%", kind).replace("%COUNT%", str(count))
                     .replace("%CUES%", cues).replace("%BODY%", body))
            yield module, chunk


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    args = parser.parse_args()
    start = time.perf_counter()
    commands, expected = [], []
    for module, chunk in probes():
        expected.append("PASS " + module)
        code = json.dumps(chunk, ensure_ascii=False)
        commands.append(f'assert(loadstring({code}, "@{module}"))(); print("PASS {module}")')
    cli = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    result = subprocess.run(cli, input=("\n".join(commands) + "\n").encode(),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
    output = result.stdout.decode(errors="replace").splitlines()
    # Luau's interactive stdin mode can return zero after a failed assertion.
    if result.returncode or output != expected:
        missing = [line for line in expected if line not in output]
        errors = [line for line in output if line not in expected]
        raise SystemExit(f"Cinematic checks failed. Missing {missing}\n" + "\n".join(errors[:25]))
    print(f"{len(expected)} cinematic loops passed at both clocks in {time.perf_counter()-start:.3f}s")


if __name__ == "__main__":
    main()
