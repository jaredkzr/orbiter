-- [r19] design 19 acceptance fix group C (B3): a Creator spaceplane flies home (Scenarios/Tests/SpaceplaneEntry.scn).
-- The Future promise (U8): runway -> orbit -> runway. AccDGHome (the acceptance tester's DG lookalike, as the hangar saved it:
-- every entry it flew tumbled) and CalibDG, each in turn, damage on:
-- - in a 200 km circular orbit whose ground track crosses the Cape, as far back as the ship's glide reaches (its arc: the
--   de-orbit timed for the profile it flies); a de-orbit burn (retrograde, the main engines);
-- - the entry, flown at 30 frames a second (the time step the tester flew at: 1/30 s) by a simple pitch and bank script:
--   the angle of attack held at 20 deg (down to 12 by Mach 2, 10 below; no more than the elevator holds) by the elevator
--   (wound like a trim wheel: no rate damping); the bank by the ailerons, rolled about the air's direction, its size from
--   the range still to fly (an equilibrium glide at the lift-to-drag ratio it has; no more than the glide holds), its side
--   toward the Cape; the attitude jets only while the air is thin (the dynamic pressure under 1 kPa, let go by 2 kPa, as
--   the Shuttle's): pitch, roll, and yaw holding the slip off; nothing on the rudder, no pitch or yaw damping once the air
--   holds the ship - its own stability;
--   checked: above Mach 3 the angle of attack swings less than 5 deg either way (from one turn of it to the next within
--   4 s: an oscillation or an overshoot); down to Mach 1 no departure (the yaw rate under 0.3 rad/s);
-- - subsonic within its gliding reach of the Cape (the height x its lift-to-drag ratio); it glides there and arrives over
--   the Shuttle Landing Facility (within 5 km) below 3.5 km, with the height Scenario.CalibDGFlight lands CalibDG from; no
--   departure on the way, nothing lost.
-- First, each ship's own damping alone: released hands off at Mach 6 (41 km) with the jets off, its swing under 5 deg
-- within 20 s and no departure (freeResponse). In the entry the jets' rate terms (a rate damper) act only under 300 Pa of
-- dynamic pressure; the swing, the settled angle and the yaw rate are judged only where they are off (at least 60 percent
-- of the time above Mach 3): the jets, where they still act up to 2 kPa, push on the angle's error and the slip alone.
-- A ship's samples go to SpaceplaneEntry-<class>.csv (the working folder): time, Mach, height, angle of attack, slip,
-- pitch and yaw rates, bank, the elevator.

local failed = false
local function log(s) oapi.write_log("SpaceplaneEntry: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function wrap(d) return (d + 180) % 360 - 180 end

local atan2 = math.atan2 or math.atan -- (Lua 5.1: math.atan takes one argument)
local GM = 3.986004418e14
local ORBIT_ALT = 200e3                         -- [m]
local SLF_LNG, SLF_LAT = -80.6825040, 28.5968040 -- SLF 33's start
local SLF_MID = { lng = -80.6942, lat = 28.6148 } -- (its middle: 2.3 km along 330 deg)
local SHIPS = {
	-- arc: the orbit's start, this much of its arc before the Cape [deg] (the burn made there: the range a ship's glide
	-- covers - both fly the entry at a lift-to-drag ratio of about 4 to 5: a long glide, almost a turn round the Earth;
	-- set so that wings level they would end about 800 km past the Cape, the bank taking that off); dv: the burn [m/s]
	-- (from 200 km: periapsis about 20 km); reach: the share of an equilibrium glide's range (at the lift-to-drag ratio it
	-- shows) it covers below Mach 15, measured flying it with the wings level; release: the free response's angle of attack
	-- [deg] (as far from where the full trim holds it as gives a swing well over 5 deg: AccDGHome trims at about 4.5, CalibDG
	-- about 9)
	{ name = "ADG", arc = 394, dv = 55, reach = 0.42, release = 12 },
	{ name = "CDG", arc = 56, dv = 55, reach = 0.65, release = -4 },
}
local STEP_WARP = 1 / 30 / 0.02 -- (the test runs at 0.02 s a step: this time acceleration makes it 1/30 s)

local earth, R

-- the great circle from (lat1, lng1) on bearing brg [rad] for an arc d [rad]
local function dest(lat1, lng1, brg, d)
	local lat2 = math.asin(math.sin(lat1) * math.cos(d) + math.cos(lat1) * math.sin(d) * math.cos(brg))
	local lng2 = lng1 + atan2(math.sin(brg) * math.sin(d) * math.cos(lat1), math.cos(d) - math.sin(lat1) * math.sin(lat2))
	return lat2, lng2
end
local function bearing(lat1, lng1, lat2, lng2)
	return atan2(math.sin(lng2 - lng1) * math.cos(lat2), math.cos(lat1) * math.sin(lat2) - math.sin(lat1) * math.cos(lat2) * math.cos(lng2 - lng1))
end
local function arcto(lat1, lng1, lat2, lng2)
	local c = math.sin(lat1) * math.sin(lat2) + math.cos(lat1) * math.cos(lat2) * math.cos(lng2 - lng1)
	return math.acos(clamp(c, -1, 1))
end

-- in a circular orbit ORBIT_ALT up, arc [deg] before the Cape on a great circle heading due east over it (its
-- northernmost point: a 28.6 deg orbit)
local function toorbit(v, arc)
	local tlat, tlng = math.rad(SLF_LAT), math.rad(SLF_LNG)
	local lat, lng = dest(tlat, tlng, math.rad(270), math.rad(arc))   -- (back along the circle: west of the Cape)
	local lat1, lng1 = dest(tlat, tlng, math.rad(270), math.rad(arc - 1))
	local hdg = bearing(lat, lng, lat1, lng1) -- (along the circle: toward a point a degree on)
	local c = oapi.get_globalpos(earth)
	local r = R + ORBIT_ALT
	local p = vec.sub(oapi.equ_to_global(earth, {lng = lng, lat = lat, rad = r}), c)
	local up = vec.unit(p)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng = lng + 1e-6, lat = lat, rad = r}), c), p))
	local north = vec.crossp(up, east)
	if vec.dotp(north, vec.sub(vec.sub(oapi.equ_to_global(earth, {lng = lng, lat = lat + 1e-6, rad = r}), c), p)) < 0 then north = vec.mul(north, -1) end
	local dir = vec.add(vec.mul(north, math.cos(hdg)), vec.mul(east, math.sin(hdg)))
	local st = v:get_status(2)
	st.status = 0; st.rbody = earth; st.vrot = {x = 0, y = 0, z = 0}
	st.rpos = p
	st.rvel = vec.mul(dir, math.sqrt(GM / r))
	-- nose along the path, belly down
	local z, y = dir, up
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local Rg = {m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z}
	st.arot = {x = atan2(Rg.m23, Rg.m33), y = -math.asin(Rg.m13), z = atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
	return Rg
end

local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

-- (fix round 1) the ship's own damping, alone: at Mach 6, 41 km up (1900 m/s, the path 2 deg down), released at its
-- release angle of attack (SHIPS) with the trim wound full (as the tester flew it), no rotation; hands off, the jets off, at the 1/30 s
-- step: 20 s on, its swing (half the angle of attack's range over the next 5 s) under 5 deg, and the yaw rate under
-- 0.3 rad/s throughout (the core's 0.01 damping: AccDGHome's swing grew, CalibDG's still over 5 deg)
local function freeResponse(s)
	local v = vessel.get_interface(s.name)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local alt, spd, aoa, fpa = 41000, 1900, math.rad(s.release), math.rad(-2)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng = e.lng, lat = e.lat, rad = R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng = e.lng + 1e-6, lat = e.lat, rad = R + alt}), c), p0))
	local function tilt(a) return vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a))), vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a))) end
	local z, y = tilt(aoa + fpa)
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.rbody = earth; st.vrot = {x = 0, y = 0, z = 0}; st.rpos = p0
	local dir = tilt(fpa)
	st.rvel = vec.add(vec.mul(east, 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)), vec.mul(dir, spd))
	local Rg = {m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z}
	st.arot = {x = atan2(Rg.m23, Rg.m33), y = -math.asin(Rg.m13), z = atan2(Rg.m12, Rg.m11)}
	v:set_adclevel(AIRCTRL.ELEVATOR, 0); v:set_adclevel(AIRCTRL.ELEVATORTRIM, 1)
	proc.wait_simdt(1.5) -- (the trim wound)
	v:defset_status(st)
	proc.wait_frames(1)
	v:set_rotationmatrix(Rg); v:set_angvel({x = 0, y = 0, z = 0})
	oapi.set_tacc(STEP_WARP)
	local t0 = oapi.get_simtime()
	local lo0, hi0, lo, hi, yaw = 1e9, -1e9, 1e9, -1e9, 0
	while oapi.get_simtime() - t0 < 25 do
		proc.wait_frames(1)
		local t, a = oapi.get_simtime() - t0, math.deg(v:get_aoa())
		if t < 5 then lo0, hi0 = math.min(lo0, a), math.max(hi0, a) end
		if t >= 20 then lo, hi = math.min(lo, a), math.max(hi, a) end
		yaw = math.max(yaw, math.abs(v:get_angvel().y))
	end
	oapi.set_tacc(1)
	v:set_adclevel(AIRCTRL.ELEVATORTRIM, 0)
	local rd = v:get_rotdrag()
	check("free response", (hi - lo) / 2 < 5 and yaw < 0.3, string.format("%s, hands off at Mach 6 (rotDrag %.3f %.3f %.3f): the swing %.1f deg the first 5 s, %.1f from 20 to 25 s (under 5); the yaw rate at most %.3f rad/s (under 0.3)",
		s.name, rd.x, rd.y, rd.z, (hi0 - lo0) / 2, (hi - lo) / 2, yaw))
end

local function fly(s)
	local v = vessel.get_interface(s.name)
	local cls = v:get_classname()
	oapi.set_focusobject(v:get_handle())
	local rot = toorbit(v, s.arc)
	proc.wait_frames(1)
	v:set_rotationmatrix(rot); v:set_angvel({x = 0, y = 0, z = 0})
	proc.wait_frames(2)
	for i = 0, v:get_propellantcount() - 1 do local h = v:get_propellanthandle(i); v:set_propellantmass(h, v:get_propellantmaxmass(h)) end
	v:set_adcmode(7)
	log(string.format("%s (%s, %.0f kg): in orbit %.0f km up, %.0f deg of arc before the Cape", s.name, cls, v:get_mass(), v:get_altitude() / 1000, s.arc))

	-- ---- the de-orbit burn: retrograde (the autopilot turns it), the main engines for dv
	v:set_navmode(NAVMODE.RETROGRADE)
	proc.wait_simdt(120)
	local v0 = v:get_airspeed()
	local burn0 = oapi.get_simtime()
	local e0 = oapi.global_to_equ(earth, v:get_globalpos())
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	while v0 - v:get_airspeed() < s.dv and oapi.get_simtime() - burn0 < 120 do proc.wait_frames(1) end
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	v:set_navmode(NAVMODE.RETROGRADE, false)
	local pe = (v:get_pedist() or 0) - R
	check("deorbit", pe < 60e3, string.format("%s: %.0f m/s off in %.0f s: periapsis %.0f km", s.name, v0 - v:get_airspeed(), oapi.get_simtime() - burn0, pe / 1000))

	-- ---- the pilot's hands: pitch to an angle of attack, bank about the air's direction
	local dt = function() return oapi.get_simstep() end
	local elev = 0
	local function aoaFor(M)
		if M >= 6 then return 20 end
		if M >= 2 then return 12 + (M - 2) / 4 * 8 end
		return 10
	end
	-- the attitude jets: the groups share jets (a block's jet pitches and rolls), so the groups at rest are set first and
	-- those firing after them
	local jets = {}
	-- the air too thin for the controls: the jets hold the attitude (the dynamic pressure under 1 kPa; let go by 2 kPa, as
	-- the Shuttle's pitch and yaw jets), then the elevator, the ailerons and the ship's own stability
	local function thin() return clamp((2000 - v:get_dynpressure()) / 1000, 0, 1) end
	-- (fix round 1) the jets' rate terms - a rate damper - only where the air is too thin to damp anything (the dynamic
	-- pressure under 200 Pa, let go by 300 Pa); above that the jets push on the angle's error and the slip alone, and the
	-- ship's damping is its own: the checks judge only where the rate terms are off
	local function rates() return clamp((300 - v:get_dynpressure()) / 100, 0, 1) end
	local function fire()
		for g, l in pairs(jets) do if l <= 0 then v:set_thrustergrouplevel(g, 0) end end
		for g, l in pairs(jets) do if l > 0 then v:set_thrustergrouplevel(g, l) end end
	end
	local function pitch(aT)
		local w = v:get_angvel()
		local err = aT - math.deg(v:get_aoa())
		local j = thin() * 0.15 * err - rates() * 2.0 * math.deg(w.x) -- (the jets while the air is thin: then the elevator alone)
		jets[THGROUP.ATT_PITCHUP] = clamp(j, 0, 1)
		jets[THGROUP.ATT_PITCHDOWN] = clamp(-j, 0, 1)
		elev = clamp(elev + 0.02 * err * dt(), -1, 1) -- (wound like a trim wheel: no rate in it)
		v:set_adclevel(AIRCTRL.ELEVATOR, elev)
	end
	local BANK_SIGN = -1 -- (get_bank: positive is the left wing down)
	local function bank(bT)
		-- the roll rate wanted about the air's direction; the body's roll and yaw rates that make it
		local a = v:get_aoa()
		local b = math.deg(v:get_bank())
		local pS = clamp(0.5 * wrap(bT - b), -5, 5) -- [deg/s]
		local w = v:get_angvel()
		local r = rates()
		local eR = math.rad(pS) * math.cos(a) - BANK_SIGN * w.z
		-- (the yaw jets, while the air is thin, also hold the slip off)
		local rY = math.rad(pS) * math.sin(a) + math.rad(0.5 * math.deg(v:get_slipangle()))
		local eY = rY - r * w.y -- (w.y: nose left positive; a roll to the left about the air yaws it left; a slip left: the nose left)
		local roll = clamp(BANK_SIGN * 8 * eR, -1, 1) -- (the ailerons: on the roll rate)
		local rollJ = clamp(BANK_SIGN * 8 * (math.rad(pS) * math.cos(a) - r * BANK_SIGN * w.z), -1, 1) -- (the jets: on it only where the air is thinnest)
		local yaw = clamp(BANK_SIGN * 8 * eY, -1, 1)
		local t = thin()
		jets[THGROUP.ATT_BANKLEFT], jets[THGROUP.ATT_BANKRIGHT] = clamp(-t * rollJ, 0, 1), clamp(t * rollJ, 0, 1)
		jets[THGROUP.ATT_YAWLEFT], jets[THGROUP.ATT_YAWRIGHT] = clamp(-t * yaw, 0, 1), clamp(t * yaw, 0, 1)
		v:set_adclevel(AIRCTRL.AILERON, roll)
		fire()
	end
	-- where the Cape is: the arc to it [m], the bearing to it [deg]
	local function nav()
		local e = oapi.global_to_equ(earth, v:get_globalpos())
		local tl, tg = math.rad(SLF_MID.lat), math.rad(SLF_MID.lng)
		return arcto(e.lat, e.lng, tl, tg) * R, math.deg(bearing(e.lat, e.lng, tl, tg)) % 360
	end
	local function course()
		local a = v:get_airspeedvector(REFFRAME.HORIZON)
		return math.deg(atan2(a.x, a.z)) % 360
	end

	-- ---- coast to the air (time acceleration in vacuum), the nose along the path (the autopilot); from 140 km up the
	-- pilot's: the nose up to the entry's angle of attack
	v:set_navmode(NAVMODE.PROGRADE)
	proc.wait_simdt(150)
	oapi.set_tacc(10)
	while v:get_altitude() > 145e3 do proc.wait_frames(1) end
	oapi.set_tacc(1)
	while v:get_altitude() > 140e3 do proc.wait_frames(1) end
	v:set_navmode(NAVMODE.PROGRADE, false)
	oapi.set_tacc(STEP_WARP)
	while v:get_altitude() > 125e3 do
		proc.wait_frames(1)
		pitch(40); bank(0)
	end
	log(string.format("%s: entry interface at %.0f km, %.0f m/s, the Cape %.0f km away, the time step %.4f s", s.name, v:get_altitude() / 1000, v:get_airspeed(), nav() / 1000, oapi.get_simstep()))

	-- ---- the entry
	local f = io.open("SpaceplaneEntry-" .. cls .. ".csv", "w")
	if f then f:write("t,mach,alt_km,aoa_deg,slip_deg,wx_degps,wy_degps,bank_deg,elev,aoa_target\n") end
	local t0 = oapi.get_simtime()
	local side = 1
	local amp, ampAt, lastA, lastDir, lastExt = 0, "", nil, nil, nil
	local tAbove, tOff, samples = 0, 0, {}
	local yawMax, yawAt, lastLog, nextRow = 0, "", 0, 0
	local LD = 1.0
	local aMax = 90
	while oapi.get_simtime() - t0 < 9000 do
		proc.wait_frames(1)
		local M = v:get_machnumber()
		local h = v:get_altitude()
		local spd = v:get_airspeed()
		local dist, brg = nav()
		local herr = wrap(brg - course())
		-- (the Cape behind: still ahead the long way round - the orbit's start more than half a turn before it)
		if math.abs(herr) > 100 then dist, herr = 2 * math.pi * R - dist, 0 end
		-- (the most it holds: once the elevator is at its stop in thick air and the angle of attack short of the one wanted,
		-- the pilot asks no more than it holds - else the jets pull it back up each time the air thins)
		if elev > 0.99 and v:get_dynpressure() > 2000 then aMax = math.min(aMax, math.deg(v:get_aoa()) + 2) end
		local aT = math.min(aoaFor(M), aMax)
		pitch(aT)
		-- the bank: its size from the range still to fly (an equilibrium glide's range at the lift-to-drag ratio it
		-- has), its side toward the Cape (reversed past 12 deg off, 6 below Mach 6)
		local L, D = v:get_lift(), v:get_drag()
		if D > 1 and v:get_dynpressure() > 30 then LD = 0.98 * LD + 0.02 * clamp(L / D, 0.3, 6) end
		local vc2 = GM / (R + h)
		local ve = math.min(spd * spd / vc2, 0.995)
		local reach = s.reach * (LD * (R / 2) * math.log(1 / (1 - ve)) + LD * h) -- (the equilibrium glide's, scaled to what the ship flies)
		local need = clamp(dist / math.max(reach, 1), 0, 1)
		local mag = math.deg(math.acos(need))
		-- (above Mach 15 the bank only turns it toward the Cape - the de-orbit is timed for its glide, which skips at these
		-- lift-to-drag ratios; below, where the air slows it, the energy: the range left)
		if M > 15 then mag = math.min(30, 2 * math.abs(herr)) end
		-- no more bank than the descent allows: sinking faster than 50 m/s the lift turns back up (all of it by 200 m/s:
		-- the air thickens fast, the loads)
		local vs = v:get_airspeedvector(REFFRAME.HORIZON).y
		local cmin = clamp((-50 - vs) / 150, 0, 1)
		mag = math.min(mag, math.deg(math.acos(cmin)))
		if v:get_dynpressure() < 30 then mag = 0 end
		local dead = M > 6 and 12 or 6
		if herr > dead then side = 1 elseif herr < -dead then side = -1 end
		bank(BANK_SIGN * side * clamp(mag, 0, 85)) -- (side 1: the Cape to the right - a right bank)
		local now = oapi.get_simtime()
		local a, sl = math.deg(v:get_aoa()), math.deg(v:get_slipangle())
		local w = v:get_angvel()
		-- judged only where the jets' rate terms are off (rates() 0: the dynamic pressure 300 Pa or more) - the ship's own
		-- damping, not the jets' (fix round 1). The swing: half the change from one turn of the angle of attack to the next (a peak, then a trough
		-- or the other way) when they come within 4 s - an oscillation, or an overshoot; a steady change is no swing
		local off = rates() == 0
		local step = oapi.get_simstep()
		if M > 3 and h < 100e3 then
			tAbove = tAbove + step
			if off then
				tOff = tOff + step
				samples[#samples + 1] = { t = now, r = a - aT, aT = aT, M = M, h = h }
			end
			local da = a - (lastA or a)
			if da ~= 0 and off then
				local dir = da > 0 and 1 or -1
				if lastDir and dir ~= lastDir then
					if lastExt and now - lastExt.t < 4 and math.abs(lastA - lastExt.a) / 2 > amp then
						amp = math.abs(lastA - lastExt.a) / 2; ampAt = string.format("Mach %.1f, %.0f km", M, h / 1000)
					end
					lastExt = { a = lastA, t = now }
				end
				lastDir = dir
			elseif not off then lastDir, lastExt = nil, nil end
		end
		lastA = a
		if off and math.abs(w.y) > yawMax then yawMax = math.abs(w.y); yawAt = string.format("Mach %.1f, %.0f km", M, h / 1000) end
		if f and now >= nextRow then
			nextRow = now + 0.1
			f:write(string.format("%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.2f\n", now - t0, M, h / 1000, a, sl, math.deg(w.x), math.deg(w.y), math.deg(v:get_bank()), elev, aT))
		end
		if now - lastLog >= 20 then
			lastLog = now
			log(string.format("%s t %.0f: Mach %.1f, %.1f km, %.0f m/s, aoa %.1f (%.0f), slip %.1f, bank %.0f, L/D %.2f, the Cape %.0f km (%.0f off), elev %.2f",
				s.name, now - t0, M, h / 1000, spd, a, aT, sl, math.deg(v:get_bank()), LD, dist / 1000, herr, elev))
		end
		if M < 1 or lost(v) > 0 or h < 2000 then break end
	end
	if f then f:close() end
	local M, h = v:get_machnumber(), v:get_altitude()
	-- settled: over any 10 s with the jets off and the angle wanted steady (it moves less than 0.5 deg), the angle of attack
	-- less than 5 deg either way of its middle about the one wanted (a slow or a split oscillation too; fix round 1, M1)
	local settle, settleAt, j = 0, "", 1
	for i = 1, #samples do
		while samples[j].t < samples[i].t - 10 do j = j + 1 end
		if samples[i].t - samples[j].t > 9.5 then
			local rlo, rhi, alo, ahi, gap = 1e9, -1e9, 1e9, -1e9, false
			for k = j, i do
				local q = samples[k]
				rlo, rhi, alo, ahi = math.min(rlo, q.r), math.max(rhi, q.r), math.min(alo, q.aT), math.max(ahi, q.aT)
				if k > j and q.t - samples[k - 1].t > 1 then gap = true end
			end
			if not gap and ahi - alo < 0.5 and (rhi - rlo) / 2 > settle then
				settle = (rhi - rlo) / 2; settleAt = string.format("Mach %.1f, %.0f km", samples[i].M, samples[i].h / 1000)
			end
		end
	end
	local share = tAbove > 0 and tOff / tAbove or 0
	log(string.format("%s: above Mach 3, %.0f of %.0f s with no rate in the jets (%.0f percent): judged there", s.name, tOff, tAbove, 100 * share))
	check("no rate", share >= 0.6, string.format("%s: above Mach 3 no rate in the jets %.0f percent of the time (at least 60: the ship's own damping judged)", s.name, 100 * share))
	check("held", amp < 5, string.format("%s: above Mach 3, no rate in the jets, the angle of attack swung %.1f deg either way at most (at %s; under 5)", s.name, amp, ampAt))
	check("settled", settle < 5, string.format("%s: above Mach 3, no rate in the jets, over any 10 s the angle of attack within %.1f deg either way of its middle (at %s; under 5)", s.name, settle, settleAt))
	check("no departure", yawMax < 0.3 and M < 1.05, string.format("%s: down to Mach %.2f (%.1f km), no rate in the jets: the yaw rate at most %.3f rad/s (at %s; under 0.3)", s.name, M, h / 1000, yawMax, yawAt))

	-- ---- the glide to the Cape (subsonic): within its gliding reach at Mach 1 (the height x the lift-to-drag ratio it
	-- flies at), then over the runway with the height for the approach (Scenario.CalibDGFlight's landing from 3 km); too
	-- high on arrival, it circles down
	local d1, h1 = nav(), v:get_altitude()
	do local e = oapi.global_to_equ(earth, v:get_globalpos()); log(string.format("%s: from the burn %.0f s, %.0f deg of arc to here", s.name, oapi.get_simtime() - burn0, math.deg(arcto(e0.lat, e0.lng, e.lat, e.lng)))) end
	local reach1 = h1 * LD
	log(string.format("%s at Mach %.2f: %.1f km up, the Cape %.1f km away, its gliding reach %.0f km (L/D %.2f)", s.name, v:get_machnumber(), h1 / 1000, d1 / 1000, reach1 / 1000, LD))
	local reached, best = false, 1e9
	local tg = oapi.get_simtime()
	while oapi.get_simtime() - tg < 2000 and v:get_altitude() > 300 and lost(v) == 0 do
		proc.wait_frames(1)
		local dist, brg = nav()
		local h = v:get_altitude()
		best = math.min(best, dist)
		pitch(8)
		if dist < 8000 and h > 3500 then bank(BANK_SIGN * 35) -- (circling down over the runway)
		else bank(clamp(BANK_SIGN * 1.5 * wrap(brg - course()), -35, 35)) end
		local w = v:get_angvel()
		if math.abs(w.y) > yawMax then yawMax = math.abs(w.y); yawAt = string.format("the glide, %.1f km up", h / 1000) end
		if dist < 5000 and h < 3500 then reached = true; break end
		if oapi.get_simtime() - lastLog >= 20 then
			lastLog = oapi.get_simtime()
			log(string.format("%s glide: %.1f km up, %.0f m/s, the Cape %.1f km away, aoa %.1f, bank %.0f", s.name, h / 1000, v:get_airspeed(), dist / 1000, math.deg(v:get_aoa()), math.deg(v:get_bank())))
		end
	end
	local dE, hE = nav(), v:get_altitude()
	if d1 >= reach1 then -- (fix round 1, M2: the de-orbit's arc to try: the Cape still ahead, the start too far back - and
		-- 7 deg of margin, ~800 km, left for the bank to take off; the Cape behind, the start too near)
		local _, b1 = nav()
		local ahead = math.abs(wrap(b1 - course())) < 90
		log(string.format("%s: the range missed by %.0f km (the Cape %s): try the arc %.0f deg (now %.0f)", s.name, d1 / 1000, ahead and "ahead" or "behind",
			ahead and s.arc - d1 / 111195 - 7 or s.arc + d1 / 111195 - 7, s.arc))
	end
	check("reach", d1 < reach1, string.format("%s: subsonic %.1f km from the Cape, %.1f km up: within its gliding reach (%.0f km at L/D %.2f)", s.name, d1 / 1000, h1 / 1000, reach1 / 1000, LD))
	check("glide", reached and yawMax < 0.3, string.format("%s: glided to the runway (within 5 km, under 3.5 km up: %.1f km away, %.0f m up): %s; the yaw rate at most %.3f rad/s",
		s.name, dE / 1000, hE, tostring(reached), yawMax))
	check("whole", lost(v) == 0, string.format("%s: %d parts, %d lost (damage model %s)", s.name, v:get_partcount(), lost(v), v:get_damagemodel() ~= 0 and "on" or "off"))
	oapi.set_tacc(1)
	for _, g in ipairs({ THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT, THGROUP.ATT_YAWLEFT, THGROUP.ATT_YAWRIGHT }) do v:set_thrustergrouplevel(g, 0) end
	-- (back on the ground, out of the way)
	local st = v:get_status(2)
	st.status = 1; st.rbody = earth
	st.surf_lng, st.surf_lat, st.surf_hdg = math.rad(-80.0), math.rad(27.5), 0
	st.arot = {x = 10, y = 0, z = 0}
	v:defset_status(st)
	proc.wait_frames(2)
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	check("damage", vessel.get_interface("ADG"):get_damagemodel() ~= 0, "the damage model on (ORBITER_DAMAGE=1: a part lost would count)")
	local only = os.getenv("SPACEPLANE_ENTRY_SHIP") -- (a run of one ship)
	for _, s in ipairs(SHIPS) do if not only or only == s.name then freeResponse(s); fly(s) end end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
