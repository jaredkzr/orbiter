-- Docked stacks afloat (Scenarios/Tests/StackFloatTest.scn): a Shuttle stack
-- and a docked pair of delta-gliders let go just above a calm sea float at
-- the surface, come to rest and stay docked (damage model on or off). Run
-- with ORBITER_SEA_WIND=0.

local failed = false
local function log(s) oapi.write_log("StackFloatTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function finite(x) return x == x and x ~= math.huge and x ~= -math.huge end

local earth

-- height of v's origin above the sea's mean surface [m]
local function height(v)
	return oapi.global_to_equ(earth, v:get_globalpos()).rad - oapi.get_size(earth)
end

local function arot(R) return {x = math.atan2(R.m23, R.m33), y = -math.asin(R.m13), z = math.atan2(R.m12, R.m11)} end

-- vessel A (and its stack) let go, still, with its origin h [m] above the
-- sea side [m] to the right of vessel ref (afloat), level as ref
local function place(A, ref, h, side)
	A:set_rotationmatrix(ref:get_rotationmatrix()) -- (turned about the stack's centre first)
	local g = ref:local2global({x = side, y = 0, z = 0})
	local E = oapi.get_globalpos(earth)
	local up = vec.unit(vec.sub(g, E))
	g = vec.add(E, vec.mul(up, oapi.get_size(earth) + h))
	local R = ref:get_rotationmatrix()
	local st = A:get_status(2)
	st.status = 0
	st.rbody = earth
	st.rpos = vec.sub(g, E)
	st.rvel = vec.sub(ref:get_globalvel(), oapi.get_globalvel(earth))
	st.arot = arot(R)
	st.vrot = {x = 0, y = 0, z = 0}
	A:defset_status(st)
	A:set_rotationmatrix(R)
	A:set_angvel({x = 0, y = 0, z = 0})
end

local function docks(names, list)
	local n = 0
	for _, d in ipairs(list) do
		local v = vessel.get_interface(d[1])
		if v:get_dockstatus(v:get_dockhandle(d[2])) then n = n + 1 end
	end
	return n
end

local stacks = {
	{ name = "STS", members = { "STS", "STS_ET", "STS-SRB1", "STS-SRB2" }, docks = { {"STS", 1}, {"STS_ET", 1}, {"STS_ET", 2} }, h = 14, side = 120 },
	{ name = "PAIRA", members = { "PAIRA", "PAIRB" }, docks = { {"PAIRA", 0} }, h = 3, side = -60 },
}

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	local sp = oapi.get_seaparams(earth)
	check("sea", sp ~= nil and sp.hs < 0.01, sp and string.format("calm (Hs %.3f m)", sp.hs) or "no sea")
	local ref = vessel.get_interface("REF")
	for _, s in ipairs(stacks) do
		check(s.name .. " docked", docks(s.members, s.docks) == #s.docks, "at the start")
		place(vessel.get_interface(s.name), ref, s.h, s.side)
		s.low, s.late, s.wlate = 1e9, 0, 0
	end
	local t0 = oapi.get_simtime()
	local T = 60.0
	local nextLog = 0
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		for _, s in ipairs(stacks) do
			local v = vessel.get_interface(s.name)
			s.low = math.min(s.low, height(v))
			if t > T - 10 then
				s.late = math.max(s.late, v:get_groundspeed())
				s.wlate = math.max(s.wlate, vec.length(v:get_angvel()))
			end
			if t >= nextLog then
				log(string.format("t %.1f %s: %.2f m, %.2f m/s, %.3f rad/s, status %d", t, s.name, height(v), v:get_groundspeed(), vec.length(v:get_angvel()), v:get_flightstatus()))
			end
		end
		if t >= nextLog then nextLog = t + 5 end
	end
	for _, s in ipairs(stacks) do
		local v = vessel.get_interface(s.name)
		local h = height(v)
		local ok = true
		for _, m in ipairs(s.members) do
			local g = vessel.get_interface(m):get_globalpos()
			ok = ok and finite(g.x) and finite(g.y) and finite(g.z)
			local lost = 0
			local w = vessel.get_interface(m)
			for i = 0, w:get_partcount() - 1 do if w:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
			check(m .. " whole", lost == 0, string.format("%d parts lost", lost))
		end
		log(string.format("%s: %.2f m (lowest %.2f), late speed %.3f m/s, rate %.4f rad/s, status %d", s.name, h, s.low, s.late, s.wlate, v:get_flightstatus()))
		check(s.name .. " states", ok, "finite")
		check(s.name .. " docked", docks(s.members, s.docks) == #s.docks, string.format("%d of %d docks", docks(s.members, s.docks), #s.docks))
		check(s.name .. " afloat", h > -v:get_size() and h < v:get_size() and s.low > -20, string.format("at the surface (%.2f m, lowest %.2f m)", h, s.low))
		check(s.name .. " calm", s.late < 0.5 and s.wlate < 0.05, string.format("at rest in the last 10 s (%.3f m/s, %.4f rad/s)", s.late, s.wlate))
	end
	check("debris", oapi.get_debriscount() == 0, string.format("%d pieces", oapi.get_debriscount()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
