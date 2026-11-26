-- Payloads in a crash (Scenarios/Tests/PayloadCrashTest.scn): an orbiter
-- with a satellite in its bay falling flat onto the ground lets it go with
-- the damage model on (StackBreak.h: torn loose, or freed as the orbiter
-- breaks up), and the satellite takes its own impact; one landing on its
-- gear keeps it. With damage off both keep theirs.

local failed = false
local function log(s) oapi.write_log("PayloadCrashTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function finite(x) return x == x and x ~= math.huge and x ~= -math.huge end

local earth
local function arot(R) return {x = math.atan2(R.m23, R.m33), y = -math.asin(R.m13), z = math.atan2(R.m12, R.m11)} end
local function height(v) return oapi.global_to_equ(earth, v:get_globalpos()).rad - oapi.get_size(earth) end
local function terrain(g)
	local e = oapi.global_to_equ(earth, g)
	return oapi.surface_elevation(earth, e.lng, e.lat, 18)
end

-- A let go with its origin h [m] above the ground side [m] to the right of
-- ref, level as ref, falling at vdown [m/s]
local function place(A, ref, h, vdown, side)
	local R = ref:get_rotationmatrix()
	local g = ref:local2global({x = side, y = 0, z = 0})
	local E = oapi.get_globalpos(earth)
	local up = vec.unit(vec.sub(g, E))
	g = vec.add(E, vec.mul(up, oapi.get_size(earth) + terrain(g) + h))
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

local function damage(v)
	local lost = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
	return v:get_partinfo(0).flags % 2 == 1, lost
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	local C, L = vessel.get_interface("CRASH"), vessel.get_interface("LAND")
	local dmg = C:get_damagemodel() ~= 0
	log("damage model " .. (dmg and "on" or "off"))
	local hc, hl = C:get_attachmenthandle(false, 0), L:get_attachmenthandle(false, 0)
	check("setup", C:get_attachmentstatus(hc) ~= nil and L:get_attachmentstatus(hl) ~= nil, "payloads in the bays")
	local ref = vessel.get_interface("REF")
	place(C, ref, 30.0, 20.0, 150)
	place(L, ref, 4.0, 1.5, -150)
	local t0 = oapi.get_simtime()
	local nextLog = 0
	while oapi.get_simtime() - t0 < 12 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		if t >= nextLog then
			for _, n in ipairs({"CRASH", "SAT1", "LAND", "SAT2"}) do
				local v = vessel.get_interface(n)
				log(string.format("t %.2f %s: %.1f m above the ground, %.1f m/s", t, n, height(v) - terrain(v:get_globalpos()), v:get_groundspeed()))
			end
			nextLog = t + 0.5
		end
	end
	for _, n in ipairs({"CRASH", "SAT1", "LAND", "SAT2"}) do
		local v = vessel.get_interface(n)
		local d, lost = damage(v)
		local g = v:get_globalpos()
		check(n .. " state", finite(g.x) and finite(g.y) and finite(g.z), string.format("finite: %s, %d parts lost, %.1f m above the ground", d and "destroyed" or "whole", lost, height(v) - terrain(g)))
	end
	local cd, cl = damage(C)
	local s1d, s1l = damage(vessel.get_interface("SAT1"))
	local ld, ll = damage(L)
	local s2d, s2l = damage(vessel.get_interface("SAT2"))
	if dmg then
		check("crash", cd or cl > 0, "the orbiter damaged")
		check("released", C:get_attachmentstatus(hc) == nil, "its payload let go")
	else
		check("crash", not cd and cl == 0 and C:get_attachmentstatus(hc) ~= nil, "whole, the payload kept")
		check("payload", not s1d and s1l == 0, "whole")
	end
	check("landing", not ld and ll == 0 and L:get_attachmentstatus(hl) ~= nil and not s2d and s2l == 0,
		"set down on its gear: whole, the payload kept and whole")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
