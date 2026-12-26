-- Atlantis on its landing gear (Scenarios/Tests/AtlantisGearTest.scn), on the
-- SLF runway. DOWN and UP are loaded with the gear down and up, DROP comes down
-- on its wheels at 2 m/s, MADE is created at run time (no scenario lines: its
-- contact points were the core's default ones, and it sank). The wheels' lowest
-- points (of the mesh) are measured against the ground.

local failed = false
local function log(s) oapi.write_log("AtlantisGearTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

-- (Atlantis.msh with the gear animation at 1)
local WHEELS = { nose = {x = 0, y = -3.978, z = 17.52}, left = {x = -3.0, y = -5.503, z = -3.34}, right = {x = 3.0, y = -5.503, z = -3.34} }
local E = oapi.get_objhandle("Earth")
local function gap(v, p) -- height of a point of the ship over the ground [m]
	local e = oapi.global_to_equ(E, v:local2global(p))
	return e.rad - oapi.get_size(E) - oapi.surface_elevation(E, e.lng, e.lat)
end
local function wheels(v) return gap(v, WHEELS.nose), gap(v, WHEELS.left), gap(v, WHEELS.right) end
local function text(v) return string.format("nose %.3f, left %.3f, right %.3f m over the ground; CG %.3f m, %.3f m/s", gap(v, WHEELS.nose), gap(v, WHEELS.left), gap(v, WHEELS.right), v:get_altitude(ALTMODE.GROUND), v:get_groundspeed()) end
local function on_wheels(name, v)
	local n, l, r = wheels(v)
	check(name, math.abs(n) < 0.06 and math.abs(l) < 0.06 and math.abs(r) < 0.06 and v:get_groundspeed() < 0.05, text(v))
end

local function main()
	proc.wait_frames(2)
	local s = {}
	for _, n in ipairs({"DOWN", "UP", "DROP"}) do s[n] = vessel.get_interface(n) end
	log("DOWN as loaded: " .. text(s.DOWN)); log("UP as loaded: " .. text(s.UP))
	local up0 = s.UP:get_altitude(ALTMODE.GROUND)

	-- created on the runway
	local a, b = s.UP:get_equpos(), s.DROP:get_equpos()
	local st = s.UP:get_rawstatus(2)
	st:set({status = 1, surf_lng = 2 * b.lng - a.lng, surf_lat = 2 * b.lat - a.lat, surf_hdg = math.rad(330.01), arot = {x = 10, y = 0, z = 0}}) -- (arot: no orientation given)
	local made = vessel.get_interface(oapi.create_vessel("MADE", "Atlantis", st))
	proc.wait_frames(1)
	log("MADE as created: " .. text(made))
	made:add_force({x = 0, y = 1, z = 0}, {x = 0, y = 0, z = 0})

	-- the loaded ones are nudged awake; DROP comes down from 0.15 m at 1 m/s (its attitude set again a frame
	-- later: the status's angles don't hold it)
	s.DOWN:add_force({x = 0, y = 1, z = 0}, {x = 0, y = 0, z = 0})
	s.UP:add_force({x = 0, y = 1, z = 0}, {x = 0, y = 0, z = 0})
	local v = s.DROP
	local o
	st, o = v:get_status(2), v:local2global({x = 0, y = 0, z = 0})
	local u = vec.unit(st.rpos)
	local x, y, z = vec.sub(v:local2global({x = 1, y = 0, z = 0}), o), vec.sub(v:local2global({x = 0, y = 1, z = 0}), o), vec.sub(v:local2global({x = 0, y = 0, z = 1}), o)
	local R = {m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z}
	st.status, st.vrot = 0, {x = 0, y = 0, z = 0}
	st.arot = {x = math.atan2(R.m23, R.m33), y = -math.asin(R.m13), z = math.atan2(R.m12, R.m11)}
	st.rpos, st.rvel = vec.add(st.rpos, vec.mul(u, 0.15)), vec.add(st.rvel, vec.mul(u, -1))
	v:defset_status(st)
	proc.wait_frames(1)
	v:set_rotationmatrix(R)
	local t0, hit, top = oapi.get_simtime(), nil, -1
	while oapi.get_simtime() - t0 < 15 do
		proc.wait_frames(1)
		local _, l, r = wheels(s.DROP)
		if not hit and math.min(l, r) < 0.02 then hit = oapi.get_simtime() - t0 end
		if hit and oapi.get_simtime() - t0 > hit + 0.3 then top = math.max(top, math.min(l, r)) end
	end
	on_wheels("gear down", s.DOWN)
	check("gear up", math.abs(s.UP:get_altitude(ALTMODE.GROUND) - up0) < 0.1 and s.UP:get_altitude(ALTMODE.GROUND) > 2.5, string.format("CG %.3f m, as loaded %.3f m", s.UP:get_altitude(ALTMODE.GROUND), up0))
	check("touch-down", hit and top < 0.3, string.format("wheels down after %.2f s, then no higher than %.3f m", hit or -1, top))
	on_wheels("after the touch-down", s.DROP)
	on_wheels("created", made)
	log(failed and "FAILED" or "ALL PASSED")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
