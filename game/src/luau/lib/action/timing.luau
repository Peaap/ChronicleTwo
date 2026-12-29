--!strict
--- Frame and motion waits shared by player character actions.

local vm = require("@lib/vm")

local clock = require("@lib/timing")
local timing = {}

-- Read once per trigger cycle. Multiple native fields can sample the same muzzle window.
local gun_recovery = -1
local fired = false

function timing.begin_gun_cycle(): number
	local interval, recovery = vmhost.gun_timing(action.get_equipped_item(1) or -1)
	gun_recovery = recovery
	fired = false
	return if interval > 0 then interval else 3
end

function timing.fire_single_shot()
	if fired then
		return
	end
	action.fire_shot(6, "n_gun", 2, 5)
	fired = true
end

local sword_program = -1
local sword_progress = 0
local sword_delta = 0

--- Tracks samples within one swing. Restarted clips must never inherit the previous hit's phase.
function timing.sample_sword_motion(program: s32, progress: f32)
	sword_delta = if program == sword_program then math.max(0, progress - sword_progress) else 0
	sword_program = program
	sword_progress = progress
end

--- Integrates the portion of the current native field inside the lunge window.
function timing.sword_impulse(progress: f32, first: f32, last: f32, speed: f32)
	local fraction = vm.step_fraction()
	if fraction < 1 and sword_delta > 0 then
		local covered = clock.window_overlap(progress - sword_delta, progress, first, last)
		if covered > 0 then
			action.set_move_impulse(speed * math.min(1, covered / sword_delta), 0.0, 1)
		end
	elseif progress >= first and progress <= last then
		action.set_move_impulse(speed, 0.0, 1)
	end
end

--- Keeps the authored chain opening and accepts a slightly late buffered press at native cadence.
function timing.sword_chain_window(progress: f32, first: f32, last: f32): boolean
	local fraction = vm.step_fraction()
	local grace = if fraction < 1 then 2 * sword_delta / fraction else 0
	return progress >= first and progress <= math.min(1, last + grace)
end

--- Waits a duration measured in authored frames.
function timing.wait_frames(frames: any)
	local remaining = math.ceil(frames)
	while remaining > 0 do
		vm.wait()
		remaining -= vm.step_fraction()
	end
end

--- Apply the configured recovery only after the firing motion finishes.
function timing.finish_gun_cycle(default_recovery: number)
	timing.wait_frames(if gun_recovery >= 0 then gun_recovery else default_recovery)
end

--- Waits until the current motion has finished playing.
function timing.wait_motion_finished()
	local is_finished: s32 = 0
	while true do
		vm.wait()
		is_finished = vm.float_bits(action.is_motion_finished()) or is_finished
		if is_finished ~= 0 then
			return
		end
	end
end

--- Waits until the current motion progress lies within the given range.
function timing.wait_motion_progress_between(min_progress: f32, max_progress: f32)
	local progress: f32 = 0
	local is_waiting: s32 = 0
	is_waiting = 1
	while is_waiting ~= 0 do
		vm.wait()
		progress = action.get_motion_progress() or progress
		if progress >= min_progress and progress <= max_progress then
			is_waiting = 0
		end
	end
end

return timing
