-- [basebuilder] A world save flies the design it was saved with: the
-- snapshot in TestWorlds/WSnap/ShipDefs (size 7) and not TestVessels'
-- current WorldShip (size 3.5).
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldSnapshotTest")
T.run(function()
	proc.wait_frames(2)
	local v = vessel.get_interface("WS-1")
	local size = v and v:get_size() or -1
	T.check("UsesSnapshot", math.abs(size - 7.0) < 1e-6, "size " .. size)
	local g = vessel.get_interface("GL-01")
	T.check("StockLoaded", g ~= nil, "the DG is there")
	T.check("NothingSkipped", #oapi.world_skipped() == 0, "no ship left out")
end)
