--!strict
--- Player character attack, charge and combo state machines.

local vm = require("@lib/vm")
local timing = vm.module("@lib/action/timing")

local attack = {}

-- Enhanced keeps the normal casting cue and repeat window, without a charge phase.
local spell_fired = false
function attack.cast_instant_spell(program: s32)
	local aiming = (action.get_button_state_2(53) or 0) ~= 0
	local casting = (action.get_button_state_2(50) or 0) ~= 0
	if program == 800 then
		action.run_aim_movement("魔法狙う", "魔法回転")
		if not aiming then
			action.set_program_value(0)
		elseif casting then
			spell_fired = false
			action.play_motion("発動", -1, 6)
			action.set_program_value(801)
		end
	elseif program == 801 then
		action.play_motion("発動", -1, 6)
		local progress = action.get_motion_progress() or 0
		-- ResetMotion leaves the preceding cast's progress visible for one field.
		-- Only the authored release window belongs to this new cast.
		if not spell_fired and progress >= 0.25 and progress < vm.f32(0.3) then
			spell_fired = true
			action.fire_shot(6, "spell01", 2, 5, vm.f32(1.3))
		elseif spell_fired and aiming and casting and progress > vm.f32(0.65) then
			action.reset_motion()
			spell_fired = false
			action.set_program_value(801)
		elseif action.get_motion_status() == 4 then
			action.play_motion("魔法狙う", -1, 4)
			action.set_program_value(800)
		end
	end
end

-- The first half-step elapses before collision. Eight steps protect 15 native
-- ticks (250 ms), then program 1202 retains armor until the swing finishes.
local release_protection = 8

local function update_charge_windup(button_held: s32)
	-- The hold clock can still round to zero on the first native field after a reset.
	if button_held == 0 then
		action.set_program_value(0)
		timing.wait_frames(2)
		return
	end

	action.play_motion("ためループ")
	if (action.get_charge_steps() or 0) >= 20 then
		action.start_palette_flash(220, 255, 255, 1, 12)
		action.set_program_value(1201)
	end
	action.run_charge_movement()
end

--- Runs Max's charge loop and charged attack state machine.
function attack.max_charge_attack()
	local is_attack_button_held: s32 = 0
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	program_value = action.get_program_value() or program_value
	is_attack_button_held = action.get_button_state_2(56) or is_attack_button_held
	if program_value == 1200 then
		update_charge_windup(is_attack_button_held)
		return
	end
	if program_value == 1201 then
		if is_attack_button_held == 0 then
			action.set_invulnerable_time(release_protection)
			action.play_motion("ため攻撃", -1, 6)
			action.get_position()
			action.create_effect_1("ユリス溜め攻撃")
			action.set_program_value(program_value + 1)
		else
			action.run_charge_movement()
		end
		return
	end
	if program_value == 1202 then
		progress = action.get_motion_progress() or progress
		if progress >= vm.f32(0.202) and progress <= vm.f32(0.472) then
			action.set_move_impulse(1.5, 0.0, 1)
		end
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
			timing.wait_frames(2)
		end
		return
	end
end

--- Plays Max's kick attack against a downed enemy and returns to idle when it ends.
function attack.max_kick_downed_enemy()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 300 then
		action.play_motion("ダウン･蹴り", -1, 6)
		action.set_program_value(program_value + 1)
	end
	if program_value == 301 then
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
			timing.wait_frames(3)
		end
		return
	end
end

--- Runs Max's mid-range attack with a forward lunge and returns to idle.
function attack.max_mid_range_attack()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 200 then
		action.play_motion("中距離攻撃", -1, 6)
		action.set_program_value(program_value + 1)
	end
	if program_value == 201 then
		progress = action.get_motion_progress() or progress
		if progress > vm.f32(0.3) and progress < vm.f32(0.4) then
			action.set_move_impulse(6.0, 0.0, 12)
		end
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
			timing.wait_frames(6)
		end
		return
	end
end

--- Runs Monica's charge loop and charged attack state machine.
function attack.monica_charge_attack()
	local is_attack_button_held: s32 = 0
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	program_value = action.get_program_value() or program_value
	is_attack_button_held = action.get_button_state_2(56) or is_attack_button_held
	if program_value == 1200 then
		update_charge_windup(is_attack_button_held)
		return
	end
	if program_value == 1201 then
		if is_attack_button_held == 0 then
			action.set_invulnerable_time(release_protection)
			action.play_motion("ため攻撃", -1, 6)
			action.create_effect_1("モニカ溜め攻撃")
			action.set_program_value(program_value + 1)
		else
			action.run_charge_movement()
		end
		return
	end
	if program_value == 1202 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		if progress >= vm.f32(0.12) and progress < vm.f32(0.626) then
			action.set_move_impulse(0.6, 0.0, 1)
		end
		if progress >= vm.f32(0.626) and progress < vm.f32(0.67) then
			action.shake_camera(6.0, 20)
		end
		if motion_status == 4 then
			action.set_program_value(0)
			timing.wait_frames(2)
		end
		return
	end
end

--- Runs Monica's mid-range attack with a forward lunge and returns to idle.
function attack.monica_mid_range_attack()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 200 then
		action.play_motion("中距離攻撃", -1, 6)
		action.set_program_value(program_value + 1)
	end
	if program_value == 201 then
		progress = action.get_motion_progress() or progress
		if progress >= vm.f32(0.137) and progress < vm.f32(0.495) then
			action.set_move_impulse(6.0, 0.0, 1)
		end
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Plays Monica's sword attack against a downed enemy and returns to idle when it ends.
function attack.monica_slash_downed_enemy()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 300 then
		action.play_motion("ダウン･剣", -1, 6)
		action.set_program_value(program_value + 1)
	end
	if program_value == 301 then
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
			timing.wait_frames(3)
		end
		return
	end
end

--- Runs Monica's five-hit sword combo state machine with per-hit lunge and chain windows.
function attack.monica_sword_combo_a()
	local has_button_history: s32 = 0
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	local charge_steps: s32 = 0
	local stick_alignment: f32 = 0
	program_value = action.get_program_value() or program_value
	if vm.step_fraction() < 1 then
		action.set_move_impulse(0.0, 0.0, 0)
	end
	if program_value == 100 then
		action.play_motion("5剣1", -1, 6)
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.26), vm.f32(0.45), 1.2)
		timing.sword_impulse(progress, vm.f32(0.6), 1.0, 0.92)
		charge_steps = action.get_charge_steps() or charge_steps
		if charge_steps > 10 then
			action.reset_charge_steps()
			action.set_program_value(1200)
			return
		end
		if timing.sword_chain_window(progress, vm.f32(0.45), vm.f32(0.63)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣2", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 101 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.238), vm.f32(0.418), 1.5)
		if timing.sword_chain_window(progress, vm.f32(0.38), vm.f32(0.58)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				stick_alignment = action.get_stick_facing_alignment() or stick_alignment
				if stick_alignment > vm.f32(0.6) then
					action.play_motion("ふっとばし", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(105)
				else
					action.play_motion("5剣3", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(program_value + 1)
					action.reset_button_history()
					action.set_murderous(0, 3)
				end
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 102 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.39), vm.f32(0.53), 2.5)
		timing.sword_impulse(progress, vm.f32(0.64), 1.0, -0.919)
		if timing.sword_chain_window(progress, vm.f32(0.51), vm.f32(0.64)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣4", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 103 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.35), vm.f32(0.55), 2.0)
		if timing.sword_chain_window(progress, 0.5, vm.f32(0.7)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣5", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 104 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.28), vm.f32(0.45), 1.5)
		timing.sword_impulse(progress, vm.f32(0.609), 1.0, 0.57)
		if timing.sword_chain_window(progress, vm.f32(0.48), vm.f32(0.64)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣6", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 105 then
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.14), vm.f32(0.45), 2.2)
		timing.sword_impulse(progress, vm.f32(0.66), 1.0, 0.825)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
	if program_value == 105 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.1), vm.f32(0.4), 1.5)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Runs Monica's five-hit sword combo state machine with per-hit lunge and chain windows.
function attack.monica_sword_combo_b()
	local has_button_history: s32 = 0
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	local charge_steps: s32 = 0
	local stick_alignment: f32 = 0
	program_value = action.get_program_value() or program_value
	if vm.step_fraction() < 1 then
		action.set_move_impulse(0.0, 0.0, 0)
	end
	if program_value == 100 then
		action.play_motion("5剣1", -1, 6)
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, 0.0, vm.f32(0.38), 1.2)
		timing.sword_impulse(progress, vm.f32(0.65), 1.0, 0.92)
		charge_steps = action.get_charge_steps() or charge_steps
		if charge_steps > 10 then
			action.reset_charge_steps()
			action.set_program_value(1200)
			return
		end
		if timing.sword_chain_window(progress, 0.5, vm.f32(0.65)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣2", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 101 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, 0.0, vm.f32(0.19), 1.0)
		if timing.sword_chain_window(progress, vm.f32(0.39), vm.f32(0.51)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				stick_alignment = action.get_stick_facing_alignment() or stick_alignment
				if stick_alignment > vm.f32(0.6) then
					action.play_motion("ふっとばし", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(105)
				else
					action.play_motion("5剣3", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(program_value + 1)
					action.reset_button_history()
					action.set_murderous(0, 3)
				end
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 102 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, 0.0, vm.f32(0.35), 1.5)
		timing.sword_impulse(progress, vm.f32(0.63), 1.0, -0.919)
		if timing.sword_chain_window(progress, 0.5, vm.f32(0.66)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣4", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 103 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, 0.0, vm.f32(0.36), 1.1)
		timing.sword_impulse(progress, vm.f32(0.37), 0.5, 1.4)
		timing.sword_impulse(progress, vm.f32(0.6), 1.0, 0.825)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
	if program_value == 105 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.22), vm.f32(0.56), 2.5)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Runs Monica's five-hit sword combo state machine with per-hit lunge and chain windows.
function attack.monica_sword_combo_c()
	local has_button_history: s32 = 0
	local motion_status: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	local charge_steps: s32 = 0
	local stick_alignment: f32 = 0
	program_value = action.get_program_value() or program_value
	if vm.step_fraction() < 1 then
		action.set_move_impulse(0.0, 0.0, 0)
	end
	if program_value == 100 then
		action.play_motion("5剣1", -1, 6)
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.309), vm.f32(0.394), 4.75)
		timing.sword_impulse(progress, vm.f32(0.647), 1.0, 0.92)
		charge_steps = action.get_charge_steps() or charge_steps
		if charge_steps > 10 then
			action.reset_charge_steps()
			action.set_program_value(1200)
			return
		end
		if timing.sword_chain_window(progress, 0.5, vm.f32(0.562)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣2", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 101 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.238), vm.f32(0.418), 2.56)
		if timing.sword_chain_window(progress, vm.f32(0.476), vm.f32(0.529)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				stick_alignment = action.get_stick_facing_alignment() or stick_alignment
				if stick_alignment > vm.f32(0.6) then
					action.play_motion("ふっとばし", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(105)
				else
					action.play_motion("5剣3", -1, 6)
					action.turn_toward_target(40.0, 2.0)
					action.set_program_value(program_value + 1)
					action.reset_button_history()
					action.set_murderous(0, 3)
				end
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 102 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.27), vm.f32(0.33), 3.89)
		timing.sword_impulse(progress, vm.f32(0.54), 1.0, -0.919)
		if timing.sword_chain_window(progress, vm.f32(0.51), vm.f32(0.57)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣4", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 103 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.291), vm.f32(0.423), 2.25)
		timing.sword_impulse(progress, vm.f32(0.609), 1.0, 0.57)
		if timing.sword_chain_window(progress, vm.f32(0.58), vm.f32(0.609)) then
			has_button_history = action.get_button_history() or has_button_history
			if has_button_history ~= 0 then
				action.play_motion("5剣5", -1, 6)
				action.turn_toward_target(40.0, 2.0)
				action.set_program_value(program_value + 1)
				action.reset_button_history()
				action.set_murderous(0, 3)
			end
		else
			motion_status = action.get_motion_status() or motion_status
			if motion_status == 4 then
				action.set_program_value(0)
			end
		end
		return
	end
	if program_value == 104 then
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, vm.f32(0.225), vm.f32(0.637), 1.8)
		timing.sword_impulse(progress, 0.75, 1.0, 0.825)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
	if program_value == 105 then
		motion_status = action.get_motion_status() or motion_status
		progress = action.get_motion_progress() or progress
		timing.sample_sword_motion(program_value, progress)
		timing.sword_impulse(progress, 0.0, vm.f32(0.6), 2.5)
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Plays the first basic attack and returns to idle when it ends.
function attack.run_first_attack()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 100 then
		action.play_motion("攻撃１", -1, 6)
		vm.wait()
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Plays the second basic attack and returns to idle when it ends.
function attack.run_second_attack()
	local motion_status: s32 = 0
	local program_value: s32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 200 then
		action.play_motion("攻撃２", -1, 6)
		vm.wait()
		motion_status = action.get_motion_status() or motion_status
		if motion_status == 4 then
			action.set_program_value(0)
		end
		return
	end
end

--- Plays the item throw motion and releases the held item at the right point of the motion.
function attack.throw_item()
	local is_finished: s32 = 0
	local program_value: s32 = 0
	local progress: f32 = 0
	program_value = action.get_program_value() or program_value
	if program_value == 1000 then
		action.play_motion("アイテム投げ", -1, 6)
		action.set_program_value(program_value + 1)
	end
	if program_value == 1001 then
		progress = action.get_motion_progress() or progress
		if progress >= vm.f32(0.45) and progress < 0.5 then
			action.throw_held_item()
		end
		is_finished = vm.float_bits(action.is_motion_finished()) or is_finished
		if is_finished ~= 0 then
			action.set_program_value(0)
		end
	end
end

return attack
