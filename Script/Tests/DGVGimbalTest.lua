-- DeltaGlider V: the main engines' gimbals (Scenarios/Tests/DGVGimbalTest.scn). GV in orbit with a living module and a
-- hydrogen tank, which raise the centre of mass. Moments from the angular acceleration (the ship brought to rest before).
-- - manual at 0: full thrust pitches the ship up, by the centre of mass's height times the thrust; auto: it does not;
-- - by hand up and right: the nose goes where the pitch-up and yaw-right jets push it; the travel ends at 15 degrees;
-- - reactor 1 scrammed: the right engine alone turns to 14.9 degrees and does not yaw the ship; at 0 it does;
-- - no hydraulics: the bells stay where they are; auto to manual: they stay too.
local failed = false
local function log(s) oapi.write_log("DGVGimbalTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function main()
	proc.wait_frames(3)
	local v = vessel.get_interface("GV")
	local function ch(n) return v:get_channel(n) end
	local function set(n, x) return v:set_channel("sys:ctrl:gimbal_" .. n, x) end
	local function both(p, y) for _, e in ipairs({"l", "r"}) do set(e .. "_pitch", p); set(e .. "_yaw", y) end end
	local function moment()                       -- [Nm] pitch and yaw
		v:set_angvel({x = 0, y = 0, z = 0}); proc.wait_frames(2)
		local a, m, i = v:get_angularacc(), v:get_mass(), v:get_pmi()
		return a.x * m * i.x, a.y * m * i.y
	end
	local function jets(g) v:set_thrustergrouplevel(g, 1); proc.wait_frames(2); local p, y = moment(); v:set_thrustergrouplevel(g, 0); proc.wait_frames(2); return p, y end
	local up = jets(THGROUP.ATT_PITCHUP); local _, right = jets(THGROUP.ATT_YAWRIGHT)
	local function at(e) return ch("dgv:gimbal_" .. e .. "_pitch"), ch("dgv:gimbal_" .. e .. "_yaw") end
	check("auto", ch("sys:ctrl:gimbal_auto") == 1, "at the start")

	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(7)
	local F = v:get_thrustvector().z
	local p, y = moment(); local ap, ay = at("l")
	check("auto, both engines", F > 3.1e5 and math.abs(p) < 100 and math.abs(y) < 100 and ap < 0 and ap > -1 and math.abs(ay) < 0.01,
		string.format("%.0f kN: pitch %.0f Nm, yaw %.0f Nm; gimbals at %.3f, %.3f degrees", F / 1000, p, y, ap, ay))
	set("auto", 0); both(0, 0); proc.wait_simdt(1)
	local h = 7.15 * math.tan(math.rad(-ap))
	local p0 = moment()
	both(3, 0); proc.wait_simdt(1); local p3, y3 = moment()
	check("by hand up", p3 * up > 0 and math.abs(p3) > 1e5 and math.abs(y3) < 100, string.format("pitch %.0f Nm (the jets' up: %.0f)", p3, up))
	local got = p0 / (p3 - p0) * 7.15 * math.tan(math.rad(3))      -- (against a known turn: the inertia read leaves the payloads out)
	check("manual at 0", p0 * up > 0 and math.abs(got - h) < 0.02 * h, string.format("pitches up: the centre of mass %.4f m above the thrust (auto reckons %.4f)", got, h))
	both(0, 3); proc.wait_simdt(1); local _, y4 = moment()
	check("by hand right", y4 * right > 0 and math.abs(y4) > 1e5, string.format("yaw %.0f Nm (the jets' right: %.0f)", y4, right))
	set("l_pitch", 3); set("r_pitch", -3); proc.wait_simdt(1); local a = v:get_angularacc()
	check("apart", math.abs(a.z) > 0.05, string.format("up on the left, down on the right rolls: %.3f rad/s2", a.z))

	-- one engine
	both(0, 0)
	v:set_channel("sys:node:rx1_core", 750); proc.wait_simdt(2)
	local _, y0 = moment()
	check("one engine, manual at 0", ch("sys:rx:rx1") == 3 and math.abs(y0) > 2.5e5, string.format("yaw %.0f Nm", y0))
	set("auto", 1); proc.wait_simdt(3)
	p, y = moment(); ap, ay = at("r")
	check("one engine, auto", math.abs(y) < 200 and math.abs(p) < 200 and math.abs(math.abs(ay) - math.deg(math.atan(1.9 / 7.15))) < 0.05, string.format("yaw %.0f Nm, pitch %.0f Nm, at %.2f degrees", y, p, ay))

	-- the breaker of the hydraulics out: nothing moves
	v:set_channel("sys:ctrl:cb_hydraulics", 0); set("auto", 0); both(0, 0); proc.wait_simdt(2)
	local _, still = at("r")
	check("no hydraulics", math.abs(still - ay) < 1e-6, string.format("at %.2f degrees still", still))
	v:set_channel("sys:ctrl:cb_hydraulics", 1); proc.wait_simdt(3); _, still = at("r")
	check("hydraulics again", math.abs(still) < 1e-6, string.format("at %.2f degrees", still))
	check("travel", set("l_yaw", 40) ~= nil and ch("sys:ctrl:gimbal_l_yaw") <= 15, string.format("40 degrees asked for: %.0f", ch("sys:ctrl:gimbal_l_yaw")))
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
