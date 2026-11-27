-- The kit pilot ship (Scenarios/Tests/KitPilotTest.scn): a definition of the
-- stock kit's five pilot parts. It loads with the part files' own collision
-- hulls (no decomposition), stands on its legs, test-fires, and deploys its
-- legs. Expected numbers: Script/Tests/KitPilot_expect.lua, written with the
-- definition by Utils/PartKit/pilotdef.py.

local failed = false
local function log(s) oapi.write_log("KitPilotTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, tol) return a and b and math.abs(a - b) <= tol end
local function ch(v, name) return v:get_channel(name) end
local expect = dofile("Script/Tests/KitPilot_expect.lua")

local function parts(v)
	local p = {}
	for i = 0, v:get_partcount() - 1 do
		local q = v:get_partinfo(i)
		p[q.name] = q
	end
	return p
end

-- the angle [deg] between the ship's axis (+z) and the local vertical
local function tilt(v)
	local earth = oapi.get_objhandle("Earth")
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(earth)))
	local axis = vec.unit(vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:get_globalpos()))
	return math.deg(math.acos(math.min(1, vec.dotp(up, axis))))
end

local function main()
	proc.wait_frames(2)
	local pad, orb = vessel.get_interface("PAD"), vessel.get_interface("ORB")

	-- ---- the structure: the part tree, every part with the part file's hulls
	local p = parts(pad)
	check("structure", pad:get_partcount() == expect.nparts, string.format("%d parts (the definition's %d)", pad:get_partcount(), expect.nparts))
	for name, e in pairs(expect.parts) do
		local q = p[name]
		check("structure", q ~= nil and q.nhull == e.nhull and near(q.mass, e.mass, 1e-6),
			string.format("part %s: %s hulls (the part file's %d, none from decomposition), %s kg", name, q and q.nhull or "-", e.nhull, q and string.format("%.1f", q.mass) or "-"))
	end
	check("mass", near(pad:get_emptymass(), expect.emptymass, 1e-6), string.format("empty mass %.1f kg (the parts' sum)", pad:get_emptymass()))

	-- ---- standing on the legs
	proc.wait_simdt(8)
	local foot = pad:get_touchdownpoints(0).pos
	local alt = pad:get_altitude(ALTMODE.GROUND)
	check("stand", near(foot.z, expect.footz, 1e-3), string.format("the touchdown set in use is the legs' (first point z %.3f, expected %.3f)", foot.z, expect.footz))
	check("stand", pad:get_groundcontact() and near(alt, -foot.z, 0.25), string.format("on the ground: the centre of gravity %.3f m up (the feet %.3f m below it)", alt, -foot.z))
	check("stand", tilt(pad) < 3.0, string.format("upright: %.3f deg from the vertical (the pad is not quite level)", tilt(pad)))
	local a0 = alt
	proc.wait_simdt(4)
	check("stand", near(pad:get_altitude(ALTMODE.GROUND), a0, 0.01), string.format("at rest (%.4f m in 4 s)", pad:get_altitude(ALTMODE.GROUND) - a0))

	-- ---- a test fire on the pad: low thrust, it stays down
	local m0 = pad:get_mass()
	pad:set_thrustergrouplevel(THGROUP.MAIN, 0.15)
	proc.wait_simdt(3)
	local f = vec.length(pad:get_thrustvector())
	check("test fire", f > 0.1 * expect.thrust and f < 0.16 * expect.thrust, string.format("thrust %.0f kN at 15 %% (sea level)", f / 1e3))
	check("test fire", pad:get_mass() < m0 - 50, string.format("propellant burnt: %.0f kg", m0 - pad:get_mass()))
	check("test fire", pad:get_groundcontact() and near(pad:get_altitude(ALTMODE.GROUND), a0, 0.1) and tilt(pad) < 3.0, "still standing")
	pad:set_thrustergrouplevel(THGROUP.MAIN, 0)

	-- ---- in orbit: the legs deploy by their key
	local z0 = orb:get_touchdownpoints(0).pos.z
	check("legs", ch(orb, "anim:gear") == 0 and near(z0, expect.nozzlez, 1e-3), string.format("folded at the start (gear %.2f; the touchdown set is the nozzle's, z %.3f)", ch(orb, "anim:gear"), z0))
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_simdt(1)
	local g = ch(orb, "anim:gear")
	check("legs", g > 0.1 and g < 0.5, string.format("G: deploying (%.3f after 1 s)", g))
	proc.wait_simdt(4)
	check("legs", ch(orb, "anim:gear") == 1 and near(orb:get_touchdownpoints(0).pos.z, expect.footz, 1e-3),
		string.format("deployed (gear %.2f): the touchdown points are the feet (z %.3f)", ch(orb, "anim:gear"), orb:get_touchdownpoints(0).pos.z))

	-- ---- ... and a burn at full thrust
	local v0, m1 = orb:get_globalvel(), orb:get_mass()
	orb:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(0.1)
	local fv = vec.length(orb:get_thrustvector())
	check("burn", near(fv, expect.thrust, 0.01 * expect.thrust), string.format("vacuum thrust %.0f kN (the engine's %.0f)", fv / 1e3, expect.thrust / 1e3))
	local tv = orb:get_thrustvector()
	check("burn", tv.z > 0.99 * fv, "along the ship's axis")
	proc.wait_simdt(1.9)
	orb:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check("burn", orb:get_mass() < m1 - 500, string.format("propellant burnt: %.0f kg in 2 s", m1 - orb:get_mass()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
