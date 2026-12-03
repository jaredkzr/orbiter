-- [r19] design 19 (U8, 12; task 8.2): the DG lookalike flies (Scenarios/Tests/CalibDGFlight.scn).
-- CalibDG (Tests/Kit/CalibDG, Future tech, written by Creator.Calib) from the Cape's SLF 33 (the hangar's "Runway"
-- start), tanks full, flown by its controls alone - the test's pilot moves the throttle, stick, rudder, trim wheel,
-- gear lever and brakes; no autopilot, and nothing trims it but the pilot:
-- - take-off: full main, the nose wheel (by the rudder) on the runway heading; at VR, the Creator's rotation speed
--   read-out (partsaero::AirSpeeds; Creator.Calib "[r19] the speeds read-out" holds it at VR below), the stick pulls
--   the nose up to the rotation attitude; off the ground within 2 500 m of runway; gear up (its state checked), climb;
-- - level at 3 km: the throttle set for CRUISE m/s, the pilot holds level with the stick and winds the elevator trim
--   until the stick is neutral; then the throttle stays, and every control is let go (elevator, ailerons, rudder at 0)
--   for 60 s: the pitch stays within 5 degrees of where it was when let go;
-- - turn back, descend on a glide path to runway 15 (the same strip, the other way), gear down, flare: touchdown
--   sinking slower than 3 m/s with the gear down and locked (its state); brakes to a stop, no part lost (the damage
--   model asserted on).

local failed = false
local function log(s) oapi.write_log("CalibDGFlight: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function wrap(d) return (d + 180) % 360 - 180 end

local VR = 86.3          -- [m/s] the Creator's rotation speed (VR) read-out for CalibDG, tanks full (Creator.Calib checks it)
local RWY = 330.01       -- [deg] SLF 33 (the hangar's Runway start's heading)
local RUNWAY_MAX = 2500  -- [m] off the ground within this much runway
local ROTATE = 9         -- [deg] the rotation attitude
local CLIMB = 15         -- [deg] the climb attitude
local LEVEL = 3000       -- [m] the hands-off height
local CRUISE = 150       -- [m/s] the hands-off speed
local HANDS_OFF = 60     -- [s]
local BAND = 5           -- [deg] the pitch held within this, hands off
local GS = 3.5           -- [deg] the glide path
local TD = 3900          -- [m] the touchdown aim, along SLF 33 from the start (runway 15's threshold is at about 4 500 m)
local VAPP = 100         -- [m/s] the approach speed
local BANK_MAX = 30      -- [deg]
local TRIM_RATIO = 0.6   -- the elevator trim's effect over the elevator's at the same level (partsaero::TrimShare on Future: 0.3 of the cut, the elevator 0.5)

local function main()
	proc.wait_frames(2)
	local A = vessel.get_interface("CDG")
	local earth = oapi.get_objhandle("Earth")
	proc.wait_simdt(3)
	local dt = function() return oapi.get_simstep() end
	-- ---- where it is: along and across the runway line (SLF 33 through the start), the course over the air
	local e0 = oapi.global_to_equ(earth, A:get_globalpos())
	local H = math.rad(RWY)
	local function nav()
		local e = oapi.global_to_equ(earth, A:get_globalpos())
		local dn, de = (e.lat - e0.lat) * e.rad, (e.lng - e0.lng) * e.rad * math.cos(e0.lat)
		return dn * math.cos(H) + de * math.sin(H), -dn * math.sin(H) + de * math.cos(H) -- (along 33, right of it)
	end
	local function course()
		local v = A:get_airspeedvector(REFFRAME.HORIZON)
		return math.deg(math.atan2(v.x, v.z)) % 360
	end
	local h0 = A:get_altitude(ALTMODE.GROUND)
	local function height() return A:get_altitude(ALTMODE.GROUND) - h0 end
	local function vspeed() return A:get_airspeedvector(REFFRAME.HORIZON).y end
	local p0 = math.deg(A:get_pitch())
	check("stand", A:get_groundcontact() and A:get_channel("anim:deploy") == 1 and A:get_nosewheelsteering() and p0 > -1 and p0 < 8,
		string.format("on its wheels, %.2f m up, the nose %.1f deg up, nose wheel steering %s, %.0f kg, damage model %s",
			h0, p0, tostring(A:get_nosewheelsteering()), A:get_mass(), A:get_damagemodel() ~= 0 and "on" or "off"))

	check("damage", A:get_damagemodel() ~= 0, string.format("the damage model %s (ORBITER_DAMAGE=1: a part lost would count)", A:get_damagemodel() ~= 0 and "on" or "off"))
	-- ---- the pilot's hands
	local trimWheel = 0  -- the elevator trim (the pilot's wheel)
	local stickI = 0     -- what the stick has been holding (the pilot's feel for it: an integral)
	local function stick(pitchT, ground)
		local w = A:get_angvel()
		local err = math.rad(pitchT) - A:get_pitch()
		if ground then
			A:set_adclevel(AIRCTRL.ELEVATOR, clamp(20 * err - 4.0 * w.x, -1, 1))
		else
			stickI = clamp(stickI + 1.0 * err * dt(), -1, 1)
			A:set_adclevel(AIRCTRL.ELEVATOR, clamp(stickI + 3 * err - 3.0 * w.x, -1, 1))
		end
	end
	local function wings(bankT)
		local w = A:get_angvel()
		local sc = clamp((120 / math.max(A:get_airspeed(), 40)) ^ 2, 1, 4)
		A:set_adclevel(AIRCTRL.AILERON, clamp(sc * (0.6 * (A:get_bank() - math.rad(bankT)) - 0.5 * w.z), -1, 1))
	end
	local function rudder(hdgT) -- (on the ground: the nose wheel, by the rudder)
		local w = A:get_angvel()
		local nose = math.deg(A:get_yaw())
		A:set_adclevel(AIRCTRL.RUDDER, clamp(-1.5 * math.rad(wrap(nose - hdgT)) + 0.6 * w.y, -1, 1))
	end
	local BANK_SIGN = -1 -- (get_bank: positive is the left wing down - a turn to the left)
	local function steer(hdgT) wings(clamp(BANK_SIGN * 1.5 * wrap(hdgT - course()), -BANK_MAX, BANK_MAX)) end
	local thrI = 0.3
	local function throttle(vT)
		thrI = clamp(thrI + 0.004 * (vT - A:get_airspeed()) * dt(), 0, 1)
		A:set_thrustergrouplevel(THGROUP.MAIN, clamp(thrI + 0.05 * (vT - A:get_airspeed()), 0, 1))
	end
	local pitchB = 4
	local function holdheight(hT, vsMax, vsMin) -- the pitch from the height wanted (through a vertical speed)
		local vsT = clamp(0.12 * (hT - height()), vsMin or -vsMax, vsMax)
		pitchB = clamp(pitchB + 0.03 * (vsT - vspeed()) * dt(), -10, 20)
		return clamp(pitchB + 0.4 * (vsT - vspeed()), -15, 25)
	end

	local t0 = oapi.get_simtime()
	local nextLog = 0
	local function flightlog(phase)
		if oapi.get_simtime() < nextLog then return end
		nextLog = oapi.get_simtime() + 2
		local al, ac = nav()
		log(string.format("%s t %.0f: along %.0f across %.0f m, %.1f m up, %.1f m/s (vs %.1f), pitch %.2f bank %.1f course %.1f, aoa %.1f, elev %.2f trim %.2f ail %.2f, main %.2f, contact %s",
			phase, oapi.get_simtime() - t0, al, ac, height(), A:get_airspeed(), vspeed(), math.deg(A:get_pitch()), math.deg(A:get_bank()), course(),
			math.deg(A:get_aoa()), A:get_adclevel(AIRCTRL.ELEVATOR), A:get_adclevel(AIRCTRL.ELEVATORTRIM), A:get_adclevel(AIRCTRL.AILERON),
			A:get_thrustergrouplevel(THGROUP.MAIN), tostring(A:get_groundcontact())))
	end

	-- ---- the take-off roll: full main; rotate at VR
	A:set_thrustergrouplevel(THGROUP.MAIN, 1)
	local off, vlo, vrot, drot, dlo = nil, 0, nil, 0, 0
	while oapi.get_simtime() - t0 < 120 do
		proc.wait_frames(1)
		local v = A:get_airspeed()
		if not vrot and v >= VR then vrot = v; drot = nav() end
		if A:get_groundcontact() and not off then
			rudder(RWY); wings(0)
			if vrot then stick(ROTATE, true) else A:set_adclevel(AIRCTRL.ELEVATOR, 0) end
		else
			if not off then off = oapi.get_simtime() - t0; vlo = v; dlo = nav(); A:set_adclevel(AIRCTRL.RUDDER, 0) end
			stick(clamp(ROTATE + (oapi.get_simtime() - t0 - off) * 1.5, ROTATE, CLIMB), false)
			steer(RWY)
		end
		flightlog("take-off")
		if off and height() > 50 then break end
	end
	check("rotate", vrot ~= nil, string.format("rotated at %.1f m/s (VR %.1f, the Creator's read-out) after %.0f m", vrot or -1, VR, drot))
	check("lift-off", off ~= nil and dlo < RUNWAY_MAX, string.format("off the ground %.1f s after brake release, at %.1f m/s, %.0f m down the runway (within %d)",
		off or -1, vlo, dlo, RUNWAY_MAX))
	if not off then return end
	oapi.simulatebufferedkey(OAPI_KEY.G) -- gear up

	-- ---- the climb to 3 km, the throttle on the climb speed
	local tc = oapi.get_simtime()
	while oapi.get_simtime() - tc < 300 and height() < LEVEL - 300 do
		proc.wait_frames(1)
		stick(CLIMB, false); steer(RWY); throttle(CRUISE)
		flightlog("climb")
	end
	check("gear up", A:get_channel("anim:deploy") == 0 and A:get_channel("anim:gear_main_deploy") == 0,
		string.format("the gear up (deploy %.2f, main %.2f) at %.0f m", A:get_channel("anim:deploy"), A:get_channel("anim:gear_main_deploy"), height()))
	-- ---- level: the height held, the throttle set; the trim wound until the stick is neutral
	local tl = oapi.get_simtime()
	pitchB = math.deg(A:get_pitch())
	local thrSum, thrN = 0, 0
	while oapi.get_simtime() - tl < 60 do
		proc.wait_frames(1)
		local tt = oapi.get_simtime() - tl
		stick(holdheight(LEVEL, 15), false); steer(RWY); throttle(CRUISE)
		if tt > 20 then -- (the trim wheel: wound toward what the stick holds; the trim is TRIM_RATIO of the elevator)
			local e = A:get_adclevel(AIRCTRL.ELEVATOR)
			trimWheel = clamp(trimWheel + 0.5 * e * dt(), -1, 1)
			stickI = stickI - 0.5 * e * dt() * TRIM_RATIO
			A:set_adclevel(AIRCTRL.ELEVATORTRIM, trimWheel)
		end
		if tt > 50 then thrSum = thrSum + A:get_thrustergrouplevel(THGROUP.MAIN); thrN = thrN + 1 end
		flightlog("level")
	end
	-- ---- hands off: the throttle where it was, every control let go
	local thr = thrSum / math.max(thrN, 1)
	local elevHeld = A:get_adclevel(AIRCTRL.ELEVATOR) -- (what the stick still held, trimmed)
	A:set_thrustergrouplevel(THGROUP.MAIN, thr)
	A:set_adclevel(AIRCTRL.ELEVATOR, 0); A:set_adclevel(AIRCTRL.AILERON, 0); A:set_adclevel(AIRCTRL.RUDDER, 0)
	local th = oapi.get_simtime()
	local pStart = math.deg(A:get_pitch())
	local pmin, pmax, bmax, hmin, hmax = pStart, pStart, 0, height(), height()
	log(string.format("hands off: pitch %.2f deg, %.0f m, %.1f m/s, trim %.3f, throttle %.3f", pStart, height(), A:get_airspeed(), trimWheel, thr))
	check("trimmed", math.abs(trimWheel) < 0.95 and math.abs(elevHeld) < 0.02, string.format("the trim wheel at %.3f (within its travel, short of 0.95) with the stick at %.3f (neutral within 0.02) before letting go",
		trimWheel, elevHeld))
	while oapi.get_simtime() - th < HANDS_OFF do
		proc.wait_frames(1)
		local p = math.deg(A:get_pitch())
		pmin, pmax = math.min(pmin, p), math.max(pmax, p)
		bmax = math.max(bmax, math.abs(math.deg(A:get_bank())))
		hmin, hmax = math.min(hmin, height()), math.max(hmax, height())
		flightlog("hands-off")
	end
	check("hands-off", pmax - pStart <= BAND and pStart - pmin <= BAND,
		string.format("%d s hands off from %.2f deg: pitch %.2f .. %.2f deg (within %d of the start); bank at most %.1f deg, height %.0f .. %.0f m, %.1f m/s at the end",
			HANDS_OFF, pStart, pmin, pmax, BAND, bmax, hmin, hmax, A:get_airspeed()))

	-- ---- back: turn to runway 15, descend on the glide path, gear down, flare, touchdown
	local CRS = (RWY + 180) % 360
	local ta = oapi.get_simtime()
	local gearDown, down, vsTouch, pTouch, vTouch, dTouch = false, nil, 0, 0, 0, 0
	local gearNose, gearMain = -1, -1 -- (the gear's state at touchdown: down and locked is 1)
	-- (the pilot back on the stick, the trim kept where it is: the stick holds only what the trim does not)
	while oapi.get_simtime() - ta < 900 do
		proc.wait_frames(1)
		local al, ac = nav()
		local dist = al - TD -- (to the touchdown point, flying 15: down the 33 line)
		local acr = -ac      -- (right of the 15 line)
		local hdgT = (CRS - clamp(0.012 * acr, -45, 45)) % 360
		local h = height()
		local hGS = math.max(0, dist) * math.tan(math.rad(GS))
		local lined = math.abs(wrap(course() - CRS)) < 30 and math.abs(acr) < 1500
		local hT = lined and math.min(hGS, LEVEL) or math.min(LEVEL, math.max(hGS, 600))
		if not gearDown and h < 500 and lined then oapi.simulatebufferedkey(OAPI_KEY.G); gearDown = true end
		if h > 30 then
			steer(hdgT)
			throttle(dist < 15000 and VAPP or CRUISE)
			stick(holdheight(hT, 15, -25), false)
		else -- (the flare, from 30 m: the sink rate eased to 0.5 m/s by the ground, the speed held by the throttle down to 3 m, then closed; wings level on the heading)
			if h > 3 then throttle(VAPP - 10) else A:set_thrustergrouplevel(THGROUP.MAIN, 0) end
			local vsT = -clamp(0.5 + 0.15 * (h - 1), 0.5, 4)
			pitchB = clamp(pitchB + 0.1 * (vsT - vspeed()) * dt(), -5, 12)
			stick(clamp(pitchB + 2.5 * (vsT - vspeed()), 0, 12), false)
			steer(hdgT)
		end
		flightlog("approach")
		if A:get_groundcontact() then
			down = oapi.get_simtime() - ta; vsTouch = vspeed(); pTouch = math.deg(A:get_pitch()); vTouch = A:get_airspeed(); dTouch = al
			gearNose, gearMain = A:get_channel("anim:deploy"), A:get_channel("anim:gear_main_deploy")
			break
		end
	end
	local al, ac = nav()
	check("touchdown", down ~= nil and vsTouch > -3 and gearNose == 1 and gearMain == 1, string.format("down %s s after the turn back, sinking %.2f m/s (under 3) at %.1f m/s, the nose %.1f deg up, %.0f m along 33, %.0f m off the centre line, gear deploy %.2f, main %.2f (1: down)",
		down and string.format("%.1f", down) or "never", -vsTouch, vTouch, pTouch, dTouch, ac, gearNose, gearMain))
	if not down then return end
	-- ---- the roll-out: the nose lowered, the brakes, to a stop
	local tr = oapi.get_simtime()
	local braked = false
	while oapi.get_simtime() - tr < 90 and A:get_groundspeed() > 0.3 do
		proc.wait_frames(1)
		A:set_thrustergrouplevel(THGROUP.MAIN, 0)
		A:set_adclevel(AIRCTRL.ELEVATOR, clamp(-0.3 * (oapi.get_simtime() - tr), -0.6, 0))
		if not braked and oapi.get_simtime() - tr > 2 then A:set_wheelbrakelevel(1.0, 0, true); braked = true end
		wings(0)
		if A:get_groundcontact() then rudder(CRS) end
		flightlog("roll-out")
	end
	A:set_wheelbrakelevel(0, 0, true)
	proc.wait_simdt(2)
	al, ac = nav()
	check("stop", A:get_groundspeed() < 0.5, string.format("stopped %.0f m along 33, %.0f m off its centre line, on its wheels %.2f m up (%.2f at the start)",
		al, ac, A:get_altitude(ALTMODE.GROUND), h0))
	check("whole", lost(A) == 0, string.format("%d parts, %d lost (damage model %s)", A:get_partcount(), lost(A), A:get_damagemodel() ~= 0 and "on" or "off"))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
