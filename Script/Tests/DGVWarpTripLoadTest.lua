-- Loads Scenarios/Tests/DGVWarpTripRoundtrip.scn (saved by DGVWarpTripTest with TR on its way to Mars): the trip goes on,
-- and ends as if nothing had been.
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, near, ch, w = L.check, L.near, L.ch, L.w

L.run("DGVWarpTripLoadTest", function ()
	local R = vessel.get_interface("TR")
	local f = io.open("DGVWarpTrip.values")
	local x, y, z, burn, height, left, energy = f:read("*n", "*n", "*n", "*n", "*n", "*n", "*n"); f:close()
	proc.wait_frames(2)
	check("goes on", w(R, "phase") == 2 and w(R, "state") == 10 and near(w(R, "left"), left, 1), string.format("%.1f s left, was %.1f", w(R, "left"), left))
	check("charge", near(ch(R, "sys:acc:warp"), energy, 0.001), string.format("%.3f", energy))
	local t0 = oapi.get_simtime()
	while w(R, "phase") == 2 and oapi.get_simtime() - t0 < 300 do proc.wait_frames(1) end
	check("there", w(R, "arrived") == 1, string.format("after %.1f s", oapi.get_simtime() - t0))
	check("velocity", L.apart(L.sunvel(R), {x = x, y = y, z = z}) < 2, string.format("%.3f m/s off", L.apart(L.sunvel(R), {x = x, y = y, z = z})))
	oapi.set_tacc(10)
	local h, b = L.pass(R, "Mars", 2000)
	check("mars", near(h, height, 0.05 * height + 10e3) and near(b, burn, 0.02 * burn), string.format("%.0f km, burn %.0f m/s (said %.0f km, %.0f m/s)", h / 1000, b, height / 1000, burn))
end)
