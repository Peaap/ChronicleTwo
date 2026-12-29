-- Run with luau-harness <scripts_root> tools/luau/finny_prize_test.luau
-- Exercise the six actual ceremony scripts with deterministic host and inventory calls.
local vm = require("@lib/vm")
local noop = function() end
local empty = setmetatable({}, {__index = function() return noop end})
local language, rank, count, selected, prompts, grants, shown, resolved, npc
local ids = {183, 184, 175, 176}
local function check(item, amount)
    local exchange = rank == 0 and count > 0 and ids[selected]
    assert(item == (exchange or 61))
    assert(amount == (exchange and count or 1))
end
event = setmetatable({
    get_gyorace_value = function(mode)
        if mode == 1 then return rank end
        if mode == 2 then return 0 end
        if mode == 3 then return 2 end
        if mode == 4 then return 61, 1 end
    end,
    get_language = function() return language end,
    get_random_number_int = function() npc += 1 return npc end,
    finny_crystal_count = function() return count end,
    add_inventory_item = function(item, amount)
        check(item, amount)
        grants += 1
    end,
}, {__index = empty})
local message = setmetatable({
    ask_choice = function(_, _, _, _, _, size, default)
        assert(size == 5 and default == 0)
        prompts += 1
        return selected
    end,
}, {__index = empty})
vm.module = function(path)
    if path == "@lib/event/message" then return message end
    return empty
end
local minigame = require("@lib/event/minigame")
local function show(_, place, item, amount)
    assert(place == rank + 1)
    check(item, amount)
    shown += 1
end
minigame.show_tournament_prize = show
minigame.show_tournament_prize_with_variant = show
local original = require
require = function(path)
    if path == "@lib/vm" then return vm end
    if path == "@lib/event/minigame" then return minigame end
    if path == "@lib/event/message" then return message end
    if path == "@lib/event/inventory" then
        local function overflow() resolved += 1 end
        return {resolve_overflow_alt = overflow, resolve_overflow = overflow}
    end
    return empty
end
local tests = 0
for lang = 0, 5 do
    language = lang
    local host = original("map/i/i03/h04/i03h04" .. (lang == 0 and "" or "_" .. lang))
    for pos = 0, 3 do
        for _, quantity in {0, 3, 4, 5, 6} do
            for choice = -1, 4 do
                rank, count, selected = pos, quantity, choice
                prompts, grants, shown, resolved, npc = 0, 0, 0, 0, 0
                host[502]()
                local expected = pos < 3 and 1 or 0
                assert(prompts == (pos == 0 and count > 0 and 1 or 0))
                assert(grants == expected and shown == expected and resolved == expected)
                tests += 1
            end
        end
    end
end
print(tests, "Finny Frenzy ceremony checks passed")
