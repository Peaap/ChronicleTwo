--!strict
local vm = require("@lib/vm")
local message = require("@lib/event/message")
local plus = {}

function plus.offer(): boolean
	-- A running game can pick up updated scripts before the launcher replaces its executable.
	if not vmhost.can_offer_plus or not vmhost.can_offer_plus() then
		return false
	end
	vm.skip_end()
	local question = "Create a New Game+ file?\nYour original save will stay unchanged."
	while true do
		event.set_message_window_mode(0, 5)
		event.set_message_selection_top_line(0, 0)
		event.open_message_window_2(0, question)
		if message.ask_choice(0, -1, 8, 0, 0, 2, 1) ~= 0 then
			return true
		end
		local slot = vmhost.create_plus()
		if slot > 0 then
			event.set_message_window_mode(0, 4)
			event.open_message_window_2(0, "New Game+ saved to File " .. tostring(slot) .. ".\nSelect it from Continue to begin.")
			message.show_and_wait(0, -1, 8, 0, 0)
			return true
		end
		question = "Could not save New Game+.\nTry again?"
	end
end

return plus
