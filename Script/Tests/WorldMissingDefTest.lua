-- [basebuilder] A save naming a design snapshot the world does not have:
-- that ship is left out (and named), the others load.
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldMissingDefTest")
T.run(function()
	proc.wait_frames(2)
	T.check("OthersLoad", vessel.get_interface("GL-01") ~= nil, "the DG is there")
	T.check("LeftOut", oapi.get_objhandle("WS-1") == nil, "WS-1 not loaded")
	local sk = oapi.world_skipped()
	T.check("SkippedListed", #sk == 1 and sk[1] == "WS-1", "skipped: " .. table.concat(sk, ", "))
end)
