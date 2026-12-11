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
local PITCHUP, BANKRIGHT = 1, 1   -- the sign of the angular velocity about x for pitch up, about z for bank right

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
	check("legs", ch(orb, "anim:deploy") == 0 and near(z0, expect.nozzlez, 1e-3), string.format("folded at the start (deploy %.2f; the touchdown set is the base's, on the nozzle's rim, z %.3f)", ch(orb, "anim:deploy"), z0))
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_simdt(1)
	local g = ch(orb, "anim:deploy")
	check("legs", g > 0.1 and g < 0.5, string.format("G: deploying (%.3f after 1 s)", g))
	proc.wait_simdt(4.5)   -- (the leg type's deploy animation: 5 s)
	check("legs", ch(orb, "anim:deploy") == 1 and near(orb:get_touchdownpoints(0).pos.z, expect.footz, 1e-3),
		string.format("deployed (deploy %.2f): the touchdown points are the feet (z %.3f)", ch(orb, "anim:deploy"), orb:get_touchdownpoints(0).pos.z))

	-- ---- the engine's thruster and the pod's attitude jets are given in their parts' frames: they are
	-- where the parts are
	check("jets", orb:get_thrustercount() == expect.nthrusters, string.format("%d thrusters (the engine and the pod's jets)", orb:get_thrustercount()))
	-- (the jets sit in the 30 degree cone's wall: all of them push a little aft, none forward)
	check("jets", orb:get_groupthrustercount(THGROUP.ATT_PITCHUP) == 4 and orb:get_groupthrustercount(THGROUP.ATT_BANKRIGHT) == 4
		and orb:get_groupthrustercount(THGROUP.ATT_BACK) == 8 and orb:get_groupthrustercount(THGROUP.ATT_FORWARD) == 0,
		string.format("four jets in the pitch-up and bank-right groups, eight push back, none forward (%d %d %d %d)", orb:get_groupthrustercount(THGROUP.ATT_PITCHUP),
			orb:get_groupthrustercount(THGROUP.ATT_BANKRIGHT), orb:get_groupthrustercount(THGROUP.ATT_BACK), orb:get_groupthrustercount(THGROUP.ATT_FORWARD)))
	for _, e in ipairs(expect.thrusterpos) do
		local h = orb:get_thrusterhandle(e.index)
		local p, d = orb:get_thrusterpos(h), orb:get_thrusterdir(h)
		check("jets", vec.length(vec.sub(p, e.pos)) < 2e-3 and vec.length(vec.sub(d, e.dir)) < 1e-3,
			string.format("thruster %s at %.3f %.3f %.3f, pushing %.3f %.3f %.3f (its part's frame, placed with the part)", e.id, p.x, p.y, p.z, d.x, d.y, d.z))
	end

	-- ---- the jets work: they draw on the pod's own tank (the second one), and a group turns the ship
	-- the way its name says (angular velocity in the ship's frame: x pitch, y yaw, z bank)
	local jet = orb:get_thrusterhandle(1)
	check("jets", orb:get_thrusterresource(jet) == orb:get_propellanthandle(1) and orb:get_propellantmass(orb:get_propellanthandle(1)) > 0,
		string.format("the jets' tank is the pod's (%.0f kg in it)", orb:get_propellantmass(orb:get_propellanthandle(1))))
	orb:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 1)
	check("jets", orb:get_thrusterlevel(jet) == 1 or orb:get_thrustergrouplevel(THGROUP.ATT_PITCHUP) == 1, "the pitch-up group takes its level")
	local m2 = orb:get_propellantmass(orb:get_propellanthandle(1))
	proc.wait_simdt(2)
	orb:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0)
	local w = orb:get_angvel()
	check("jets", w.x * PITCHUP > 2e-4 and math.abs(w.y) < 0.1 * math.abs(w.x) and math.abs(w.z) < 0.1 * math.abs(w.x),
		string.format("pitch up for 2 s: the ship turns about x (%.5f %.5f %.5f rad/s)", w.x, w.y, w.z))
	check("jets", orb:get_propellantmass(orb:get_propellanthandle(1)) < m2, "and the pod's tank is drawn on")
	orb:set_thrustergrouplevel(THGROUP.ATT_PITCHDOWN, 1)
	proc.wait_simdt(2)
	orb:set_thrustergrouplevel(THGROUP.ATT_PITCHDOWN, 0)
	local w1 = orb:get_angvel()
	check("jets", math.abs(w1.x) < 0.1 * math.abs(w.x), string.format("pitch down for 2 s stops it (%.5f rad/s about x)", w1.x))
	orb:set_thrustergrouplevel(THGROUP.ATT_BANKRIGHT, 1)
	proc.wait_simdt(2)
	orb:set_thrustergrouplevel(THGROUP.ATT_BANKRIGHT, 0)
	local w2 = orb:get_angvel()
	check("jets", w2.z * BANKRIGHT > 2e-4 and math.abs(w2.x - w1.x) < 0.1 * math.abs(w2.z) and math.abs(w2.y - w1.y) < 0.1 * math.abs(w2.z),
		string.format("bank right for 2 s: the ship turns about z (%.5f %.5f %.5f rad/s)", w2.x, w2.y, w2.z))

	-- ---- tanks a scenario does not name: a definition's vessel keeps them at their initial fill, when
	-- it names some by id (ORB, above: 120 kg in the pod's tank) and [catalogue] when it has no tank
	-- line at all (NONE); with a PRPLEVEL index line, and for vessels without a definition, Orbiter's
	-- classic convention holds (they are empty)
	local function fill(name)
		local v = vessel.get_interface(name)
		local t = {}
		for i = 0, v:get_propellantcount() - 1 do
			local h = v:get_propellanthandle(i)
			t[i + 1] = v:get_propellantmass(h) / v:get_propellantmaxmass(h)
		end
		return t
	end
	local t = fill("PAD")
	check("tanks", near(t[1], 0.6, 0.01) and near(t[2], 1, 1e-6), string.format("PAD names both: %.2f and %.2f", t[1], t[2]))
	t = fill("IDX")
	check("tanks", near(t[1], 0.5, 1e-6) and t[2] == 0, string.format("a definition's vessel with PRPLEVEL 0:0.5: %.2f, the unlisted tank %.2f (empty)", t[1], t[2]))
	t = fill("NONE")
	check("tanks", t[1] == 1 and t[2] == 1, string.format("a definition's vessel with no tank line: %.2f and %.2f (the definition's initial fill)", t[1], t[2]))
	t = fill("GL")
	local rest = 0
	for i = 2, #t do rest = rest + t[i] end
	check("tanks", #t >= 2 and near(t[1], 0.5, 1e-6) and rest == 0, string.format("a classic vessel (Delta-glider, %d tanks) with PRPLEVEL 0:0.5: %.2f, the others empty", #t, t[1]))
	t = fill("GLN")
	rest = 0
	for i = 1, #t do rest = rest + t[i] end
	check("tanks", rest == 0, "a classic vessel with no tank line: all empty")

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
