-- A vessel built from parts afloat (Scenarios/Tests/PartsWaterTest.scn).
-- Run with ORBITER_SEA_WIND=0.

local failed = false
local function log(s) oapi.write_log("PartsWaterTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth
local function height(v)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	return e.rad - oapi.get_size(earth)
end
local function release(v, h)
	local st = v:get_status(2)
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(earth)))
	st.status = 0
	st.rpos = vec.add(st.rpos, vec.mul(up, h - height(v)))
	st.vrot = {x = 0, y = 0, z = 0}
	v:defset_status(st)
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	local sp = oapi.get_seaparams(earth)
	check("sea", sp ~= nil and sp.hs < 0.01, sp and string.format("calm (Hs %.3f m)", sp.hs) or "no sea")
	local w, pb = vessel.get_interface("W"), vessel.get_interface("PB")
	release(w, 4.0)
	release(pb, 4.0)
	local t0 = oapi.get_simtime()
	local T, low, late, wlate = 90.0, 1e9, 0, 0
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		low = math.min(low, height(w))
		if oapi.get_simtime() - t0 > T - 15 then
			local gv = w:get_groundspeedvector(REFFRAME.HORIZON)
			late = math.max(late, math.abs(gv.y))
			wlate = math.max(wlate, vec.length(w:get_angvel()))
		end
	end
	local ws, wp = w:get_waterstate(), pb:get_waterstate()
	log(string.format("W: mass %.0f kg, height %.3f m (lowest %.3f), pitch %.2f bank %.2f deg, volume %.3f m3 (PB %.3f), submerged %.3f m3",
		w:get_mass(), height(w), low, math.deg(w:get_pitch()), math.deg(w:get_bank()), ws.volume, wp.volume, ws.submerged))
	check("W", ws.afloat and math.abs(height(w)) < 3 and low > -5, "floats at the surface")
	check("W", math.abs(w:get_bank()) < math.rad(1), string.format("level across (bank %.3f deg): the mirrored pod floats as the other", math.deg(w:get_bank())))
	check("W", math.abs(w:get_pitch()) < math.rad(20), string.format("upright (pitch %.2f deg)", math.deg(w:get_pitch())))
	check("W", late < 0.01 and wlate < 0.01, "at rest in the last 15 s")
	-- the hulls as placed: the ShuttlePB's own (core), 2 x 0.4^3 of it (pods),
	-- 0.3^3 of it (fin), the tank (a 12-sided prism, 3 m3 at radius 1 and
	-- length 1, scaled 1.2) and two probes (scaled 0.3)
	local expect = wp.volume * (1 + 2 * 0.064 + 0.027) + 3 * 1.728 + 2 * 3 * 0.027
	check("W", math.abs(ws.volume / expect - 1) < 0.15, string.format("its volume %.3f m3, the parts' hulls as placed %.3f m3", ws.volume, expect))
	-- (displacing its weight)
	check("W", math.abs(ws.submerged * 1025 / w:get_mass() - 1) < 0.05, string.format("displaces its mass (%.0f kg of sea water)", ws.submerged * 1025))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
