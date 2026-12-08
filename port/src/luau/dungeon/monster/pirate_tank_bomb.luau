--!strict
--- Controls the Pirate Bomb, a lobbed bomb that detonates near the target or when its fuse runs out.

local vm = require("@lib/vm")
local movement = require("@lib/monster/movement")
local timer = require("@lib/monster/timer")

--- Detonates the bomb at its position, or above the target if it has no position, and idles forever.
local function on_death()
	local attack: s32 = 0
	local explosion_x: f32 = 0
	local explosion_y: f32 = 0
	local explosion_z: f32 = 0
	monster.end_throw()
	monster.stop_moving()
	movement.stop_turning()
	monster.set_monster_attributes(86, 1)
	monster.set_life_int(0)
	monster.start_death()
	monster.spawn_death_effects()
	attack = monster.get_attack_power_1() or attack
	do
		local out1, out2, out3 = monster.get_position_3()
		explosion_x = out1 or explosion_x
		explosion_y = out2 or explosion_y
		explosion_z = out3 or explosion_z
	end
	if explosion_x == 0.0 and explosion_y == -2.0 and explosion_z == 0.0 then
		do
			local out1, out2, out3 = monster.get_target_position()
			explosion_x = out1 or explosion_x
			explosion_y = out2 or explosion_y
			explosion_z = out3 or explosion_z
		end
		explosion_y = vm.f32(explosion_y + 25.0)
	end
	attack = monster.get_attack_power_1() or attack
	monster.create_effect_1("海賊爆弾爆発")
	monster.set_effect_first_vector(-1, explosion_x, explosion_y, explosion_z)
	monster.set_effect_value(-1, 0, attack)
	monster.play_sound(8)
	while true do
		vm.wait(nil, true)
	end
end

local script = {}

--- Sums the flight displacements at elapsed authored time, including fractional updates.
local function flight_displacement(elapsed: number, angle: f32, gravity: f32): (f32, f32)
	local frame_sum = elapsed * (elapsed + 1.0) / 2.0
	local frame_squared_sum = elapsed * (elapsed + 1.0) * (2.0 * elapsed + 1.0) / 6.0
	local travel = 2.46 * frame_sum - 0.04 * frame_squared_sum
	return vm.f32(travel * vm.cos(angle)),
		vm.f32(travel * vm.sin(angle) - gravity * frame_squared_sum / 2.0)
end

--- Runs when the script is loaded, before any program.
function script.setup() end

--- Sets the Pirate Bomb's attributes and clip distance when it is placed.
function script.init()
	monster.set_monster_attributes(1, 1)
	monster.set_variable(0, 0)
	monster.set_variable(1, 0)
	monster.set_variable(2, 0)
	monster.set_clip_distance(10000000.0)
end

--- Lobs the bomb toward the target in an arc, then counts down a fuse and detonates.
function script.loop()
	local target_x: f32 = 0
	local target_y: f32 = 0
	local target_z: f32 = 0
	local planned_x: f32 = 0
	local planned_y: f32 = 0
	local planned_z: f32 = 0
	local direction_x: f32 = 0
	local direction_y: f32 = 0
	local direction_z: f32 = 0
	local target_distance: f32 = 0
	local yaw: f32 = 0
	local pos_x: f32 = 0
	local pos_y: f32 = 0
	local pos_z: f32 = 0
	local move_distance: f32 = 0
	local clear_distance: f32 = 0
	local pulse_phase: f32 = 0
	local fuse_timer: s32 = 0
	monster.set_mask_flags(1, 0)
	monster.set_mask_flags(2, 0)
	monster.set_action_status(0)
	vm.wait_authored_tick()
	do
		local out1, out2, out3 = monster.get_target_position()
		target_x = out1 or target_x
		target_y = out2 or target_y
		target_z = out3 or target_z
	end
	do
		local out1, out2, out3 = monster.get_position_3()
		planned_x = out1 or planned_x
		planned_y = out2 or planned_y
		planned_z = out3 or planned_z
	end
	target_distance = monster.get_target_distance() or target_distance
	do
		local out1, out2, out3 = monster.copy_vector(target_x, target_y, target_z)
		direction_x = out1 or direction_x
		direction_y = out2 or direction_y
		direction_z = out3 or direction_z
	end
	do
		local out1, out2, out3 = monster.subtract_vectors(direction_x, direction_y, direction_z, planned_x, planned_y, planned_z)
		direction_x = out1 or direction_x
		direction_y = out2 or direction_y
		direction_z = out3 or direction_z
	end
	do
		local _, out2, _ = monster.get_rotation()
		yaw = out2 or yaw
	end
	do
		local out1, out2, out3 = monster.copy_vector(vm.sin(yaw), 0.0, vm.cos(yaw))
		direction_x = out1 or direction_x
		direction_y = out2 or direction_y
		direction_z = out3 or direction_z
	end
	do
		local out1, out2, out3 = monster.normalize_vector(direction_x, direction_y, direction_z)
		direction_x = out1 or direction_x
		direction_y = out2 or direction_y
		direction_z = out3 or direction_z
	end
	monster.set_monster_attributes(4, 1)
	local launch_angle = vm.f32(0.3926991)
	local gravity = vm.f32(0.27)
	local step = vm.step_fraction()
	local elapsed = 0.0
	local origin_x, origin_y, origin_z = planned_x, planned_y, planned_z
	monster.stop_moving()
	while elapsed < 120 do
		target_distance = monster.get_target_distance() or target_distance
		if target_distance < 30.0 then
			on_death()
		end
		local horizontal, vertical = flight_displacement(elapsed, launch_angle, gravity)
		planned_x = vm.f32(origin_x + direction_x * horizontal)
		planned_y = vm.f32(origin_y + vertical)
		planned_z = vm.f32(origin_z + direction_z * horizontal)
		if 2.46 - 0.04 * elapsed < 0.0 then
			break
		elseif planned_y < target_y then
			break
		else
			if elapsed == 5.0 then
				monster.set_monster_attributes(16, 0)
			end
			do
				local out1, out2, out3 = monster.get_position_3()
				pos_x = out1 or pos_x
				pos_y = out2 or pos_y
				pos_z = out3 or pos_z
			end
			move_distance = monster.get_distance_between(pos_x, pos_y, pos_z, planned_x, planned_y, planned_z) or move_distance
			if move_distance < 100.0 then
				clear_distance = monster.get_clear_distance_between(pos_x, pos_y, pos_z, planned_x, planned_y, planned_z) or clear_distance
				if clear_distance < vm.f32(move_distance - 0.5) then
					break
				end
			end
			monster.set_position(planned_x, planned_y, planned_z)
			vm.wait(nil, true)
			elapsed += step
		end
	end
	monster.set_monster_attributes(4, 0)
	pulse_phase = 0.0
	fuse_timer = 0
	while fuse_timer < 195 do
		local flashing = fuse_timer >= 165
		local initial_phase = pulse_phase
		if flashing then
			if fuse_timer == 165 then
				monster.start_palette_pulse(128, 128, 255, 4, 30)
			end
			pulse_phase = vm.f32(pulse_phase + vm.f32(0.4))
			if pulse_phase >= vm.f32(3.1415927) then
				monster.play_sound(7)
				pulse_phase = 0.0
			end
		end
		fuse_timer = monster.get_variable(2) or fuse_timer
		fuse_timer = vm.i32(fuse_timer + 1)
		monster.set_variable(2, fuse_timer)
		for offset = 0.0, 1.0 - step, step do
			if flashing then
				local pulse_scale = vm.f32(vm.sin(initial_phase + 0.4 * offset) / 10.0 + 1.0)
				monster.set_scale(pulse_scale, pulse_scale, pulse_scale)
			end
			vm.wait(nil, true)
		end
	end
	on_death()
end

--- Reacts to a hit that staggers it.
-- Defined empty, so the engine runs this instead of its default.
--- Ignores damage so the bomb keeps flying.
function script.on_damage() end

--- Reacts to a hit that knocks it over.
-- Defined empty, so the engine runs this instead of its default.
--- Ignores knockdown so the bomb keeps flying.
function script.on_knockdown() end

--- Guards against a hit.
-- Defined empty, so the engine runs this instead of its default.
--- Ignores guarding so the bomb keeps flying.
function script.on_guard() end

--- Dodges the target's first kind of attack.
-- Defined empty, so the engine runs this instead of its default.
--- Ignores the first dodge so the bomb keeps flying.
function script.on_dodge_1() end

--- Dodges the target's second kind of attack.
-- Defined empty, so the engine runs this instead of its default.
--- Ignores the second dodge so the bomb keeps flying.
function script.on_dodge_2() end

script.on_death = on_death

--- Flashes the bomb's colour as its fuse runs down while it is held, then detonates.
function script.on_caught()
	local red: f32 = 0
	local green: f32 = 0
	local blue: f32 = 0
	local alpha: f32 = 0
	local pulse_phase: f32 = 0
	local fuse_timer: s32 = 0
	monster.stop_moving()
	monster.set_monster_attributes(4, 0)
	monster.stop_palette_pulse()
	monster.set_variable(1, 1)
	pulse_phase = 0.0
	fuse_timer = 0
	red = 128.0
	green = 8.0
	blue = 8.0
	alpha = 128.0
	fuse_timer = monster.get_variable(2) or fuse_timer
	while fuse_timer < 195 do
		if fuse_timer >= 165 then
			if fuse_timer == 165 then
				monster.set_model_lighting(0)
			end
			red = 128.0
			green = 128.0
			blue = 128.0
			if vm.imod(fuse_timer, 6) == 0 then
				red = 196.0
				green = 128.0
			end
			if vm.imod(fuse_timer, 6) == 2 then
				red = 172.0
				green = 172.0
			end
			if vm.imod(fuse_timer, 6) == 4 then
				red = 168.0
				green = 168.0
			end
			monster.set_model_color(red, green, blue, alpha)
			pulse_phase = vm.f32(pulse_phase + vm.f32(0.4))
			if pulse_phase >= vm.f32(3.1415927) then
				monster.play_sound(7)
				pulse_phase = 0.0
			end
		end
		fuse_timer = monster.get_variable(2) or fuse_timer
		fuse_timer = vm.i32(fuse_timer + 1)
		monster.set_variable(2, fuse_timer)
		timer.wait_frames(1)
	end
	on_death()
	while true do
		vm.wait(nil, true)
	end
end

--- Detonates the bomb as soon as it lands from a throw.
function script.on_land()
	monster.stop_moving()
	monster.end_throw()
	on_death()
end

--- Stuns the monster.
script.on_stun = on_death

return script
