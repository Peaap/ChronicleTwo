--!strict
--- Frame waiting helpers for monster scripts.

local vm = require("@lib/vm")
local lighting = vm.module("@lib/monster/lighting")
local reaction = vm.module("@lib/monster/reaction")
local state = vm.module("@lib/monster/state")

local timer = {}

--- Returns the dungeon time elapsed since the start time stored in a numbered timer slot.
function timer.get_elapsed_time(slot: s32)
	local elapsed: s32 = 0
	local start_time: s32 = 0
	elapsed = monster.get_dungeon_timer() or elapsed
	start_time = monster.get_variable(vm.i32(30 + slot)) or start_time
	elapsed = vm.i32(elapsed - start_time)
	return elapsed
end

--- Returns the dungeon time elapsed since the time stored in monster variable 5.
function timer.get_primary_elapsed()
	local elapsed: s32 = 0
	local start_time: s32 = 0
	elapsed = monster.get_dungeon_timer() or elapsed
	start_time = monster.get_variable(5) or start_time
	elapsed = vm.i32(elapsed - start_time)
	return elapsed
end

--- Stores the current dungeon time in a numbered timer slot.
function timer.start(slot: s32)
	local dungeon_time: s32 = 0
	dungeon_time = monster.get_dungeon_timer() or dungeon_time
	monster.set_variable(vm.i32(30 + slot), dungeon_time)
end

--- Stores the current dungeon time in monster variable 5.
function timer.start_primary()
	local dungeon_time: s32 = 0
	dungeon_time = monster.get_dungeon_timer() or dungeon_time
	monster.set_variable(5, dungeon_time)
end

--- Waits out the remaining cooldown frames and resets the cooldown to 20.
function timer.wait_cooldown_and_reset()
	local cooldown_frames: s32 = 0
	cooldown_frames = monster.get_variable(5) or cooldown_frames
	timer.wait_frames(cooldown_frames)
	monster.set_variable(5, 20)
end

--- Waits the given number of frames.
function timer.wait_for_frames(count: s32)
	timer.wait_frames(count)
end

--- Waits frame after frame without ever returning.
function timer.wait_forever()
	while true do
		timer.wait_frame(0)
	end
end

--- Waits forever, updating the guard state every frame.
function timer.wait_forever_guarded()
	while true do
		reaction.update_and_wait_frame(0)
	end
end

--- Waits forever.
function timer.wait_forever_unguarded()
	while true do
		vm.wait(nil, true)
	end
end

--- Updates model lighting each field. An elapsed argument resumes the caller on the next field.
function timer.wait_frame(elapsed: number?)
	repeat
		lighting.update_from_rage_hits()
		vm.wait(nil, true)
	until elapsed ~= nil or vm.authored_tick_due()
end

--- Updates the guard state and model lighting, then waits.
function timer.wait_frame_with_lighting(elapsed: number?)
	repeat
		reaction.update_for_step()
		lighting.update_from_rage_hits()
		vm.wait(nil, true)
	until elapsed ~= nil or vm.authored_tick_due()
end

--- Checks reactions every update and increments the stored counter on whole authored steps.
function timer.wait_frame_with_reaction(elapsed: number?)
	reaction.update_for_step()
	if elapsed == nil or vm.authored_tick_due() then
		state.increment_frame_counter()
	end
	vm.wait(nil, true)
	while elapsed == nil and not vm.authored_tick_due() do
		reaction.update_for_step()
		vm.wait(nil, true)
	end
end

--- Waits an authored duration on the simulation clock. Fractional frame counts
--- round up, matching the original counting loops.
function timer.wait_frames(frames: any)
	local remaining = math.ceil(frames)
	while remaining > 0 do
		vm.wait(nil, true)
		remaining -= vm.step_fraction()
	end
end

--- Waits the given number of frames by counting the frame argument down to zero.
function timer.wait_frames_countdown(frames: any)
	timer.wait_frames(frames)
end

--- Waits the given number of frames with a counting loop.
function timer.wait_frames_counted(frames: any)
	timer.wait_frames(frames)
end

--- Waits the given number of frames while updating the guard state each frame.
function timer.wait_frames_guarded(frames: s32)
	local step = vm.step_fraction()
	for elapsed = 0, math.ceil(frames) - step, step do
		reaction.update_and_wait_frame(elapsed)
	end
end

--- Waits the given number of frames, updating the monster's lighting each frame.
function timer.wait_frames_updating_lighting(frames: any)
	local step = vm.step_fraction()
	for elapsed = 0, math.ceil(frames) - step, step do
		timer.wait_frame(elapsed)
	end
end

--- Waits the given number of frames, updating the guard state each frame.
function timer.wait_frames_with_guard_update(frames: any)
	local step = vm.step_fraction()
	for elapsed = 0, math.ceil(frames) - step, step do
		reaction.update_and_wait_frame(elapsed)
	end
end

--- Waits the given number of frames, updating the guard state and model lighting each frame.
function timer.wait_frames_with_lighting(frames: any)
	local step = vm.step_fraction()
	for elapsed = 0, math.ceil(frames) - step, step do
		timer.wait_frame_with_lighting(elapsed)
	end
end

--- Waits a number of frames with reaction checks.
function timer.wait_frames_with_reaction(frames: any)
	local step = vm.step_fraction()
	for elapsed = 0, math.ceil(frames) - step, step do
		timer.wait_frame_with_reaction(elapsed)
	end
end

--- Waits until the next shared cue tick before starting a discrete action.
function timer.wait_one_frame()
	vm.wait_authored_tick()
end

return timer
