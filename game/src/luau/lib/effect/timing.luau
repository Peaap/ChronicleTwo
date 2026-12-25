--!strict
--- Frame-based waiting for effect scripts.

local vm = require("@lib/vm")

local timing = {}

--- Waits for the given number of frames.
function timing.wait_frames(frames: s32)
	local elapsed = 0
	while elapsed < frames do
		vm.wait(nil, true)
		elapsed += vm.step_fraction()
	end
end

return timing
