-- [basebuilder] Loads Scenarios/Tests/BaseEditRoundtrip.scn (written by
-- Script/Tests/BaseEditSaveTest.lua): the edits are there - the new base
-- with its pad and office, the ship landed on its pad, Brighton Beach with
-- an object fewer (and still a stock base), Olympus gone.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditLoadTest")

T.run(function()
	proc.wait_frames(5)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local f = io.open("Script/Tests/BaseEditRoundtrip.txt"); local nb = tonumber(f:read("*a")); f:close()
	local hb = B.base("Saved Base")
	local objs = oapi.base_objects(hM, "Saved Base") or {}
	T.check("Base", hb ~= nil and #objs == 2 and oapi.get_basepadcount(hb) == 1, "the new base, 2 objects (" .. #objs .. ")")
	local st = v:get_status(2)
	T.check("Ship", v:get_flightstatus() % 2 == 1 and st.base == hb and st.port == 0, "landed on its pad")
	T.check("Brighton", #oapi.base_objects(hM, "Brighton Beach") == nb, "Brighton Beach has " .. nb .. " objects")
	local okr, errr = oapi.base_rename(hM, "Brighton Beach", "Brighton Two")
	T.check("StillStock", not okr and errr and errr:find("stock") ~= nil, "edited and reloaded, still a stock base: " .. tostring(errr))
	T.check("Olympus", oapi.get_basebyname(oapi.get_objhandle("Mars"), "Olympus") == nil, "Olympus gone")
end)
