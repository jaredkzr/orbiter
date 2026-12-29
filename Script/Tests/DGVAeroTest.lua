-- DeltaGlider V aerodynamics (Scenarios/Tests/DGVAeroTest.scn): the hull's own numbers (DgvHull.h AERO_*, MASS_*)
-- and the flight computer (DeltaGliderV::FlightControl), which holds an angle of attack: hands off the one that
-- carries the weight (at most 5 degrees; above Mach 4 no less than the elevons can raise the nose from, about 7), the trim up to 40 more, the stick +-25, within +9 g and -3 g. The ship is put in the air at each case's height and
-- speed, engines off. Angles in degrees; rates in rad/s.

local failed = false
local function log(s) oapi.write_log("DGVAeroTest: " .. s) end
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

local function neutral(v)
	for _, c in ipairs({AIRCTRL.ELEVATOR, AIRCTRL.ELEVATORTRIM, AIRCTRL.AILERON, AIRCTRL.RUDDER}) do v:set_adclevel(c, 0) end
end

-- fly secs with the controls held at ctl ({[AIRCTRL.x] = level}); returns the extremes over the last `tail` seconds
-- and the greatest lift in g over the whole time
local function fly(v, secs, ctl, tail)
	local r = {amin=1e9, amax=-1e9, bmax=0, g=0, w=0}
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < secs do
		for c, l in pairs(ctl or {}) do v:set_adclevel(c, l) end
		proc.wait_frames(1)
		local a, b, w = math.deg(v:get_aoa()), math.deg(v:get_slipangle()), v:get_angvel()
		r.g = math.max(r.g, math.abs(v:get_lift()) / (v:get_mass() * 9.81))
		if oapi.get_simtime() - t0 >= secs - tail then
			r.amin, r.amax, r.bmax = math.min(r.amin, a), math.max(r.amax, a), math.max(r.bmax, math.abs(b))
			r.w = math.max(r.w, math.abs(w.x), math.abs(w.y), math.abs(w.z))
		end
	end
	return r
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local v = vessel.get_interface("AV")
	local r
	local VESSELS = vessel.get_count()

	-- ---- Mach 0.45, 3 km
	neutral(v); launch(v, 3000, 150, 0, 5)
	r = fly(v, 12, nil, 6)
	check("glide", r.amin > 1.5 and r.amax < 5.5 and r.amax - r.amin < 3 and r.bmax < 0.5 and math.abs(math.deg(v:get_pitch())) < 12,
		string.format("hands off: angle of attack %.1f to %.1f, slip under %.2f, nose at %.1f after 12 s", r.amin, r.amax, r.bmax, math.deg(v:get_pitch())))

	launch(v, 3000, 150, 0, 5)
	r = fly(v, 3, {[AIRCTRL.ELEVATOR] = 1}, 1)
	check("pull", r.g > 5 and r.g < 9.8, string.format("full stick at 150 m/s: %.1f g (limited to 9)", r.g))
	neutral(v)
	-- fast and low: the limit is reached, not passed, and the ship stays whole (it breaks at 12)
	for _, V in ipairs({250, 300}) do
		neutral(v); launch(v, 1500, V, 0, 1); fly(v, 1.5, nil, 1)   -- (the stick and the elevons at rest)
		r = fly(v, 2, {[AIRCTRL.ELEVATOR] = 1}, 1.5)
		check("fast pull", r.g > 7.5 and r.g < 10, string.format("full stick at %d m/s: %.1f g, angle of attack to %.1f", V, r.g, r.amax))
		neutral(v); launch(v, 1500, V, 0, 1); fly(v, 1.5, nil, 1)   -- (the stick and the elevons at rest)
		r = fly(v, 2, {[AIRCTRL.ELEVATOR] = -1}, 1.5)
		check("fast push", r.g > 2 and r.g < 4, string.format("full stick forward at %d m/s: %.1f g, angle of attack to %.1f", V, r.g, r.amin))
		neutral(v)
	end
	check("whole", vessel.get_interface("AV") ~= nil and vessel.get_count() == VESSELS, "no piece broke off")

	launch(v, 3000, 150, 0, 5, {x=0, y=0.15, z=0})
	r = fly(v, 10, nil, 3)
	check("slip", r.bmax < 1.5, string.format("7 to 10 s after a kick of 0.15 rad/s in yaw: slip under %.2f", r.bmax))

	launch(v, 3000, 150, 0, 5); fly(v, 1, nil, 1)
	fly(v, 1.5, {[AIRCTRL.AILERON] = 1}, 1)
	local w = v:get_angvel()
	check("roll", w.z > 0.4 and w.z < 2.5 and v:get_bank() < 0, string.format("full aileron 1.5 s: %.2f rad/s, bank %.0f (the stock DG's way)", w.z, math.deg(v:get_bank())))
	neutral(v)

	-- ---- Mach 2, 16 km
	launch(v, 16000, 590, 0, 4)
	r = fly(v, 15, nil, 8)
	check("mach2", r.amin > 0 and r.amax < 4 and r.bmax < 0.5 and r.w < 0.1 and math.abs(math.deg(v:get_pitch())) < 8,
		string.format("hands off: angle of attack %.1f to %.1f, slip under %.2f, nose at %.1f after 15 s", r.amin, r.amax, r.bmax, math.deg(v:get_pitch())))
	launch(v, 16000, 590, 0, 1)
	r = fly(v, 3, {[AIRCTRL.ELEVATOR] = 1}, 1)
	check("mach2 pull", r.g > 4 and r.g < 9.8, string.format("full stick: %.1f g, angle of attack to %.1f", r.g, r.amax))
	neutral(v)

	-- ---- Mach 7 at a low angle, a kick in yaw and roll
	launch(v, 40000, 2400, 3, 10, {x=0, y=0.02, z=0.02})
	r = fly(v, 40, nil, 15)
	check("mach7 low", r.amin > 4 and r.amax < 8 and r.bmax < 1 and math.abs(math.deg(v:get_bank())) < 30, string.format("hands off: angle of attack %.1f to %.1f, slip under %.2f, bank %.0f", r.amin, r.amax, r.bmax, math.deg(v:get_bank())))

	-- ---- Mach 7, 40 km: trim 0.4 is 21 degrees (the nearest angle it can balance)
	launch(v, 40000, 2400, 3, 20)
	r = fly(v, 25, {[AIRCTRL.ELEVATORTRIM] = 0.4}, 10)
	check("mach7", r.amin > 18 and r.amax < 26 and r.bmax < 0.5, string.format("trim 0.4: angle of attack %.1f to %.1f (21 commanded)", r.amin, r.amax))

	-- ---- entry, Mach 25, 75 km, a kick in yaw and roll
	launch(v, 75000, 7400, 1, 39, {x=0, y=0.05, z=0.05})
	r = fly(v, 45, {[AIRCTRL.ELEVATORTRIM] = 1}, 15)
	check("entry", r.amin > 36 and r.amax < 48 and r.bmax < 1, string.format("full trim: angle of attack %.1f to %.1f, slip under %.2f", r.amin, r.amax, r.bmax))
	neutral(v)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL script error: " .. tostring(err)); failed = true end
log(failed and "FAILED" or "all checks passed")
oapi.exit(failed and 1 or 0)
