-- A vessel definition flies as its module (Scenarios/Tests/VesselDefParityTest.scn).
-- Pairs: PB (C++ ShuttlePB) ~ PBD (Vessels/ShuttlePBDef), PB ~ PBX (PB exported
-- at run time), SPB (Lua ScriptPB) ~ SPBX (SPB exported at run time).

local failed = false
local function log(s) oapi.write_log("VesselDefParityTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

-- Tolerances. Each pair is the same rigid body with the same thrusters and
-- the same inputs, so the only differences are round-off. The vessels are
-- 1.4e11 m from the Sun, where a double resolves 3e-5 m, and each one's
-- position rounds differently (20 km apart): measured (2026-11-25) 1.8e-4 m
-- and 8e-6 m/s at most over the 2600 steps; rates and masses identical;
-- attitude 5e-8 rad, which is the acos() floor of the comparison itself.
-- The bounds leave 50x room for that and stay far below what a wrong
-- definition gives (a 1% thrust error: ~100 m; a 1% inertia error: ~1e-3 rad/s).
local TOL = { pos = 0.01, vel = 4e-4, att = 2.5e-6, rate = 1e-8, mass = 1e-6 }

local function rel(v, s0, t)
	-- position relative to the vessel's start, less its start velocity's drift
	local p = v:get_globalpos()
	return vec.sub(vec.sub(p, s0.p), vec.mul(s0.v, t))
end

local function rotdiff(a, b)
	-- angle between two orientations: from the trace of a^T b
	local tr = 0
	for _, k in ipairs({"m11", "m12", "m13", "m21", "m22", "m23", "m31", "m32", "m33"}) do tr = tr + a[k] * b[k] end
	local c = math.max(-1, math.min(1, (tr - 1) / 2))
	return math.acos(c)
end

local function main()
	proc.wait_frames(2)
	local pb, spb = vessel.get_interface("PB"), vessel.get_interface("SPB")
	-- run-time export and a vessel of each exported class (60 and 80 km
	-- along x from PB), at rest as the others
	local function clone(src, cls, name, dx)
		local ok, notes = src:export_def("TestVessels/" .. cls .. "/vessel.def")
		check(name, ok, "exported " .. src:get_name() .. " to TestVessels/" .. cls .. " (" .. #notes .. " items not captured)")
		local st = src:get_status(1)
		st.rpos = vec.add(st.rpos, {x = dx, y = 0, z = 0})
		st.vrot = {x = 0, y = 0, z = 0}
		local h = oapi.create_vessel(name, cls, st)
		check(name, h ~= nil, "created from the exported definition")
		return vessel.get_interface(h)
	end
	local pbx = clone(pb, "ShuttlePB_rt", "PBX", 60000)
	local spbx = clone(spb, "ScriptPB_rt", "SPBX", 40000)
	local ves = { PB = pb, PBD = vessel.get_interface("PBD"), SPB = spb, PBX = pbx, SPBX = spbx }
	local pairs_ = { {"PB", "PBD"}, {"PB", "PBX"}, {"SPB", "SPBX"} }

	-- all at rest, full tanks, same attitude
	for _, v in pairs(ves) do
		v:set_propellantmass(v:get_propellanthandle(0), v:get_propellantmaxmass(v:get_propellanthandle(0)))
		v:set_angvel({x = 0, y = 0, z = 0})
	end
	proc.wait_frames(1)
	local t0 = oapi.get_simtime()
	local att0 = pb:get_rotationmatrix()
	local s0 = {}
	for n, v in pairs(ves) do
		s0[n] = { p = v:get_globalpos(), v = v:get_globalvel() }
		log(string.format("%s: %s, %d thrusters, mass %.3f kg", n, v:get_classname(), v:get_thrustercount(), v:get_mass()))
	end

	-- the inputs, by frame (0.02 s each)
	local G = THGROUP
	-- (each rotation stopped by its opposite: a free tumble is chaotic, and
	-- would turn round-off into large differences)
	local phases = {
		{    0,  500, { [G.MAIN] = 1.0 } },
		{  500,  600, { [G.ATT_PITCHUP] = 1.0 } },
		{  600,  700, { [G.ATT_PITCHDOWN] = 1.0 } },
		{  700,  775, { [G.ATT_YAWLEFT] = 1.0 } },
		{  775,  850, { [G.ATT_YAWRIGHT] = 1.0 } },
		{  850,  900, { [G.ATT_BANKRIGHT] = 1.0 } },
		{  900,  950, { [G.ATT_BANKLEFT] = 1.0 } },
		{  950, 1100, { [G.ATT_UP] = 1.0, [G.ATT_FORWARD] = 0.5 } },
		{ 1100, 1600, { [G.HOVER] = 0.5 } },
		{ 1600, 1650, { [G.MAIN] = 0.3, [G.ATT_PITCHDOWN] = 1.0 } },
		{ 1650, 1700, { [G.MAIN] = 0.3, [G.ATT_PITCHUP] = 1.0 } },
		{ 1700, 2100, { [G.MAIN] = 0.3, [G.ATT_YAWLEFT] = 0.2 } },
		{ 2100, 2600, { } },
	}
	local all = { G.MAIN, G.HOVER, G.ATT_PITCHUP, G.ATT_PITCHDOWN, G.ATT_YAWLEFT, G.ATT_YAWRIGHT, G.ATT_BANKLEFT, G.ATT_BANKRIGHT, G.ATT_UP, G.ATT_FORWARD }
	local worst = {}
	for _, pr in ipairs(pairs_) do worst[pr[1] .. "~" .. pr[2]] = { pos = 0, vel = 0, att = 0, rate = 0, mass = 0 } end
	local frame = 0
	for _, ph in ipairs(phases) do
		-- (all off, then the phase's on: groups share thrusters)
		for _, v in pairs(ves) do
			for g = 1, #all do v:set_thrustergrouplevel(all[g], 0) end
			for g, lvl in pairs(ph[3]) do v:set_thrustergrouplevel(g, lvl) end
		end
		while frame < ph[2] do
			proc.wait_frames(1)
			frame = frame + 1
			if frame % 50 == 0 then
				local t = oapi.get_simtime() - t0
				for _, pr in ipairs(pairs_) do
					local a, b = ves[pr[1]], ves[pr[2]]
					local w = worst[pr[1] .. "~" .. pr[2]]
					w.pos = math.max(w.pos, vec.length(vec.sub(rel(a, s0[pr[1]], t), rel(b, s0[pr[2]], t))))
					w.vel = math.max(w.vel, vec.length(vec.sub(vec.sub(a:get_globalvel(), s0[pr[1]].v), vec.sub(b:get_globalvel(), s0[pr[2]].v))))
					w.att = math.max(w.att, rotdiff(a:get_rotationmatrix(), b:get_rotationmatrix()))
					w.rate = math.max(w.rate, vec.length(vec.sub(a:get_angvel(), b:get_angvel())))
					w.mass = math.max(w.mass, math.abs(a:get_mass() - b:get_mass()))
				end
			end
		end
	end
	local t = oapi.get_simtime() - t0
	for n, v in pairs(ves) do
		local d = rel(v, s0[n], t)
		log(string.format("%s: after %.2f s: moved %.3f m (less drift), speed change %.4f m/s, rate %.5f rad/s, mass %.4f kg",
			n, t, vec.length(d), vec.length(vec.sub(v:get_globalvel(), s0[n].v)), vec.length(v:get_angvel()), v:get_mass()))
	end
	for _, pr in ipairs(pairs_) do
		local k = pr[1] .. "~" .. pr[2]
		local w = worst[k]
		log(string.format("%s: largest differences: position %.3e m, velocity %.3e m/s, attitude %.3e rad, rate %.3e rad/s, mass %.3e kg",
			k, w.pos, w.vel, w.att, w.rate, w.mass))
		check(k, w.pos < TOL.pos, string.format("position within %g m", TOL.pos))
		check(k, w.vel < TOL.vel, string.format("velocity within %g m/s", TOL.vel))
		check(k, w.att < TOL.att, string.format("attitude within %g rad", TOL.att))
		check(k, w.rate < TOL.rate, string.format("rotation rate within %g rad/s", TOL.rate))
		check(k, w.mass < TOL.mass, string.format("mass within %g kg", TOL.mass))
	end
	-- (the flight did something: a broken comparison would pass on nothing)
	check("flight", vec.length(rel(pb, s0.PB, t)) > 1000 and vec.length(pb:get_angvel()) > 0.001 and rotdiff(pb:get_rotationmatrix(), att0) > 0.1,
		string.format("moved over 1 km, turned %.2f rad and turns", rotdiff(pb:get_rotationmatrix(), att0)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
