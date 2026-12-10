-- [basebuilder] A world session loaded from an autosave (TestWorlds/WRoot,
-- from Tests/Worlds/Templates): the timed autosaves rotate the older ones
-- out, but never the save the session was loaded from - Restart goes back
-- to it.
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldRestartTest")

T.run(function()
	proc.wait_frames(2)
	local dir = oapi.world_dir()
	T.check("InWorld", dir:find("TestWorlds/WRoot$") ~= nil, "world dir " .. dir)
	-- autosaves every 0.01 min (ORBITER_WORLD_AUTOSAVE_MIN): 2.. on past 7
	local t0 = os.time()
	while os.time() - t0 < 30 do
		local a = C.autosaves(dir)
		if #a > 0 and a[#a] >= 8 then break end
		proc.wait_frames(1)
	end
	local a = C.autosaves(dir)
	T.check("Rotated", #a > 0 and a[#a] >= 8, "newest autosave " .. tostring(a[#a]))
	T.check("RootKept", C.exists(dir .. "/Saves/autosave-0001.scn"), "the save the session was loaded from is kept")
	T.check("NewestFive", #a == 6 and a[2] == a[#a] - 4, "kept: " .. table.concat(a, ","))
end)
