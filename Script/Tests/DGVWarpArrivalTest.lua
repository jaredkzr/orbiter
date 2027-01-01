-- The DeltaGlider V's warp drive (Scenarios/Tests/DGVWarpArrivalTest.scn): the plans for the places that are hard to get to,
-- and three arrivals with their burn flown by the autopilot: AM into orbit about the Moon, AP to rest beside Phobos (no orbit
-- about it holds), AS about Saturn outside its rings. The lowest point on the way is the one the plan said.
local L = dofile("Script/Tests/DGVWarpTripLib.lua")
local check, near, ch, w, log = L.check, L.near, L.ch, L.w, L.log

L.run("DGVWarpArrivalTest", function ()
	local S = {vessel.get_interface("AM"), vessel.get_interface("AP"), vessel.get_interface("AS")}
	for _, v in ipairs(S) do oapi.set_focusobject(v:get_handle()); proc.wait_simdt(0.5) end
	-- (arrived, by its scenario, at a body there is none of: nowhere then)
	local X = vessel.get_interface("AX")
	oapi.set_focusobject(X:get_handle()); proc.wait_simdt(0.5)
	check("nowhere", w(X, "phase") == 0 and w(X, "arrived") == 0 and w(X, "pass_ahead") == 0, "its target is not there")
	oapi.set_focusobject(S[1]:get_handle())
	-- engaged by a script in fast time: it turns as the eye can follow, not in one step
	proc.wait_simdt(21)
	S[1]:do_action("warp_target:Moon"); oapi.set_tacc(1000); proc.wait_frames(3)
	check("fast", S[1]:do_action("toggle:wd_go"), "engaged at 1000x")
	proc.wait_frames(2)
	check("capped", w(S[1], "phase") == 1 and oapi.get_tacc() <= 10, string.format("still turning, at %.0fx", oapi.get_tacc()))
	S[1]:do_action("toggle:wd_go"); oapi.set_tacc(1)
	check("let go", w(S[1], "phase") == 0, "by the pilot")
	-- the plans: never none, never under the ground, clear of Saturn's and Uranus' rings (2.35 and 2.0 radii)
	local A = S[1]
	for _, t in ipairs({"Mercury", "Io", "Europa", "Phobos", "Deimos", "Mimas", "Miranda", "Vesta", "Jupiter", "Saturn", "Uranus", "Titan"}) do
		if oapi.get_objhandle(t) then
			local ok = A:do_action("warp_target:" .. t)
			proc.wait_frames(2)
			local R, burn, height, wait = oapi.get_size(oapi.get_objhandle(t)), w(A, "burn"), w(A, "height"), w(A, "pass")
			local lowest = t == "Saturn" and 1.3 * R or t == "Uranus" and R or 15e3
			check("plan " .. t, ok and burn > 1000 and height > lowest and wait > 300, string.format("burn %.0f m/s, lowest %.0f km, %.0f s after the drop-out%s", burn, height / 1000, wait, w(A, "match") == 1 and ", beside it" or ""))
			-- (the least burn from elsewhere on the orbit: from Saturn's pull too a burn, and no more than now)
			check("least " .. t, w(A, "best_burn") > 1000 and w(A, "best_burn") <= burn + 1, string.format("%.0f m/s in %.0f s", w(A, "best_burn"), w(A, "best_in")))
		end
	end
	-- (Saturn first: later on that orbit its burn is more than the tanks hold)
	for i, t in ipairs({"Saturn", "Phobos", "Moon"}) do
		local v, h = S[#S + 1 - i], oapi.get_objhandle(t)
		local mu, R = 6.67259e-11 * oapi.get_mass(h), oapi.get_size(h)
		oapi.set_focusobject(v:get_handle())
		v:do_action("warp_target:" .. t)
		proc.wait_simdt(21)
		local wait, best = w(v, "best_in"), w(v, "best_burn")
		if w(v, "burn") > 0.9 * w(v, "dv") and wait > 0 then -- (when it is told to be least)
			oapi.set_tacc(100); proc.wait_simdt(wait); oapi.set_tacc(1); proc.wait_sysdt(1.1)
			check("waited " .. t, near(w(v, "burn"), best, 0.03 * best), string.format("%.0f s for a burn of %.0f m/s, said %.0f", wait, w(v, "burn"), best))
		end
		local time, burn, height, match = w(v, "time"), w(v, "burn"), w(v, "height"), w(v, "match")
		check("engage " .. t, burn < w(v, "dv") and v:do_action("toggle:wd_go"), string.format("%.0f s, burn %.0f m/s of %.0f, lowest %.1f km", time, burn, w(v, "dv"), height / 1000))
		oapi.set_tacc(10)
		local t0 = oapi.get_simtime()
		repeat proc.wait_frames(1) until w(v, "phase") == 0 or oapi.get_simtime() - t0 > 400
		check("there " .. t, w(v, "arrived") == 1, string.format("after %.0f s", oapi.get_simtime() - t0))
		check("burn " .. t, v:do_action("warp_burn") and v:do_action("toggle:wd_unfold") and v:get_maneuvernodecount() == 1, "planned, the ring folds")
		local n, dv0 = v:get_maneuvernode(0), w(v, "dv")
		n.autoburn = true; v:set_maneuvernode(0, n)
		local low, r, u = 1e30
		t0 = oapi.get_simtime()
		repeat
			proc.wait_frames(1)
			r = vec.length(v:get_relativepos(h)); low = math.min(low, r - R)
		until v:get_maneuvernodecount() == 0 or oapi.get_simtime() - t0 > 6000
		local p; p, u = v:get_relativepos(h), v:get_relativevel(h)
		local sp = vec.length(u)
		check("low " .. t, near(low, height, match == 1 and 8e3 or 0.03 * R + 2e3), string.format("%.1f km at the lowest, said %.1f", low / 1000, height / 1000))
		check("spent " .. t, near(dv0 - w(v, "dv"), burn, 0.03 * burn), string.format("%.0f m/s, said %.0f", dv0 - w(v, "dv"), burn))
		if match == 1 then
			check("beside " .. t, t == "Phobos" and sp < 10 and r - R < 60e3, string.format("%.1f m/s, %.0f km from it", sp, (r - R) / 1000))
		else
			-- (the orbit it ends in: bound, and all of it clear of the ground or the rings; about the Moon 1 m/s at the cut-off, a
			-- step at 10x, moves the far side by 5 km)
			local e, c = 0.5 * sp * sp - mu / r, vec.crossp(p, u)
			local a, hh = -0.5 * mu / e, vec.dotp(c, c)
			local pe = a * (1 - math.sqrt(math.max(0, 1 + 2 * e * hh / (mu * mu))))
			check("orbit " .. t, t ~= "Phobos" and e < 0 and pe - R > 0.97 * height - 10e3 and a < 2 * (R + height), string.format("%.0f x %.0f km", (pe - R) / 1000, (2 * a - pe - R) / 1000))
		end
		oapi.set_tacc(1)
	end
end)
