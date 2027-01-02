-- A trip on the DeltaGlider V's warp drive recorded (Scenarios/Tests/DGVWarpTripRecordTest.scn): RM to the Moon; where it is
-- and how it stands goes to DGVWarpTrip.record, every two seconds.
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, w = L.check, L.w

L.run("DGVWarpTripRecordTest", function ()
	local v = vessel.get_interface("RM")
	proc.wait_frames(2)
	local t0 = oapi.get_simtime()
	check("recorder", oapi.set_recorder(true, "DGVWarpTrip"), "recording")
	proc.wait_simdt(1)
	check("engage", v:do_action("toggle:wd_go"), "to the Moon")
	local f = io.open("DGVWarpTrip.record", "w")
	for t = 2, 130, 2 do
		proc.wait_simdt(t - (oapi.get_simtime() - t0))
		local p = v:get_relativepos(oapi.get_objhandle("Moon"))
		f:write(string.format("%.6f %d %.3f %.3f %.3f %.1f\n", oapi.get_simtime() - t0, w(v, "phase"), p.x, p.y, p.z, w(v, "left")))
	end
	f:close()
	check("there", w(v, "arrived") == 1, "")
	check("recorder", oapi.set_recorder(false), "stopped")
	f = io.open("Flights/DGVWarpTrip/RM.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	check("events", s:find("WARP 1 Moon") and s:find("WARP 2 Moon") and s:find("WARP 0 Moon"), "the trip's beginning, its way and its end recorded")
	local fn, n = "Scenarios/Playback/DGVWarpTrip.scn"
	f = io.open(fn)
	local scn = f:read("*a"); f:close()
	scn, n = scn:gsub("Script Tests/DGVWarpTripRecordTest", "Script Tests/DGVWarpTripPlaybackTest", 1)
	f = io.open(fn, "w"); f:write(scn); f:close()
	check("playback", n == 1, "made the playback test's scenario")
end)
