-- The tremble of a ship in the air (Scenarios/Tests/RumbleTest.scn, Rumble.h): there in the stall and at the peak of an
-- entry, slight, zero on average; no propellant spent on it, no trace in the ship's own state; none in vacuum, at high
-- time acceleration, on the ground. The DeltaGlider V, engines off, as in DGVAeroTest.

local failed = false
local function log(s) oapi.write_log("RumbleTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local earth, R

-- over where it is, flying east (DGVAeroTest.lua)
local function launch(v, alt, speed, dive, pitch)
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
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(path, speed))
	st.arot = {x=math.atan2(z.y, z.z), y=-math.asin(z.x), z=math.atan2(y.x, x.x)}
	v:defset_status(st)
end

local function fly(v, secs, ctl, hold)
	local r = {n=0, d=0, a=0, sum={x=0, y=0, z=0}, w=0, aoa=0}
	local m0, t0 = v:get_mass(), oapi.get_simtime()
	while oapi.get_simtime() - t0 < secs do
		for c, l in pairs(ctl or {}) do v:set_adclevel(c, l) end
		if hold then hold() end
		proc.wait_frames(1)
		local d, a = v:get_rumble()
		r.n = r.n + 1
		r.d, r.a = math.max(r.d, vec.length(d)), math.max(r.a, vec.length(a))
		r.sum = vec.add(r.sum, a)
		r.w = math.max(r.w, vec.length(v:get_angvel()))
		local f = v:get_feltacc()                              -- (what is felt aboard, of the capybara too: from step to step)
		if r.f then r.shake = math.max(r.shake or 0, vec.length(vec.sub(f, r.f))) end
		r.f = f
		r.aoa = math.deg(v:get_aoa())
	end
	r.mean = vec.length(r.sum) / r.n
	r.fuel = m0 - v:get_mass()
	return r
end
local function say(r) return string.format("up to %.1f mm, %.2f deg (mean %.4f); angle of attack %.2f, rates to %.3f rad/s, %.4f kg of propellant", r.d * 1000, math.deg(r.a), math.deg(r.mean), r.aoa, r.w, r.fuel) end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local v = vessel.get_interface("AV")
	check("ground", fly(v, 1).d == 0, "none on the ground")

	launch(v, 6000, 170, 0, 5)
	local r = fly(v, 5)
	check("glide", r.d < 1e-5, "attached flow: " .. say(r))

	-- the stick held back: the flight computer stops short of the stall
	launch(v, 9000, 100, 20, 10)
	fly(v, 6, {[AIRCTRL.ELEVATORTRIM] = 1, [AIRCTRL.ELEVATOR] = 1})
	r = fly(v, 15, {[AIRCTRL.ELEVATORTRIM] = 1, [AIRCTRL.ELEVATOR] = 1})
	local warned = r.d
	check("stall held off", r.aoa > 15 and r.aoa < 25 and r.a < math.rad(0.1), say(r))
	check("limit felt", r.d > 0.0004 and r.d < 0.002 and r.mean < 0.05 * r.a, string.format("a faint shake there, up to %.2f mm", r.d * 1000))

	-- within the limits: none, in a glide nor in a good pull
	launch(v, 4000, 150, 0, 6)
	fly(v, 3, {[AIRCTRL.ELEVATORTRIM] = 0, [AIRCTRL.ELEVATOR] = 0.2}) -- (the last one fades)
	r = fly(v, 5, {[AIRCTRL.ELEVATORTRIM] = 0, [AIRCTRL.ELEVATOR] = 0.2})
	check("no shake within", r.d < 1e-4, "a fifth of the stick: " .. say(r))

	-- let go of, the trim still back: gone; on the hover engines: none
	local back = {[AIRCTRL.ELEVATORTRIM] = 0.5, [AIRCTRL.ELEVATOR] = 1}
	launch(v, 9000, 100, 20, 10); fly(v, 6, back)
	check("limit felt again", fly(v, 3, back).d > 0.0003, "trimmed back, the stick too")
	back[AIRCTRL.ELEVATOR] = 0
	fly(v, 3, back)
	r = fly(v, 3, back)
	check("let go", r.d < 1e-4, say(r))
	back[AIRCTRL.ELEVATOR] = 1
	launch(v, 9000, 100, 20, 10)
	v:set_thrustergrouplevel(THGROUP.HOVER, 0.05); fly(v, 4, back)
	r = fly(v, 4, back)
	check("hover", r.d < 0.5 * warned, "on the hover engines only what the flow does: " .. say(r))
	v:set_thrustergrouplevel(THGROUP.HOVER, 0)

	-- nearly empty the centre of mass is aft and the limit lower: felt there as well
	local tank = v:get_propellanthandle(0)
	local full = v:get_propellantmass(tank)
	v:set_propellantmass(tank, 50)
	launch(v, 9000, 100, 20, 10); fly(v, 6, back)
	r = fly(v, 6, back)
	check("limit felt empty", r.d > 0.0004 and r.aoa < 20 and r.a < math.rad(0.1), "held short of the stall there too: " .. say(r))
	v:set_propellantmass(tank, full)
	for c in pairs(back) do v:set_adclevel(c, 0) end

	-- the stall: put there again in every step, with the jets off (the flight computer would leave it)
	local jets = v:get_rcsmode()
	v:set_rcsmode(0)
	local function stalled() launch(v, 9000, 100, 20, 20) end
	fly(v, 2, nil, stalled)
	r = fly(v, 15, nil, stalled)
	check("stall", r.aoa > 30 and r.a > math.rad(0.1) and r.a < math.rad(1) and r.d > 0.0005 and r.d < 0.02 and r.mean < 0.05 * r.a, say(r))
	check("stall stronger", r.d > 1.5 * warned, "more than the shake at the limit")
	check("stall felt", r.shake < 0.5, string.format("the felt acceleration changes by up to %.2f m/s2 in a step: no tremble in it", r.shake))
	v:set_rcsmode(jets)
	for _, c in ipairs({AIRCTRL.ELEVATOR, AIRCTRL.ELEVATORTRIM}) do v:set_adclevel(c, 0) end

	-- the entry, the attitude jets stopping every rotation: they have nothing to do with the tremble (as real forces it
	-- took them 0.29 kg)
	launch(v, 80000, 7400, 0.5, 20)
	fly(v, 8)
	v:set_navmode(NAVMODE.KILLROT, true)
	r = fly(v, 30)
	check("entry", r.d > 0.0002 and r.d < 0.01 and r.mean < 0.05 * r.a, say(r))
	check("entry fuel", r.fuel < 0.23, "the attitude jets take no notice")
	v:set_navmode(NAVMODE.KILLROT, false)

	-- time acceleration
	oapi.set_tacc(10); fly(v, 5)
	r = fly(v, 5)
	check("warp", r.d < 1e-6, "none at 10x")
	oapi.set_tacc(1)

	launch(v, 400000, 7600, 0, 0)
	fly(v, 5)
	r = fly(v, 5)
	check("vacuum", r.d == 0, "none in orbit")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL script error: " .. tostring(err)); failed = true end
log(failed and "FAILED" or "all checks passed")
oapi.exit(failed and 1 or 0)
