-- Docked stacks crashing (Scenarios/Tests/StackCrashTest.scn): two Shuttle
-- stacks (orbiter + tank + two boosters, docked) are let go above the ground
-- near Edwards (GND) and above the Atlantic (SEA), falling fast. With the
-- damage model on, each stack comes apart at its docks and each piece takes
-- its own damage (StackBreak.h); with it off, each stays whole and docked,
-- on the ground or afloat.

local failed = false
local function log(s) oapi.write_log("StackCrashTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function finite(x) return x == x and x ~= math.huge and x ~= -math.huge end

local earth

local function iface(name)
	local h = oapi.get_objhandle(name)
	return h and vessel.get_interface(h) or nil
end

-- the stack of orbiter n: its vessels' names
local function stack(n) return { n, n .. "_ET", n .. "-SRB1", n .. "-SRB2" } end

-- height of v's centre above the mean radius [m]
local function height(v)
	return oapi.global_to_equ(earth, v:get_globalpos()).rad - oapi.get_size(earth)
end

local function arot(R) return {x = math.atan2(R.m23, R.m33), y = -math.asin(R.m13), z = math.atan2(R.m12, R.m11)} end

-- the terrain's elevation under global position g (0 at sea)
local function terrain(g)
	local e = oapi.global_to_equ(earth, g)
	if oapi.is_water(earth, e.lng, e.lat) then return 0 end
	return oapi.surface_elevation(earth, e.lng, e.lat, 18)
end

-- orbiter A (and its stack) let go with its origin h [m] above the ground
-- (or sea) side [m] to the right of vessel ref (resting on the ground or
-- afloat), level as ref, falling at vdown [m/s]
local function place(A, ref, h, vdown, side)
	-- (turned first: turning the stack turns it about its centre of gravity,
	-- which moves the orbiter; then the orbiter put in its place)
	A:set_rotationmatrix(ref:get_rotationmatrix())
	local g = ref:local2global({x = side, y = 0, z = 0})
	local E = oapi.get_globalpos(earth)
	local up = vec.unit(vec.sub(g, E))
	g = vec.add(E, vec.mul(up, oapi.get_size(earth) + terrain(g) + h))
	local R = ref:get_rotationmatrix()
	local st = A:get_status(2)
	st.status = 0
	st.rbody = earth
	st.rpos = vec.sub(g, E)
	st.rvel = vec.sub(vec.sub(ref:get_globalvel(), vec.mul(up, vdown)), oapi.get_globalvel(earth))
	st.arot = arot(R)
	st.vrot = {x = 0, y = 0, z = 0}
	A:defset_status(st)
	A:set_rotationmatrix(R)
	A:set_angvel({x = 0, y = 0, z = 0})
end

local function docked(A)
	local et = iface(A:get_name() .. "_ET")
	local n = 0
	if A:get_dockstatus(A:get_dockhandle(1)) then n = n + 1 end
	if et then
		for i = 1, 2 do if et:get_dockstatus(et:get_dockhandle(i)) then n = n + 1 end end
	end
	return n
end

-- core lost (destroyed), parts lost
local function damage(v)
	local lost = 0
	for i = 0, v:get_partcount() - 1 do
		if v:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end
	end
	return v:get_partinfo(0).flags % 2 == 1, lost
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	local dmg = vessel.get_interface("GND"):get_damagemodel() ~= 0
	log("damage model " .. (dmg and "on" or "off"))
	local G, S = vessel.get_interface("GND"), vessel.get_interface("SEA")
	check("setup", docked(G) == 3 and docked(S) == 3, string.format("both stacks docked (%d, %d docks)", docked(G), docked(S)))
	-- ~38 m/s into the ground, ~40 m/s into the sea
	local H = tonumber(os.getenv("STACK_H") or "45")
	place(G, vessel.get_interface("GREF"), H, 25.0, 150)
	place(S, vessel.get_interface("SREF"), H, 28.0, 150)
	-- (and a third set down hard, at about 4 m/s: a bump its docks take;
	-- the stack rests with the orbiter's origin 11.6 m above the ground)
	local B = vessel.get_interface("BUMP")
	place(B, vessel.get_interface("GREF"), tonumber(os.getenv("BUMP_H") or "12.0"), 3.0, -150)
	local t0 = oapi.get_simtime()
	local T = 15.0
	local nextLog = 0
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		if t >= nextLog then
			for _, n in ipairs({"GND", "SEA", "BUMP"}) do
				local v = iface(n)
				if v then log(string.format("t %.2f %s: %.1f m (%.1f above the ground), %.1f m/s, %d docks, %d debris", t, n, height(v), height(v) - terrain(v:get_globalpos()), v:get_groundspeed(), docked(v), oapi.get_debriscount())) end
			end
			nextLog = t < 4 and t + (os.getenv("STACK_DBG") and 0.0 or 0.25) or t + 2
			if os.getenv("STACK_DBG") then
				for _, m in ipairs(stack("GND")) do
					local v = iface(m)
					local av = v:get_angvel()
					log(string.format("   %s: %.1f m, gs %.1f m/s, airspeed %.1f, angvel %.3f, status %d", m, height(v), v:get_groundspeed(), v:get_airspeed(), vec.length(av), v:get_flightstatus()))
				end
			end
		end
	end
	for _, n in ipairs({"GND", "SEA"}) do
		local A = iface(n)
		local nd = docked(A)
		local destroyed, damaged, gone = 0, 0, 0
		local ok = true
		for _, m in ipairs(stack(n)) do
			local v = iface(m)
			if v then
				local d, lost = damage(v)
				if d then destroyed = destroyed + 1 elseif lost > 0 then damaged = damaged + 1 end
				local g = v:get_globalpos()
				local hgt = height(v)
				ok = ok and finite(g.x) and finite(g.y) and finite(g.z)
				log(string.format("%s: %s, %d parts lost, %.1f m, %.1f m/s", m, d and "destroyed" or "whole", lost, hgt, v:get_groundspeed()))
			else
				gone = gone + 1
				log(m .. ": gone")
			end
		end
		check(n .. " states", ok, "finite")
		if dmg then
			check(n .. " apart", nd == 0, string.format("torn apart at its docks (%d left)", nd))
			check(n .. " pieces", destroyed + damaged + gone == 4, string.format("each piece damaged on its own: %d destroyed, %d damaged, %d gone", destroyed, damaged, gone))
		else
			check(n .. " whole", nd == 3 and destroyed + damaged + gone == 0, string.format("docked (%d docks), undamaged (%d destroyed, %d damaged)", nd, destroyed, damaged))
			local h = height(A)
			if n == "SEA" then check(n .. " afloat", h > -30 and h < 30, string.format("at the surface (%.1f m)", h))
			else check(n .. " down", A:get_groundspeed() < 2, string.format("at rest on the ground (%.1f m/s)", A:get_groundspeed())) end
		end
	end
	-- the bump: whole and docked, damage or not
	do
		local nd, bad = docked(B), 0
		for _, m in ipairs(stack("BUMP")) do
			local v = iface(m)
			local d, lost = damage(v)
			if d or lost > 0 then bad = bad + 1 end
		end
		check("BUMP whole", nd == 3 and bad == 0, string.format("set down hard: docked (%d docks), %d damaged", nd, bad))
		check("BUMP down", B:get_groundspeed() < 2, string.format("at rest on the ground (%.1f m/s)", B:get_groundspeed()))
	end
	if dmg then check("debris", oapi.get_debriscount() > 0, string.format("%d pieces of debris", oapi.get_debriscount()))
	else check("debris", oapi.get_debriscount() == 0, "none") end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
