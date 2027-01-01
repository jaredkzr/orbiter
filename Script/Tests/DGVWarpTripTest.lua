-- The DeltaGlider V's warp drive takes ships from a low Earth orbit (Scenarios/Tests/DGVWarpTripTest.scn): TM to the Moon,
-- TR to Mars; the velocity each has relative to the Sun is the one it set off with, and it comes past its target as the
-- plan said, for the burn the plan said. TD lets go on the way and sets off again; of TT a part breaks off on the way; TE has
-- charge for the Moon, not for Mars. TR is saved under way for DGVWarpTripLoadTest, and once there, with TE turning into the
-- course, for DGVWarpTurnLoadTest. (Their burns flown: DGVWarpArrivalTest.)
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, near, ch, w, log = L.check, L.near, L.ch, L.w, L.log

L.run("DGVWarpTripTest", function ()
	local M, R, D, T, E = vessel.get_interface("TM"), vessel.get_interface("TR"), vessel.get_interface("TD"), vessel.get_interface("TT"), vessel.get_interface("TE")
	for _, v in ipairs({R, D, T, E, M}) do oapi.set_focusobject(v:get_handle()); proc.wait_simdt(0.5) end
	check("no target", not M:do_action("toggle:wd_go") and w(M, "phase") == 0, "nowhere to go")
	check("targets", not M:do_action("warp_target:Sun") and not M:do_action("warp_target:Nowhere") and M:do_action("warp_target:Moon") and R:do_action("warp_target:Mars"), "planets and moons")
	D:do_action("warp_target:Mars"); T:do_action("warp_target:Mars"); E:do_action("warp_target:Mars")
	check("field first", not M:do_action("toggle:wd_go") and w(M, "phase") == 0, "not without the field")
	for _, v in ipairs({M, R, D, T}) do v:do_action("toggle:wd_field") end
	proc.wait_simdt(21)
	check("field", w(M, "field") == 1 and w(R, "field") == 1, "up")
	local plan = {}
	for _, v in ipairs({M, R}) do
		local p = {}
		for _, n in ipairs({"time", "burn", "height", "pass_height", "pass", "dv", "best_in", "best_burn"}) do p[n] = w(v, n) end
		plan[v] = p
		log(string.format("%s: %.0f s, burn %.0f m/s of %.0f left at %.0f km, %.0f s after the drop-out; best %.0f m/s in %.0f s", v:get_name(), p.time, p.burn, p.dv, p.height / 1000, p.pass, p.best_burn, p.best_in))
	end
	check("plan", near(plan[M].time, 85, 25) and near(plan[R].time, 195, 40) and plan[M].burn > 500 and plan[R].burn > 2000, "times and burns to be had")
	check("charge for it", not E:do_action("toggle:wd_go") and w(E, "phase") == 0, string.format("%.0f MJ are too few for Mars", 100 * ch(E, "sys:acc:warp")))
	E:do_action("warp_target:Moon")
	check("the Moon", w(E, "can_go") == 1, "near enough")
	for _, v in ipairs({M, R, D, T}) do check("engage", v:do_action("toggle:wd_go"), v:get_name()) end
	proc.wait_frames(2)
	check("phase", w(M, "phase") == 1 and w(M, "state") == 10, "turning into the course")

	local kept, done, gone, t0 = {}, {}, {}, oapi.get_simtime()
	local dropped, torn, saved, worst, top, back = false, false, false, 0, 0, 0
	while oapi.get_simtime() - t0 < 320 and not (done[M] and done[R] and done[D]) do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		for _, v in ipairs({M, R, D, T}) do
			local p = w(v, "phase")
			if p == 2 and not kept[v] then kept[v] = L.sunvel(v) end
			if p == 2 then worst = math.max(worst, L.apart(L.sunvel(v), kept[v])) end
			if p == 0 and kept[v] and not done[v] then
				done[v], gone[v] = t, L.apart(L.sunvel(v), kept[v])
				log(string.format("%s let go after %.1f s, %.0f km from its target, %.3f m/s off", v:get_name(), t, w(v, "distance") / 1000, gone[v]))
			end
		end
		top = math.max(top, w(R, "speed"))
		if t > 60 and not dropped then
			dropped = true
			check("drop", D:do_action("toggle:wd_go") and w(D, "phase") == 0 and w(D, "arrived") == 0 and w(D, "field") == 1, "let go by the pilot, the field still up")
			proc.wait_simdt(2)
			check("coast", L.apart(L.sunvel(D), kept[D]) < 1, string.format("%.3f m/s off", L.apart(L.sunvel(D), kept[D])))
			check("again", D:do_action("toggle:wd_go") and w(D, "phase") > 0, "and on")
			kept[D], done[D] = nil, nil
		end
		if t > 70 and not torn then
			torn = true
			local n = 0
			while n < 200 and T:get_partinfo(n + 1) and T:get_partinfo(n + 1).name ~= "right fin" do n = n + 1 end
			T:break_part(n + 1, 0.5)
			proc.wait_simdt(0.2)
			check("trouble", w(T, "phase") == 0 and w(T, "arrived") == 0 and w(T, "state") == 7, "a part lost: let go")
		end
		if t > 80 and not saved then
			saved = true
			check("save", w(R, "phase") == 2 and oapi.savescenario("Tests/DGVWarpTripRoundtrip", "Saved by DGVWarpTripTest"), "under way")
			local f = io.open("DGVWarpTrip.values", "w")
			local v = L.sunvel(R)
			f:write(string.format("%.6f %.6f %.6f %.6f %.6f %.6f %.6f\n", v.x, v.y, v.z, plan[R].burn, plan[R].pass_height, w(R, "left"), ch(R, "sys:acc:warp"))); f:close()
			local fn = "Scenarios/Tests/DGVWarpTripRoundtrip.scn"
			f = io.open(fn); local s = f:read("*a"); f:close()
			local k
			s, k = s:gsub("Script Tests/DGVWarpTripTest", "Script Tests/DGVWarpTripLoadTest", 1)
			f = io.open(fn, "w"); f:write(s); f:close()
			check("lines", k == 1 and s:find("WARP 2 Mars", 1, true) ~= nil and s:find("WARPTARGET Mars", 1, true) ~= nil, "WARP and WARPTARGET lines written")
		end
	end
	check("kept", worst < 1e-3, string.format("the velocity under way within %.6f m/s", worst))
	check("there", w(M, "arrived") == 1 and w(R, "arrived") == 1 and w(D, "arrived") == 1, "the Moon, Mars, and Mars after a stop")
	check("time", near(done[M], plan[M].time, 2) and near(done[R], plan[R].time, 2), string.format("%.1f s and %.1f s", done[M], done[R]))
	check("velocity", gone[M] < 2 and gone[R] < 2, string.format("%.3f and %.3f m/s off at the drop-out", gone[M], gone[R]))
	local m = R:get_rotationmatrix()
	local skew = math.abs(m.m11*m.m11 + m.m21*m.m21 + m.m31*m.m31 - 1) + math.abs(m.m11*m.m12 + m.m21*m.m22 + m.m31*m.m32) + math.abs(m.m13*m.m13 + m.m23*m.m23 + m.m33*m.m33 - 1)
	check("upright", skew < 1e-9, string.format("its axes square within %.1e", skew))
	check("speed", top > 10 * 299792458, string.format("%.1f c at most", top / 299792458))
	check("charge", near(ch(R, "sys:acc:warp"), 1 - done[R] / 330, 0.03), string.format("%.2f left", ch(R, "sys:acc:warp")))
	proc.wait_simdt(13)
	check("field down", w(R, "field") == 0 and ch(R, "sys:ctrl:wd_field") == 0 and ch(R, "sys:ctrl:wd_go") == 0, "by itself")
	check("fold", R:do_action("toggle:wd_unfold") and w(R, "pass_ahead") == 1, "the ring folds, the lowest point is ahead")
	check("other", R:do_action("warp_target:Moon") and w(R, "target") ~= "Mars" and w(R, "arrived") == 1 and R:do_action("warp_target:Mars"), "another target chosen: still arrived at Mars")
	-- saved there, and another turning
	oapi.set_focusobject(E:get_handle())
	local left = w(E, "time")
	check("last", E:do_action("toggle:wd_go") and w(E, "phase") == 1, "TE to the Moon")
	proc.wait_frames(5)
	check("save there", oapi.savescenario("Tests/DGVWarpTurnRoundtrip", "Saved by DGVWarpTripTest"), "TR arrived, TE turning")
	local f = io.open("DGVWarpTurn.values", "w"); f:write(string.format("%.6f %.6f\n", plan[R].burn, w(E, "left"))); f:close()
	local fn = "Scenarios/Tests/DGVWarpTurnRoundtrip.scn"
	f = io.open(fn); local s = f:read("*a"); f:close()
	s = s:gsub("Script Tests/DGVWarpTripTest", "Script Tests/DGVWarpTurnLoadTest", 1)
	f = io.open(fn, "w"); f:write(s); f:close()
	check("node", R:do_action("warp_burn") and R:get_maneuvernodecount() == 1, "the burn planned")
	oapi.set_tacc(10)
	-- past their targets
	local hm, bm = L.pass(M, "Moon", 2000)
	check("moon", near(hm, plan[M].pass_height, 0.01 * plan[M].pass_height + 3e3) and near(bm, plan[M].burn, 0.02 * plan[M].burn), string.format("%.1f km, burn %.0f m/s (said %.1f km, %.0f m/s)", hm / 1000, bm, plan[M].pass_height / 1000, plan[M].burn))
	oapi.set_focusobject(R:get_handle())
	local h, b, s = L.pass(R, "Mars", 2000)
	check("mars", near(h, plan[R].pass_height, 0.01 * plan[R].pass_height + 3e3) and near(b, plan[R].burn, 0.02 * plan[R].burn), string.format("%.0f km, burn %.0f m/s (said %.0f km, %.0f m/s), ring at %.2f", h / 1000, b, plan[R].pass_height / 1000, plan[R].burn, w(R, "way")))
	check("folded", w(R, "way") == 0, "in time")
end)
