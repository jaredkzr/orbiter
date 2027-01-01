-- Loads Scenarios/Tests/DGVWarpTurnRoundtrip.scn (saved by DGVWarpTripTest: TR at Mars with its burn not yet planned, TE just
-- engaged and turning into the course for the Moon): both know where they are going.
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, near, ch, w = L.check, L.near, L.ch, L.w

L.run("DGVWarpTurnLoadTest", function ()
	local R, E = vessel.get_interface("TR"), vessel.get_interface("TE")
	local f = io.open("DGVWarpTurn.values")
	local burn, left = f:read("*n", "*n"); f:close()
	proc.wait_frames(2)
	check("arrived", w(R, "arrived") == 1 and w(R, "phase") == 0 and w(R, "pass_ahead") == 1, "at Mars, the lowest point ahead")
	check("burn", R:do_action("warp_burn") and R:get_maneuvernodecount() == 1, "planned after the load")
	local d = R:get_maneuvernode(0).dv
	check("size", near(vec.length(d), burn, 0.02 * burn), string.format("%.0f m/s, said %.0f", vec.length(d), burn))
	check("turning", w(E, "phase") == 1 and near(w(E, "left"), left, 2), string.format("%.1f s left, was %.1f", w(E, "left"), left))
	oapi.set_focusobject(E:get_handle())
	local t0 = oapi.get_simtime()
	repeat proc.wait_frames(1) until w(E, "phase") ~= 1 or oapi.get_simtime() - t0 > 60
	check("goes", w(E, "phase") == 2, string.format("under way after %.1f s", oapi.get_simtime() - t0))
	oapi.set_tacc(10)
	repeat proc.wait_frames(1) until w(E, "phase") == 0 or oapi.get_simtime() - t0 > 200
	check("there", w(E, "arrived") == 1 and near(oapi.get_simtime() - t0, left, 3), string.format("after %.1f s", oapi.get_simtime() - t0))
end)
