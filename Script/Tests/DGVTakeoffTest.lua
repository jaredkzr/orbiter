-- DeltaGlider V take-off by the pilot's stick (Scenarios/Tests/DGVTakeoffTest.scn): four DG-Vs on the Cape's SLF, tanks
-- full, a fifth full and full, flown one after another as from a keyboard: the stick is fully back, neutral or fully
-- sideways, nothing between and nothing steadying it but the ship's own flight computer. The RCS is off (RCS mode 0).
-- A: the stick back from 60 m/s until 30 m up, then let go. B: the same, light. C: the stick held back from the brakes'
-- release (as an impatient pilot does), then rolled left and right and let go.
-- TD first: full pedals on the roll.
local failed = false
local function log(s) oapi.write_log("DGVTakeoffTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local deg = math.deg

local function takeoff(name, vback)
	local v = vessel.get_interface(name)
	oapi.set_focusobject(v:get_handle())
	proc.wait_simdt(2)
	check(name .. " stick", v:get_adcmode() == 7, "the control surfaces answer the stick from the start: mode " .. v:get_adcmode())
	v:set_rcsmode(0)
	local function aboard(n) return v:set_channel("dgv:passengers", n), v:get_channel("dgv:passengers") end
	local a, na = aboard(4)
	local b, nb = aboard(5)
	local c, nc = aboard(0)
	check(name .. " passengers", a and na == 4 and not b and nb == 4 and c and nc == 0, string.format("on the ground four board (%d), not five (%d), and leave (%d)", na, nb, nc))
	local rcs = v:get_propellanthandle(1)
	local r = {v = v, rcs0 = v:get_propellantmass(rcs), pmax = 0, wmax = 0, bank = 0, amax = 0, ground = 0, fell = 0}
	local h0, t0 = v:get_altitude(ALTMODE.GROUND), oapi.get_simtime()
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	local top, n = 0, 0
	function r.step(e, a)
		v:set_adclevel(AIRCTRL.ELEVATOR, e); v:set_adclevel(AIRCTRL.AILERON, a or 0)
		proc.wait_frames(1)
		local w, p, h = v:get_angvel(), deg(v:get_pitch()), v:get_altitude(ALTMODE.GROUND) - h0
		if v:get_groundcontact() and h < 1 then r.ground = math.max(r.ground, p) end
		r.pmax, r.wmax = math.max(r.pmax, p), math.max(r.wmax, math.abs(deg(w.x)))
		r.amax, r.bank = math.max(r.amax, deg(v:get_aoa())), math.max(r.bank, math.abs(deg(v:get_bank())))
		if not r.off and h > 1 then r.off, r.voff, r.poff = oapi.get_simtime() - t0, v:get_airspeed(), p end
		top = math.max(top, h); r.fell = math.max(r.fell, top - h); r.h = h
		n = n + 1
		if n % 50 == 0 then log(string.format("%s t %.0f h %.1f v %.0f pitch %.1f aoa %.1f bank %.1f rate %.1f/%.1f/%.1f stick %.0f", name, oapi.get_simtime() - t0, h,
			v:get_airspeed(), p, deg(v:get_aoa()), deg(v:get_bank()), deg(w.x), deg(w.y), deg(w.z), e)) end
	end
	while oapi.get_simtime() - t0 < 40 and (r.h or 0) < 30 do r.step(v:get_airspeed() >= vback and 1 or 0) end
	r.climb = r.h
	return r
end

local function lifted(name, r, vmax)
	check(name .. " lift-off", r.off ~= nil and r.voff < vmax and r.poff < 13, string.format("%.1f s after brake release at %.0f m/s (under %.0f), nose %.1f up", r.off or -1, r.voff or -1, vmax, r.poff or -1))
	check(name .. " tail", r.ground < 14, string.format("nose at most %.1f up on the wheels (the tail touches at 17)", r.ground))
	check(name .. " rotation", r.wmax < 9, string.format("the nose never turns faster than %.1f deg/s", r.wmax))
end

local function letgo(name, r, secs)
	local v, p0 = r.v, r.pmax
	local t0 = oapi.get_simtime()
	r.amax, r.bank, r.wmax = 0, 0, 0
	while oapi.get_simtime() - t0 < secs do r.step(0) end
	check(name .. " hands off", r.pmax < 30 and r.pmax - p0 < 8 and r.amax < 17 and r.bank < 5 and r.fell < 1 and r.h > r.climb + 50,
		string.format("%d s: nose at most %.1f up (%.1f when let go), angle of attack to %.1f, bank to %.1f, sank %.1f m, now %.0f m up", secs, r.pmax, p0, r.amax, r.bank, r.fell, r.h))
	check(name .. " rcs", r.rcs0 == v:get_propellantmass(v:get_propellanthandle(1)), "no RCS propellant used")
end

-- full pedals one way and the other on the roll, at 25 and at 60 m/s: it turns and stays on its wheels
local function pedals()
	local v = vessel.get_interface("TD")
	oapi.set_focusobject(v:get_handle())
	proc.wait_simdt(2)
	v:set_rcsmode(0)
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	local bank, turn, slow = 0, {}, 0
	for i, speed in ipairs({25, 60}) do
		while v:get_airspeed() < speed do proc.wait_frames(1) end
		for _, s in ipairs({1, -1, 0}) do
			local y0, t0 = v:get_yaw(), oapi.get_simtime()
			v:set_adclevel(AIRCTRL.RUDDER, s)
			while oapi.get_simtime() - t0 < 1.5 do
				proc.wait_frames(1); bank = math.max(bank, math.abs(deg(v:get_bank())))
			end
			local d = (deg(v:get_yaw() - y0) + 180) % 360 - 180
			if s ~= 0 then turn[#turn + 1] = d end
			if s == 0 then slow = math.max(slow, math.abs(deg(v:get_angvel().y))) end
		end
	end
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	v:set_wheelbrakelevel(1)
	check("TD pedals", bank < 4 and turn[1] > 1 and turn[2] < -1 and turn[3] > 0.5 and turn[4] < -0.5 and slow < 0.5 and v:get_groundcontact(),
		string.format("full right then left for 1.5 s: turned %.1f and %.1f deg at 25 m/s, %.1f and %.1f at 60, leaned at most %.1f, %.2f deg/s 1.5 s after letting go",
		turn[1], turn[2], turn[3], turn[4], bank, slow))
end

local function main()
	proc.wait_frames(2)
	pedals()
	local r = takeoff("TA", 60)
	lifted("TA", r, 112); letgo("TA", r, 15)
	r.v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	r = takeoff("TB", 50)
	lifted("TB", r, 106); letgo("TB", r, 15)
	r.v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	r = takeoff("TC", 0)
	lifted("TC", r, 112); letgo("TC", r, 8)
	-- roll right (the stock DG's way: bank falls), hold, back
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 1.5 do r.step(0, 1) end
	local b1 = deg(r.v:get_bank())
	while oapi.get_simtime() - t0 < 3.5 do r.step(0, 0) end
	local b2, w2 = deg(r.v:get_bank()), deg(r.v:get_angvel().z)
	while oapi.get_simtime() - t0 < 5 do r.step(0, -1) end
	check("TC roll", b1 < -10 and math.abs(w2) < 3 and deg(r.v:get_bank()) > b2 + 10, string.format("1.5 s of aileron: bank %.0f, 2 s after letting go %.0f at %.1f deg/s, back to %.0f",
		b1, b2, w2, deg(r.v:get_bank())))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
