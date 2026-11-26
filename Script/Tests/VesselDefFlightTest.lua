-- A vessel definition in the air and on the water (Scenarios/Tests/VesselDefFlightTest.scn).

local failed = false
local function log(s) oapi.write_log("VesselDefFlightTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth
local function height(v)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	return e.rad - oapi.get_size(earth)
end

-- put a vessel h above the sea, level, still, then add a velocity
-- (horizon frame: x east, y up, z north)
local function release(v, h, vel)
	local st = v:get_status(2)
	local g = v:get_globalpos()
	local up = vec.unit(vec.sub(g, oapi.get_globalpos(earth)))
	local east = vec.unit(vec.crossp({x = 0, y = 1, z = 0}, up))
	local north = vec.crossp(up, east)
	st.status = 0
	st.rpos = vec.add(st.rpos, vec.mul(up, h - height(v)))
	if vel then
		st.rvel = vec.add(st.rvel, vec.add(vec.add(vec.mul(east, vel.x), vec.mul(up, vel.y)), vec.mul(north, vel.z)))
	end
	st.vrot = {x = 0, y = 0, z = 0}
	v:defset_status(st)
end

-- the drag of Orbiter's legacy aero model (Vessel::UpdateAerodynamicForces_OLD,
-- no lift function): dynp * 0.5 * (cs.x cw_x |vx| + cs.y cw_y |vy| + cs.z cw_z+ |vz|) / |v|
-- in the ship frame (cw_z+ for either direction of z)
local function legacyDrag(v, cs, cw)
	local a = v:get_airspeedvector(REFFRAME.LOCAL)
	local s = vec.length(a)
	return v:get_dynpressure() * 0.5 * (cs[1] * cw[3] * math.abs(a.x) + cs[2] * cw[4] * math.abs(a.y) + cs[3] * cw[1] * math.abs(a.z)) / s
end

local DRAGDEF = [[{
  "format": 1,
  "class": "VdefDragTest",
  "meta": {"description": "Written by Script/Tests/VesselDefFlightTest.lua"},
  "size": 3,
  "parts": [ {"id": "body", "mesh": "ShuttlePB", "mass": 900, "inertia": [2, 2, 1]} ],
  "aero": {"body": {"cw": [0.2, 0.25, 0.6, 0.8], "crossSections": [4, 9, 2.5]}}
}
]]

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	local sp = oapi.get_seaparams(earth)
	check("sea", sp ~= nil and sp.hs < 0.01, sp and string.format("calm (Hs %.3f m)", sp.hs) or "no sea")

	-- ---- drag
	local f = io.open("Vessels/VdefDragTest/vessel.def", "w")
	if not f then os.execute("mkdir -p Vessels/VdefDragTest"); f = io.open("Vessels/VdefDragTest/vessel.def", "w") end
	check("drag", f ~= nil, "definition written")
	if f then f:write(DRAGDEF); f:close() end
	local fall = vessel.get_interface("FALL")
	local st = fall:get_status(1)
	st.rpos = vec.add(st.rpos, {x = 400, y = 0, z = 0})
	local hd = oapi.create_vessel("DRAG", "VdefDragTest", st)
	check("drag", hd ~= nil, "VdefDragTest created from the written definition")
	local drag = vessel.get_interface(hd)
	release(fall, 2000, {x = 8, y = -60, z = 4})
	release(drag, 2000, {x = -6, y = -60, z = 5})
	local cases = {
		{ name = "FALL (ShuttlePBDef)", v = fall, cs = {10.5, 15.0, 5.8}, cw = {0.1, 0.3, 0.3, 0.3} },
		{ name = "DRAG (VdefDragTest)", v = drag, cs = {4, 9, 2.5}, cw = {0.2, 0.25, 0.6, 0.8} },
	}
	-- (summed over 40 steps: the air is gusty, and the drag is the step's
	-- while the airspeed and pressure are the step's end: single steps
	-- scatter by about 1%)
	local sd, se, sx = {0, 0}, {0, 0}, {0, 0}
	for k = 1, 42 do
		proc.wait_frames(1)
		if k > 2 then
			for i, c in ipairs(cases) do
				sd[i] = sd[i] + vec.length(c.v:get_dragvector())
				se[i] = se[i] + legacyDrag(c.v, c.cs, c.cw)
				local o = cases[3 - i] -- (the other definition's numbers: must not fit)
				sx[i] = sx[i] + legacyDrag(c.v, o.cs, o.cw)
			end
		end
	end
	for i, c in ipairs(cases) do
		local r, rx = sd[i] / se[i], sd[i] / sx[i]
		log(string.format("%s: mean drag %.1f N, legacy model for its definition %.1f N (ratio %.4f); with the other's numbers %.1f N (ratio %.3f); airspeed %.1f m/s",
			c.name, sd[i] / 40, se[i] / 40, r, sx[i] / 40, rx, c.v:get_airspeed()))
		-- (measured 0.2-0.5%; the other definition's numbers give 16-18%)
		check(c.name, math.abs(r - 1) < 0.015, string.format("drag is the legacy model's for its definition (within %.2f%%)", 100 * math.abs(r - 1)))
		check(c.name, math.abs(rx - 1) > 0.08, string.format("and not for the other definition's numbers (off by %.1f%%)", 100 * math.abs(rx - 1)))
	end
	oapi.del_vessel(fall); oapi.del_vessel(drag)

	-- ---- water: the definition floats as its module does
	local ves = { PB = vessel.get_interface("PB"), PBD = vessel.get_interface("PBD") }
	for _, v in pairs(ves) do release(v, 4.0) end
	proc.wait_frames(2)
	local t0 = oapi.get_simtime()
	local T = 90.0
	local m = { PB = { heave = 0, rate = 0 }, PBD = { heave = 0, rate = 0 } }
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		if oapi.get_simtime() - t0 > T - 15 then
			for n, v in pairs(ves) do
				m[n].heave = math.max(m[n].heave, math.abs(v:get_groundspeedvector(REFFRAME.HORIZON).y))
				m[n].rate = math.max(m[n].rate, vec.length(v:get_angvel()))
			end
		end
	end
	for n, v in pairs(ves) do
		local ws = v:get_waterstate()
		log(string.format("%s: mass %.1f kg, height %.3f m, pitch %.2f bank %.2f deg, heave %.4f m/s, rate %.5f rad/s, afloat %s, submerged %.3f m3",
			n, v:get_mass(), height(v), math.deg(v:get_pitch()), math.deg(v:get_bank()), m[n].heave, m[n].rate, tostring(ws.afloat), ws.submerged))
		check(n, ws.afloat and math.abs(height(v)) < v:get_size(), "floats at the surface")
		check(n, math.abs(v:get_bank()) < math.rad(5) and math.abs(v:get_pitch()) < math.rad(15), "upright")
		check(n, m[n].heave < 0.01 and m[n].rate < 0.01, "at rest in the last 15 s")
	end
	local dh = math.abs(height(ves.PB) - height(ves.PBD))
	check("PBD", dh < 0.01, string.format("floats at the C++ ShuttlePB's height (difference %.4f m)", dh))
	local dp = math.abs(ves.PB:get_pitch() - ves.PBD:get_pitch())
	check("PBD", dp < math.rad(0.5), string.format("and pitch (difference %.3f deg)", math.deg(dp)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
