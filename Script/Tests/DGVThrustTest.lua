-- DeltaGlider V M2 task 5 (Scenarios/Tests/DGVThrustTest.scn): reactors drive the main, hover and retro engines.
-- TV in a 400 km orbit, cold and dark (SYS PRESET cold):
-- - main and hover at full: no thrust (reactors off);
-- - quickstart: both reactors on at once; the main thrust ramps up over the reactors' 5 s ramp: under half at 1 s, full at 5.5 s;
-- - rx1's core forced past its scram temperature mid-burn: rx1 scrams, the thrust halves (the right engine only);
-- - rx2 switched off and on again: it is starting (240 s), so no main thrust at all;
-- - RCS side jets (nose and tail pairs): a sideways push of 4.4 kN that does not yaw; a yaw of 30 kNm (with a
--   0.56 kN sideways push: the tail's jets sit nearer the centre of mass than the nose's).

local failed = false
local function log(s) oapi.write_log("DGVThrustTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local FULL = 2 * 1.6e5 -- [N] both main engines in vacuum (the realistic DG's)

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("TV")
	local function fz() return v:get_thrustvector().z end
	local function fy() return v:get_thrustvector().y end
	check("cold", v:get_channel("sys:rx:rx1") == 0 and v:get_channel("sys:rx:rx2") == 0 and v:get_channel("sys:bus:main_a") == 0,
		string.format("reactors %d/%d, bus A %d (0: off)", v:get_channel("sys:rx:rx1"), v:get_channel("sys:rx:rx2"), v:get_channel("sys:bus:main_a")))
	v:set_thrustergrouplevel(THGROUP.HOVER, 1)
	proc.wait_simdt(1)
	local hy = fy()
	v:set_thrustergrouplevel(THGROUP.HOVER, 0)
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(1)
	check("no thrust cold", math.abs(fz()) < 1 and math.abs(hy) < 1, string.format("main at full: %.0f N; hover at full: %.0f N", fz(), hy))

	check("quickstart", v:do_action("quickstart"), "the action ran")
	proc.wait_simdt(1)
	local f1 = fz()
	proc.wait_simdt(4.5)
	local f5 = fz()
	check("ramp", f1 > 0.05 * FULL and f1 < 0.5 * FULL and f5 > 0.99 * FULL,
		string.format("%.0f N 1 s after quick start (%.0f pct), %.0f N at 5.5 s (%.1f pct of %.0f)", f1, 100 * f1 / FULL, f5, 100 * f5 / FULL, FULL))

	v:set_channel("sys:node:rx1_core", 750)
	proc.wait_simdt(0.5)
	local fs = fz()
	check("scram", v:get_channel("sys:rx:rx1") == 3 and math.abs(fs - 0.5 * FULL) < 0.01 * FULL,
		string.format("rx1 state %d (3: scrammed), thrust %.0f N (half: %.0f)", v:get_channel("sys:rx:rx1"), fs, 0.5 * FULL))

	v:set_channel("sys:ctrl:rx2", 0)
	proc.wait_simdt(0.2)
	v:set_channel("sys:ctrl:rx2", 1)
	proc.wait_simdt(2)
	check("starting", v:get_channel("sys:rx:rx2") == 1 and math.abs(fz()) < 1,
		string.format("rx2 state %d (1: starting), thrust %.0f N", v:get_channel("sys:rx:rx2"), fz()))
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)

	-- the side jets: couples from the angular acceleration (I = m PMI; the ship at rest), thrust as a difference
	proc.wait_simdt(0.5)
	local function fire(g)
		v:set_angvel({x = 0, y = 0, z = 0})
		proc.wait_simdt(0.1)
		local f0 = v:get_thrustvector()
		v:set_thrustergrouplevel(g, 1)
		proc.wait_simdt(0.2)
		local a, f1, m, pmi = v:get_angularacc(), v:get_thrustvector(), v:get_mass(), v:get_pmi()
		v:set_thrustergrouplevel(g, 0)
		proc.wait_simdt(0.3)
		return {x = a.x * m * pmi.x, y = a.y * m * pmi.y, z = a.z * m * pmi.z}, {x = f1.x - f0.x, y = f1.y - f0.y, z = f1.z - f0.z}
	end
	local tl, fl = fire(THGROUP.ATT_LEFT)
	check("rcs left", fl.x < -4.2e3 and fl.x > -4.7e3 and math.abs(tl.y) < 1.5e3,
		string.format("thrust x %.0f N (4.4 kN to the left), yaw couple %.0f Nm (pitch %.0f, roll %.0f)", fl.x, tl.y, tl.x, tl.z))
	local tr, fr = fire(THGROUP.ATT_RIGHT)
	check("rcs right", fr.x > 4.2e3 and fr.x < 4.7e3 and math.abs(tr.y) < 1.5e3,
		string.format("thrust x %.0f N, yaw couple %.0f Nm", fr.x, tr.y))
	local ty, fy_ = fire(THGROUP.ATT_YAWLEFT)
	local ty2 = fire(THGROUP.ATT_YAWRIGHT)
	check("rcs yaw", math.abs(math.abs(ty.y) - 3.0e4) < 1.5e3 and math.abs(ty.y + ty2.y) < 5e2 and math.abs(fy_.x) < 1e3,
		string.format("yaw left %.0f Nm, right %.0f Nm (30 kNm), side thrust %.0f N (pitch %.0f, roll %.0f)", ty.y, ty2.y, fy_.x, ty.x, ty.z))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
