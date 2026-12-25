--!strict
--- Shared arena trajectories for the two Gaspard fights.

local vm = require("@lib/vm")
local calc = vm.module("@lib/monster/calc")
local movement = vm.module("@lib/monster/movement")

local gaspard_movement = {}

--- Refreshes the turn target for the given duration without cancelling the last turn command.
function gaspard_movement.track_target(duration: number)
	local step = vm.step_fraction()
	for elapsed = 0, duration - step, step do
		movement.turn_toward_target(vm.f32(0.19634955))
		vm.wait(nil, true)
	end
end

--- Refreshes the lunge destination and facing while the sword motion drives the attack.
function gaspard_movement.lunge(duration: number)
	local distance: f32 = 0
	local x, y, z = 0.0, 0.0, 0.0
	local step = vm.step_fraction()
	for elapsed = 0, duration - step, step do
		distance = math.min(vm.f32((monster.get_target_distance() or distance) - 12.0), 60.0)
		local speed = vm.f32(distance / 10.0)
		local next_x, next_y, next_z = monster.get_point_from_facing(0.0, distance)
		x, y, z = next_x or x, next_y or y, next_z or z
		monster.move_toward_position(x, y, z, speed, speed)
		movement.turn_toward_target(vm.f32(0.19634955))
		distance = vm.f32(distance - speed)
		vm.wait(nil, true)
	end
end

function gaspard_movement.set_battle_walk_motion(facing: f32, heading: f32)
	if calc.compare_angles(vm.f32(facing + vm.f32(1.5707964)), heading, vm.f32(0.7853982)) == 0 then
		monster.set_motion("バトル歩き(左)")
	elseif calc.compare_angles(vm.f32(facing - vm.f32(1.5707964)), heading, vm.f32(0.7853982)) == 0 then
		monster.set_motion("バトル歩き(右)")
	elseif calc.compare_angles(facing, heading, vm.f32(1.5707964)) == 0 then
		monster.set_motion("バトル歩き(前)")
	elseif calc.compare_angles(vm.f32(facing + vm.f32(3.1415927)), heading, vm.f32(1.5707964)) == 0 then
		monster.set_motion("バトル歩き(後)")
	end
end

function gaspard_movement.moonsault(start_x: f32, start_y: f32, start_z: f32, landing_x: f32, landing_y: f32, landing_z: f32)
	local duration = 24
	local gravity = vm.f32(-0.1)
	local initial_velocity = vm.f32(vm.f32(vm.f32(vm.f32(landing_y - start_y) * 2.0) + 62.5) / 50.0)
	local distance_x = vm.f32(landing_x - start_x)
	local distance_z = vm.f32(landing_z - start_z)
	local elapsed = 0
	while elapsed < duration do
		-- The following recovery starts at the last authored pose.
		local time = math.min(elapsed, duration - 1)
		local progress = vm.f32(time / duration)
		-- The original jump applies gravity before each movement step.
		local height = start_y + initial_velocity * time + gravity * time * (time + 1) * 0.5
		local x = vm.f32(start_x + vm.f32(distance_x * progress))
		local y = vm.f32(math.max(landing_y, height))
		local z = vm.f32(start_z + vm.f32(distance_z * progress))
		monster.set_position(x, y, z)
		elapsed += vm.step_fraction()
		vm.wait(nil, true)
	end
end

function gaspard_movement.run_around_arena(start_radius: f32, start_angle: f32, target_angle: f32, start_x: f32, start_y: f32, start_z: f32)
	local duration = 60
	local angular_speed = vm.f32(0.05235988)
	if vm.f32(target_angle - start_angle) >= 0.0 then
		angular_speed = -angular_speed
	end
	local radius_change = vm.f32(300.0 - start_radius)
	local elapsed = 0
	local pos_x, pos_y, pos_z = start_x, start_y, start_z
	local destination_angle: f32 = 0
	while elapsed < duration do
		local next_time = math.min(elapsed + vm.step_fraction(), duration)
		local angle = vm.f32(start_angle + angular_speed * next_time)
		angle = monster.wrap_angle(angle) or angle
		local radius = vm.f32(start_radius + radius_change * (next_time / duration))
		local destination_x = vm.f32(vm.f32(vm.sin(angle) * radius) - 2195.0)
		local destination_y = 488.0
		local destination_z = vm.f32(vm.f32(vm.cos(angle) * radius) - 475.0)
		if elapsed < 56 then
			local x, y, z = monster.get_position_3()
			pos_x = x or pos_x
			pos_y = y or pos_y
			pos_z = z or pos_z
			destination_angle = monster.get_angle_between_positions(pos_x, pos_y, pos_z, destination_x, destination_y, destination_z) or destination_angle
			monster.turn_toward_angle(destination_angle, 0.19634955)
		else
			movement.turn_toward_target(vm.f32(0.19634955))
		end
		monster.move_toward_position(destination_x, destination_y, destination_z, 6.8, 6.8)
		elapsed = next_time
		vm.wait(nil, true)
	end
end

return gaspard_movement
