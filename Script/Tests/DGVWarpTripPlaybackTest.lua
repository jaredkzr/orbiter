-- Plays back Flights/DGVWarpTrip (recorded by DGVWarpTripRecordTest): the ship is where it was, its trip shown as it was.
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, w = L.check, L.w

L.run("DGVWarpTripPlaybackTest", function ()
	local v = vessel.get_interface("RM")
	local f = io.open("DGVWarpTrip.record")
	local t0, bad, far, left = oapi.get_simtime(), 0, 0, 0
	for i = 1, 65 do
		local t, phase, x, y, z, rest = f:read("*n", "*n", "*n", "*n", "*n", "*n")
		proc.wait_simdt(t - (oapi.get_simtime() - t0))
		local p = v:get_relativepos(oapi.get_objhandle("Moon"))
		local off = L.apart(p, {x = x, y = y, z = z}) / vec.length(p)
		if w(v, "phase") ~= phase then bad = bad + 1; L.log(string.format("at %.0f s: phase %d, was %d", t, w(v, "phase"), phase)) end
		if off > far then far = off; L.log(string.format("at %.0f s: %.4f of its distance off", t, off)) end
		left = math.max(left, math.abs(w(v, "left") - rest))
	end
	f:close()
	check("phases", bad <= 1, string.format("%d of 65 other than recorded", bad))
	check("way", far < 0.02, string.format("within %.4f of the distance to the Moon", far))
	check("time left", left < 1.5, string.format("within %.1f s", left))
	check("arrived", w(v, "arrived") == 1 and w(v, "state") ~= 10, "")
end)
