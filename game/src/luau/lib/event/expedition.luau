--!strict
local vm = require("@lib/vm")
local message = vm.module("@lib/event/message")
local expedition = {}

local mineSlot = 36

-- The host exposes data and policy results, never executable pack scripts.
local function field(key: string): string
	return event.expedition("text." .. key, 0, 0)
end

local function coordinate(index: number): number
	return tonumber(event.expedition("coordinate", index, 0)) or 0
end

local function place(slot: s32, x: f32, height: f32, z: f32)
	local model = event.expedition("model", 0, 0)
	if model == "" then return end
	event.load_character(5, model, "info", slot)
	event.set_character_position(slot, x, height, z)
	event.set_character_rotation(slot, 0.0, 3.1415927, 0.0)
	event.set_character_motion(slot, "立ち", 4)
	event.set_local_event_counter(slot, 35)
	event.set_scene_character_number(slot, 35)
	event.set_character_active(slot)
end

function expedition.spawn(slot: s32, height: f32)
	local chapter = event.get_chapter() or 0
	-- Both trains number passenger cars from the engine, starting at one.
	if event.expedition("train", chapter, event.get_save_counter(0) or 0) == "yes" then
		place(slot, coordinate(0), height + coordinate(1), coordinate(2))
	end
end

function expedition.spawnAtMine()
	if event.expedition("mine", event.get_chapter() or 0, event.get_save_flag(800) or 0) == "yes" then
		-- Keep the approach to Palm Brinks event 290 clear.
		event.assign_memory_stack(5)
		place(mineSlot, coordinate(3), coordinate(4), coordinate(5))
	end
end

local function choose(lines: {string}, title: string?): number
	local top = if title then 1 else 0
	local heading = if title then title .. "\n" else ""
	event.set_message_window_mode(0, 8)
	event.set_message_window_option(0, 0, 0)
	event.open_message_window_2(0, heading .. table.concat(lines, "\n"))
	event.set_message_selection_top_line(0, top)
	return message.ask_choice(0, -1, 8, 0, 0, #lines, top) - top
end

local eyes: {[string]: string} = {
	dry = "flat", doubt = "flat", ledger = "read", stern = "rest",
	warm = "soft", shy = "soft", nod = "rest",
}

local function relax(slot: s32)
	event.set_character_texture_animation(slot, 0)
	event.set_character_texture_animation(slot, 1, "rest")
	event.set_character_texture_animation(slot, 1, "quiet")
	event.set_character_motion(slot, "立ち", 0)
end

local function say(slot: s32, key: string, ...: string)
	local pose = event.expedition("pose." .. key, 0, 0)
	local args = {...}
	local text = string.gsub(field(key), "{(%d)}", function(n: string): string
		return args[tonumber(n) or 0] or ""
	end)
	event.set_character_texture_animation(slot, 0)
	event.set_character_texture_animation(slot, 1, eyes[pose])
	event.set_character_texture_animation(slot, 1, "speak")
	event.set_character_motion(slot, pose, 2) -- hold the last pose while the player reads
	event.set_message_window_mode(0, 8)
	event.set_message_window_option(0, 0, 0)
	event.open_message_window_2(0, text)
	message.show(0, -1, 8, 0, 0)
	relax(slot)
end

local function pick(slot: s32, op: string): number
	local ids: {number} = {}
	local labels: {string} = {}
	for id = 1, 25 do
		local name = event.expedition(op, id, 0)
		if name ~= "" then
			table.insert(ids, id)
			table.insert(labels, name)
		end
	end
	if #ids == 0 then
		say(slot, if op == "idle" then "nobody" else "empty")
		return 0
	end
	local first = 1
	while true do
		local lines = {}
		for i = first, math.min(first + 3, #ids) do table.insert(lines, labels[i]) end
		if #ids > 4 then table.insert(lines, field("next")) end
		local index = choose(lines)
		if index < 0 then return 0 end
		if #ids <= 4 or index < #lines - 1 then return ids[first + index] end
		first = if first + 4 > #ids then 1 else first + 4
	end
end

local function report()
	local standby, away, pending = 0, 0, 0
	local returned = ""
	for id = 1, 25 do
		local left = event.expedition("away", id, 0)
		if left == "0" then
			pending += 1
			if returned == "" then returned = event.expedition("name", id, 0) end
		elseif left ~= "" then
			away += 1
		elseif event.expedition("idle", id, 0) ~= "" then
			standby += 1
		end
	end
	return standby, away, pending, returned
end

local function greet(slot: s32)
	local special = tonumber(event.expedition("greeting", 0, 0)) or 0
	if special == 1 then
		say(slot, "intro")
		say(slot, "welcome")
	elseif special == 2 then
		say(slot, "five")
	elseif special == 3 then
		say(slot, "fifteen")
	else
		local standby, away, pending, name = report()
		if pending > 0 then
			say(slot, "returned", name)
		elseif standby == 0 then
			say(slot, "busy")
		elseif away > 0 then
			say(slot, "away", tostring(away))
		else
			say(slot, "idle")
		end
	end
	if special > 0 then event.expedition("heard", special, 0) end
end

local function rewards(job: number): {string}
	local options = {}
	for index = 0, 2 do
		local label = event.expedition("option", job, index)
		if label ~= "" then table.insert(options, label) end
	end
	return options
end

local function dispatch(slot: s32)
	if event.expedition("capacity", 0, 0) == "full" then
		say(slot, "capacity")
		return
	end
	local standby = report()
	if standby == 0 then
		say(slot, "nobody")
		return
	end
	say(slot, "pick")
	local id = pick(slot, "idle")
	if id == 0 then return end
	local jobs = {}
	local offers = {}
	for index = 0, 4 do
		local job = tonumber(event.expedition("offer", 0, index))
		if job then
			table.insert(offers, job)
			table.insert(jobs, event.expedition("job", 0, job))
		end
	end
	local index = choose(jobs, field("board"))
	if index < 0 or index >= #jobs then return end
	local job = offers[index + 1]
	local name = event.expedition("idle", id, 0)
	local floors = event.expedition("duration", 0, job)
	say(slot, "confirm", name, floors)
	local preview = if job == 7 then field("random") else jobs[index + 1]
	if choose({field("send"), field("cancel")}, preview) ~= 0 then return end
	if event.expedition("send", id, job) ~= "sent" then
		say(slot, "unavailable")
		return
	end
	if slot ~= mineSlot then
		for passenger = 8, slot - 1 do
			if event.get_local_event_counter(passenger) == id then
				event.set_character_active(0, passenger)
			end
		end
	end
	say(slot, "sent")
end

local function collect(slot: s32)
	local id = pick(slot, "status")
	if id == 0 then return end
	local left = event.expedition("away", id, 0)
	if left == "1" then
		say(slot, "one")
	elseif left ~= "0" then
		say(slot, "remaining", left)
	else
		local name = event.expedition("name", id, 0)
		local job = tonumber(event.expedition("route", id, 0))
		if not job then return end
		local options = rewards(job)
		local choice = if #options > 1 then choose(options, field("choose")) else 0
		if choice < 0 or choice >= #options then return end
		local reward = event.expedition("collect", id, choice)
		if reward == "full" then
			say(slot, "full")
		elseif reward ~= "" then
			say(slot, "reward", reward, name)
		end
	end
end

local function partyReport(slot: s32)
	local standby, away, pending = report()
	local bonus = event.expedition("bonus", 0, 0)
	say(slot, "report", bonus, tostring(standby), tostring(away), tostring(pending))
	if pending > 0 then
		say(slot, "pending")
	elseif bonus == "0" then
		say(slot, "zero")
	end
end

function expedition.talk(slot: s32)
	event.initialize_event()
	if slot ~= mineSlot then event.set_message_window_option(1, 10, 0) end
	event.set_character_active(0, 0)
	local x, base, z = event.get_character_position(slot)
	event.set_camera_position((x or 0) + 10, (base or 0) + 22, (z or 95) - 67)
	event.set_camera_look_at((x or 0) + 19, (base or 0) + 17, z or 95)
	event.step_camera(1)
	greet(slot)
	while true do
		local action = choose({field("dispatch"), field("collect"), field("status"), field("goodbye")})
		if action == 0 then
			dispatch(slot)
		elseif action == 1 then
			collect(slot)
		elseif action == 2 then
			partyReport(slot)
		else
			if action == 3 then
				local _, away = report()
				say(slot, if away > 0 then "out" else "bye")
			end
			break
		end
	end
	event.set_character_active(1, 0)
	event.reset_follow_camera(1)
	if slot ~= mineSlot then event.set_message_window_option(1, 10, 128) end
	event.finish_event()
end

function expedition.talkAtMine(): boolean
	if event.get_triggered_event_data_2(13) ~= mineSlot or event.expedition("mine", event.get_chapter() or 0, event.get_save_flag(800) or 0) ~= "yes" then return false end
	if event.get_local_event_counter(mineSlot) ~= 35 then return false end
	expedition.talk(mineSlot)
	return true
end

return expedition
