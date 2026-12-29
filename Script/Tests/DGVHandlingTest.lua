-- DeltaGlider V, handling (Scenarios/Tests/DGVHandlingTest.scn): six DG-Vs on a salt flat; run with structural damage too
-- (Damage.DGVHandlingTest).
-- - REST stands on its struts: pushed in by the weight, level, still;
-- - SOFT and HARD touch down at 1 and 4 m/s: the struts take it, the tyres come up to the speed they roll at, nothing breaks;
--   SOFT brakes to a stop, its wheels with it;
-- - SLOW glides at 60 m/s, gear down, no thrust: the stick rolls and pitches it; the wheels stop when the gear is raised;
-- - VEC, the same with half thrust, steers with the engines too, and with that switched off does not;
-- - FAST, rolling at 100 deg/s at Mach 0.9, pulls and rolls: no part is lost.
local failed = false
local function log(s) oapi.write_log("DGVHandlingTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local earth, R

-- put v at height alt [m] over where it is, flying east at speed [m/s] through the air, its path dive degrees below
-- the horizon and its nose pitch degrees above it, turning at vrot [rad/s]
local function launch(v, alt, speed, dive, pitch, vrot)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local function tilt(a) return vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a))), vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a))) end
	local path = tilt(-math.rad(dive))
	local z, y = tilt(math.rad(pitch))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = vrot or {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(path, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local S = {}
	for _, n in ipairs({"SOFT", "HARD", "SLOW", "VEC", "FAST", "REST"}) do
		S[n] = vessel.get_interface(n); oapi.set_focusobject(S[n]:get_handle()); proc.wait_frames(4)       -- (their systems start)
	end
	proc.wait_simdt(4)
	local function strut(v, k) return v:get_channel("dgv:strut_" .. k) end
	local function lost(v) local s = ""; for i = 1, v:get_partcount() - 1 do local p = v:get_partinfo(i); if p.flags % 2 == 1 then s = s .. " " .. p.name end end; return s end
	local v = S.REST
	local n, l, r = strut(v, "n"), strut(v, "l"), strut(v, "r")
	check("at rest", n > 0.03 and n < 0.15 and l > 0.1 and l < 0.25 and math.abs(l - r) < 0.03 and v:get_groundspeed() < 0.05, string.format("struts in by %.2f, %.2f, %.2f m", n, l, r))

	local function base(s) return s:get_altitude() - s:get_altitude(1) end
	local soft, hard = base(S.SOFT), base(S.HARD)
	launch(S.SOFT, soft + 3.4, 75, math.deg(1 / 75), 8)
	launch(S.HARD, hard + 3.4, 75, math.deg(4 / 75), 8)
	launch(S.SLOW, 2500, 60, 4, 8)
	launch(S.VEC, 2500, 60, 0, 10); S.VEC:set_thrustergrouplevel(THGROUP.MAIN, 0.5)
	launch(S.FAST, 3000, 300, 0, 2, {x = 0, y = 0, z = 1.8}); S.FAST:set_propellantmass(S.FAST:get_propellanthandle(0), 5000); S.FAST:set_thrustergrouplevel(THGROUP.MAIN, 0.8)
	local t0 = oapi.get_simtime()
	local in1, in4, wheels, roll, pull, vec, spin0 = 0, 0, 0, 0, 0, 0, 0
	while oapi.get_simtime() - t0 < 8 do
		local t = oapi.get_simtime() - t0
		S.SLOW:set_adclevel(AIRCTRL.AILERON, t > 1 and t < 2 and 1 or 0)
		S.SLOW:set_adclevel(AIRCTRL.ELEVATOR, t > 3.5 and t < 5 and 1 or 0)
		S.VEC:set_adclevel(AIRCTRL.AILERON, t > 1 and t < 2 and 1 or 0)
		S.FAST:set_adclevel(AIRCTRL.ELEVATOR, 1); S.FAST:set_adclevel(AIRCTRL.AILERON, t < 3 and 1 or t < 5 and -1 or 0)
		proc.wait_frames(1)
		if t > 0.1 then in1, in4 = math.max(in1, strut(S.SOFT, "l")), math.max(in4, strut(S.HARD, "l")) end
		wheels = math.max(wheels, S.HARD:get_channel("dgv:wheel_l"))
		if t > 1 and t < 2 then roll = math.max(roll, math.deg(S.SLOW:get_angvel().z)) end
		if t > 3.5 and t < 5 then pull = math.max(pull, math.deg(S.SLOW:get_angvel().x)) end
		vec = math.max(vec, math.abs(S.VEC:get_channel("dgv:gimbal_l_pitch") - S.VEC:get_channel("dgv:gimbal_r_pitch")))
	end
	check("touch-down", in4 > 0.12 and in4 < 0.35 and lost(S.HARD) == "" and lost(S.SOFT) == "", string.format("at 4 m/s: struts in by %.2f m, lost:%s", in4, lost(S.HARD)))
	check("wheels", math.abs(wheels * 0.37 - 74) < 4, string.format("up to %.0f rad/s: %.0f m/s at the tyre", wheels, wheels * 0.37))
	check("slow roll", roll > 25, string.format("%.0f deg/s at 60 m/s, gear down, no thrust", roll))
	check("slow pull", pull > 7, string.format("%.0f deg/s", pull))
	check("fast roll and pull", lost(S.FAST) == "", "lost:" .. lost(S.FAST))
	check("vectoring", vec > 2, string.format("the engines %.1f degrees apart to roll", vec))

	-- vectoring off: they stay together. The gear up: its wheels, still turning, stop
	S.VEC:set_channel("sys:ctrl:gimbal_vector", 0); proc.wait_simdt(1); vec = 0
	launch(S.SLOW, 2500, 90, 0, 5); launch(S.VEC, 2500, 60, 0, 10)
	oapi.set_focusobject(S.VEC:get_handle())
	S.SOFT:set_wheelbrakelevel(1)
	for i = 1, 60 do
		S.VEC:set_adclevel(AIRCTRL.AILERON, 1); proc.wait_frames(1)
		vec = math.max(vec, math.abs(S.VEC:get_channel("dgv:gimbal_l_pitch") - S.VEC:get_channel("dgv:gimbal_r_pitch")))
	end
	check("vectoring off", vec < 0.01, string.format("%.2f degrees apart", vec))
	launch(S.HARD, hard + 60, 90, -3, 6); proc.wait_simdt(0.5)
	spin0 = S.HARD:get_channel("dgv:wheel_l"); S.HARD:set_channel("dgv:gear", 0); proc.wait_simdt(3)
	check("gear up", spin0 > 50 and S.HARD:get_channel("dgv:wheel_l") == 0 and S.HARD:get_channel("dgv:wheel_n") == 0, string.format("%.0f rad/s, then %.0f", spin0, S.HARD:get_channel("dgv:wheel_l")))
	proc.wait_simdt(14)
	check("stopped", S.SOFT:get_groundspeed() < 0.1 and math.abs(S.SOFT:get_channel("dgv:wheel_l")) < 0.5 and lost(S.SOFT) == "", string.format("%.2f m/s, wheels %.2f rad/s", S.SOFT:get_groundspeed(), S.SOFT:get_channel("dgv:wheel_l")))
end
local ok, err = xpcall(main, debug.traceback)
if not ok then check("run", false, tostring(err)) end
oapi.exit(failed and 1 or 0)
