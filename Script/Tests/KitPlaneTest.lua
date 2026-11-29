-- [m2a] A kit spaceplane takes off and lands on its wheels (Scenarios/Tests/KitPlaneTest.scn;
-- design 5, M2a): KitPlane (Tests/Kit/KitPlane, written by hand: a lofted fuselage and a wing as
-- shape parameters, kit fins and steerable tailplanes, wheel gear, the engine and the pod by kit
-- type and size; filled in by Save's copy of the kit's values) stands on Rogers Dry Lake. The
-- test's pilot uses the throttle, the stick and the wheel brakes, as a pilot does (the stick: pitch
-- to an attitude through the steerable tailplanes and the wing's elevons, wings level through the
-- elevons; the ship has no rudder):
-- - it rolls on its wheels, straight, the wheels on the ground all the way;
-- - at take-off speed it rotates (the throttle eased for it: the engine's thrust line is high
--   above the wheels and holds the nose down) and lifts off, climbs out past 30 m;
-- - the throttle closed, it settles back with a sink rate that eases near the ground, touches down
--   on its main wheels first, gently, and brakes to a stop, nothing broken (damage on).

local failed = false
local function log(s) oapi.write_log("KitPlaneTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end

local VR = 100       -- [m/s] rotate
local CLIMB = 10     -- [deg] the climb-out attitude (7 on the wheels: the engine's bell clears the ground)
local A_ROLL = 10    -- [m/s^2] the push on the lakebed (at rest)
local ROT_LEVEL = 0.035 -- (the throttle while it rotates)
local HOP = 30       -- [m] up to this height, then down again

local function main()
	proc.wait_frames(2)
	local A = vessel.get_interface("A")
	local earth = oapi.get_objhandle("Earth")
	proc.wait_simdt(3)
	-- ---- on its wheels
	local h0 = A:get_altitude(ALTMODE.GROUND)
	local p0 = math.deg(A:get_pitch())
	check("stand", A:get_groundcontact() and A:get_channel("anim:deploy") == 1 and A:get_nosewheelsteering() and p0 > 2 and p0 < 7,
		string.format("on its wheels, %.2f m up, the nose %.1f deg up, nose wheel steering %s", h0, p0, tostring(A:get_nosewheelsteering())))
	local tmax = 0
	for i = 0, A:get_thrustercount() - 1 do
		local th = A:get_thrusterhandle(i)
		if A:get_thrusterdir(th).z > 0.9 then tmax = tmax + A:get_thrustermax0(th) end
	end
	-- the pilot's hands (the stick: pitch to an attitude, wings level; the rudder and the nose wheel on the heading)
	local e0 = oapi.global_to_equ(earth, A:get_globalpos())
	local function gpos() return A:get_globalpos() end
	local right = vec.unit(vec.sub(A:local2global({x = 1, y = 0, z = 0}), gpos()))
	local function along() -- [m] from the start, over the ground
		local e = oapi.global_to_equ(earth, gpos())
		local R = e.rad
		local dn, de = (e.lat - e0.lat) * R, (e.lng - e0.lng) * R * math.cos(e0.lat)
		return math.sqrt(dn * dn + de * de)
	end
	local trim = 0.3
	local function hands(pitchT)
		local w = A:get_angvel()
		if pitchT then -- (on the wheels a firm pull to rotate; in the air a gentler hand)
			local err = math.rad(pitchT) - A:get_pitch()
			if A:get_groundcontact() then
				A:set_adclevel(AIRCTRL.ELEVATOR, clamp(20 * err - 4.0 * w.x, -1, 1))
			else -- (the trim it needs held as it goes: an integral)
				trim = clamp(trim + 2.0 * err * oapi.get_simstep(), -1, 1)
				A:set_adclevel(AIRCTRL.ELEVATOR, clamp(trim + 4 * err - 4.0 * w.x, -1, 1))
			end
		end
		local sc = clamp((90 / math.max(A:get_airspeed(), 30)) ^ 2, 1, 4) -- (the hand firmer as the air thins out under it)
		A:set_adclevel(AIRCTRL.AILERON, clamp(sc * (0.6 * A:get_bank() - 0.5 * w.z), -1, 1))
		local nose = vec.unit(vec.sub(A:local2global({x = 0, y = 0, z = 1}), gpos()))
		local cross = vec.dotp(nose, right)
		A:set_adclevel(AIRCTRL.RUDDER, clamp(-3.0 * cross + 1.0 * w.y, -1, 1)) -- (no rudder on this ship: the fins are fixed; on the ground the wheels hold it)
		return math.deg(math.asin(clamp(cross, -1, 1)))
	end
	local nextLog, t0g = 0, 0
	local function flightlog(phase)
		if oapi.get_simtime() < nextLog then return end
		nextLog = oapi.get_simtime() + 1
		log(string.format("%s t %.0f: %.0f m along, %.1f m up, %.1f m/s, pitch %.1f bank %.1f, on the ground %s", phase, oapi.get_simtime() - t0g,
			along(), A:get_altitude(ALTMODE.GROUND) - h0, A:get_airspeed(), math.deg(A:get_pitch()), math.deg(A:get_bank()), tostring(A:get_groundcontact())))
	end
	t0g = oapi.get_simtime()
	-- ---- the take-off roll: the throttle part way, the rudder and the nose wheel on the heading; rotate at VR
	A:set_thrustergrouplevel(THGROUP.MAIN, clamp(A:get_mass() * A_ROLL / tmax, 0, 1))
	local off, vlo, worstHdg, rolled, rot = nil, 0, 0, 0, false
	while oapi.get_simtime() - t0g < 60 do
		proc.wait_frames(1)
		local v = A:get_airspeed()
		if v > VR and not rot then rot = true; A:set_thrustergrouplevel(THGROUP.MAIN, ROT_LEVEL) end
		if off and A:get_altitude(ALTMODE.GROUND) - h0 > 3 then A:set_thrustergrouplevel(THGROUP.MAIN, clamp(A:get_mass() * A_ROLL / tmax, 0, 1)) end
		local hdg = hands(rot and (off and CLIMB or 7) or nil)
		if A:get_groundcontact() then
			if not off then worstHdg = math.max(worstHdg, math.abs(hdg)); rolled = along() end
		elseif not off then off = oapi.get_simtime() - t0g; vlo = v end
		flightlog("take-off")
		if A:get_altitude(ALTMODE.GROUND) - h0 > HOP then break end
	end
	check("roll", rolled > 300 and worstHdg < 2, string.format("rolled %.0f m on its wheels, the heading held within %.2f deg", rolled, worstHdg))
	check("lift-off", off ~= nil, string.format("off the ground %s s after the throttle opened at %.0f m/s", off and string.format("%.1f", off) or "never", vlo))
	check("climb", A:get_altitude(ALTMODE.GROUND) - h0 > HOP, string.format("%.0f m up at %.0f m/s", A:get_altitude(ALTMODE.GROUND) - h0, A:get_airspeed()))
	-- ---- the throttle closed: the nose held up, it settles back down, flares, touches down
	A:set_thrustergrouplevel(THGROUP.MAIN, 0)
	local t1 = oapi.get_simtime()
	local down, vs, ptouch = nil, 0, 0
	while oapi.get_simtime() - t1 < 90 do
		proc.wait_frames(1)
		local h = A:get_altitude(ALTMODE.GROUND) - h0
		-- (the sink rate wanted: 3 m/s, easing to 0.5 m/s from 8 m down; the nose up as it sinks faster)
		local vt = -clamp(0.5 + 2.5 * (h - 1) / 7, 0.5, 3)
		local vsNow = A:get_airspeedvector(REFFRAME.HORIZON).y
		hands(clamp(6 + 2 * (vt - vsNow), 2, 10))
		flightlog("landing")
		if A:get_groundcontact() then down = oapi.get_simtime() - t1; vs = A:get_airspeedvector(REFFRAME.HORIZON).y; ptouch = math.deg(A:get_pitch()); break end
	end
	check("touchdown", down ~= nil and vs > -3 and ptouch > p0 + 1, string.format("down %s s after the throttle closed, sinking %.2f m/s, the nose %.1f deg up (main wheels first)",
		down and string.format("%.1f", down) or "never", -vs, ptouch))
	-- ---- the nose lowered, the brakes on, to a stop
	local t2 = oapi.get_simtime()
	local air, braked = 0, false
	while oapi.get_simtime() - t2 < 60 and A:get_groundspeed() > 0.2 do
		proc.wait_frames(1)
		A:set_adclevel(AIRCTRL.ELEVATOR, clamp(-0.3 * (oapi.get_simtime() - t2), -0.6, 0))
		if not braked and oapi.get_simtime() - t2 > 2 then A:set_wheelbrakelevel(1.0, 0, true); braked = true end
		hands(nil)
		flightlog("roll-out")
		if not A:get_groundcontact() then air = air + 1 end
	end
	A:set_wheelbrakelevel(0, 0, true)
	proc.wait_simdt(2)
	check("stop", A:get_groundspeed() < 0.3 and air < 10 and math.abs(A:get_altitude(ALTMODE.GROUND) - h0) < 0.15,
		string.format("stopped %.0f m from the start, on its wheels (%.2f m up, %.2f at the start)", along(), A:get_altitude(ALTMODE.GROUND), h0))
	check("whole", lost(A) == 0, string.format("%d parts, %d lost (damage model %s)", A:get_partcount(), lost(A), A:get_damagemodel() ~= 0 and "on" or "off"))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
