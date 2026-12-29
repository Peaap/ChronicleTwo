-- Executed with the actual production modules by check_native60.py.
local vm = require("@lib/vm")
local clock = require("@lib/timing")
local a = require("@lib/action/timing")
local e = require("@lib/event/wait")
local fieldTime = 0
local function ticks(f, n, field)
    local co = coroutine.create(f)
    fieldTime = 0
    local t = 0
    repeat
        local ok, token = coroutine.resume(co, n)
        assert(ok, tostring(token))
        if coroutine.status(co) == "dead" then break end
        assert(token == (if field then "dc2-next-simulation-field" else nil))
        t += 1
        fieldTime += dt
        assert(t < 1000)
    until false
    return t
end
for _, step in {1, 0.5} do
    dt = step
    for _, frames in {0, 1, 2.5, 30} do
        assert(ticks(e.frames, frames, true) * dt == math.floor(frames) + 1)
        assert(ticks(a.wait_frames, frames, false) * dt == math.ceil(frames))
    end
    assert(ticks(vm.wait_field, 2, true) == 1)
    local sound = require("@lib/event/sound")
    for _, pending in {0, 2} do
        local polls = 0
        function event.get_voice_stream_open_state()
            polls += 1
            return if polls <= pending then 1 else 0
        end
        function event.ready_voice_stream(stream)
            assert(stream == 1 and fieldTime == pending + 1)
        end
        assert(ticks(sound.wait_voice_stream_ready, 1, true) * dt == pending + 2)
        polls = 0
        assert(ticks(function()
            assert(sound.wait_voice_stream_ready_counting(1) == pending + 2)
        end, nil, true) * dt == pending + 2)
    end
    for _, stop in {false, true} do
        for _, finish in {3, 3.5} do
            local stops, ends = 0, 0
            function event.get_voice_stream_state() return if fieldTime < finish then 1 else 0 end
            function event.is_voice_stream_audible() return 0 end
            function event.stop_voice_stream() stops += 1 end
            function event.trigger_mouth_motion(n) if n == 2 then ends += 1 end end
            function event.set_message_button_prompt() end
            function event.trigger_mouth_texture_animation() end
            function event.reset_mouth_texture_animations() end
            function event.reset_mouth_motions() end
            local play = if stop then message.wait_voice_stopping else message.wait_voice
            assert(ticks(function() play(0, -1, -1) end, nil, true) * dt == math.ceil(finish) + 1)
            assert(stops == (if stop then 1 else 0) and ends == 1)
        end
    end
    -- Each queued sequence becomes idle one field after the final pose.
    local object = require("@lib/event/object")
    for _, duration in {0, 70, 50, 270} do
        function event.is_object_sequence_running()
            return if fieldTime < duration + dt then 1 else 0
        end
        event.is_camera_sequence_running = event.is_object_sequence_running
        assert(ticks(object.wait_until_done, 0, true) * dt == duration + 1)
        assert(ticks(require("@lib/event/camera").wait_until_done, nil, true) * dt == duration + 1)
    end
    skipping = true
    assert(not pcall(vm.wait_field, 7))
    skipping = false
    shots = 0
    for cycle = 1, 2 do
        assert(a.begin_gun_cycle() == 3)
        for i = 1, 4 do a.fire_single_shot() end
        assert(shots == cycle)
    end
    local p, v, x, t, cues, overlap = 0, 1, 0, 0, 0, 0
    while t < 60 do
        local nextT = clock.elapsed(t, dt, 60)
        p = clock.advance(p, 3, dt)
        v = clock.damp(v, .96, dt)
        x = clock.approach(x, 1, .04, dt)
        if clock.crossed(t, nextT, 24) then cues += 1 end
        overlap += clock.window_overlap(t, nextT, 11.25, 14.75)
        t = nextT
    end
    assert(cues == 1 and p == 180 and overlap == 3.5)
    assert(math.abs(v-.96^60) < 1e-8 and math.abs(x+v-1) < 1e-8)
end
