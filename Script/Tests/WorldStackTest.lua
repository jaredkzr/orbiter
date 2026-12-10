-- [basebuilder] A staged Creator ship in a world (TestWorlds/WStack, from
-- Tests/Worlds/Templates; its snapshot from StackSnapshot.cmake): its
-- stages (member classes, StackRocket/S1) are part of the ship's design -
-- made from the world's snapshot of it (the first stage 24 m there, 18 m in
-- TestVessels/), and a save lists the ship's design once, not its stages.
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldStackTest")

T.run(function()
	proc.wait_frames(2)
	local dir = oapi.world_dir()
	T.check("InWorld", dir:find("TestWorlds/WStack$") ~= nil, "world dir " .. dir)
	local s1
	for i = 0, vessel.get_count() - 1 do
		local v = vessel.get_interface(vessel.get_handle(i))
		if v:get_classname() == "StackRocket/S1" then s1 = v end
	end
	T.check("StageMade", s1 ~= nil, "the first stage is made")
	local size = s1 and s1:get_size() or 0
	T.check("StageFromSnapshot", math.abs(size - 24) < 0.01, "first stage size " .. size .. " (snapshot 24, TestVessels 18)")

	local q = oapi.world_save("quick")
	local s = q and C.read(q) or ""
	T.check("ShipListed", s:find("SHIP StackRocket 00000000000000aa") ~= nil, "the ship's design, as loaded")
	T.check("StagesNotListed", s:find("SHIP StackRocket/") == nil, "its stages are part of it")
	T.check("StageSaved", s:find("StackRocket/S1") ~= nil, "the stage itself is saved")
end)
