-- DeltaGlider V M5 task 4 (Scenarios/Tests/DGVPayloadFlightTest.scn): take-off and landing at the ends of what the bay
-- can hold (Systems.PayloadBay checks that no load goes past these). FA: the heaviest, tanks full. FB: the centre of mass
-- furthest forward, tanks nearly empty. FC: furthest aft. The RCS is off: the control surfaces alone.
-- Take-off as DGVTakeoffTest's: stick fully back until 30 m up, then let go. Landing: put on a 2 degree glide 40 m over the
-- runway, engines idle, a plain pilot's hand on the stick (sink rate by the height), brakes once down.
local failed = false
local function log(s) oapi.write_log("DGVPayloadFlightTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local deg, rad = math.deg, math.rad
local HDG = rad(330.01)
local earth, R
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function stick(v, e) v:set_adclevel(AIRCTRL.ELEVATOR, e); proc.wait_frames(1) end

local function takeoff(n, vback, vmax)
	local v = vessel.get_interface(n)
	oapi.set_focusobject(v:get_handle())
	proc.wait_simdt(2)
	v:set_rcsmode(0)
	local h0, t0 = v:get_altitude(ALTMODE.GROUND), oapi.get_simtime()
	local cg
	local off, voff, ground, pmax, amax, fell, top, h = nil, 0, 0, 0, 0, 0, 0, 0
	local function step(e)
		stick(v, e)
		local p = deg(v:get_pitch()); h = v:get_altitude(ALTMODE.GROUND) - h0
		if v:get_groundcontact() and h < 1 then ground = math.max(ground, p) end
		if not off and h > 1 then off, voff, cg = oapi.get_simtime() - t0, v:get_airspeed(), v:get_channel("dgv:cg") end
		pmax, top = math.max(pmax, p), math.max(top, h)
		if v:get_airspeed() > 40 then amax = math.max(amax, deg(v:get_aoa())) end
		fell = math.max(fell, top - h)
	end
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	while oapi.get_simtime() - t0 < 60 and h < 30 do step(v:get_airspeed() >= vback and 1 or 0) end
	local climb = h
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 12 do step(0) end
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check(n .. " take-off", off ~= nil and voff < vmax and ground < 14 and pmax < 30 and amax < 17 and fell < 1 and h > climb + 50,
		string.format("%.0f kg, centre of mass %.2f as it left the ground: off at %.0f m/s, nose at most %.1f up on the wheels, %.1f in the air, angle of attack to %.1f, sank %.1f m, %.0f m up",
		v:get_mass(), cg or 0, voff, ground, pmax, amax, fell, h))
end

-- on the glide: height [m] of the ship's origin over the ground, speed [m/s], along the runway from pos (radians)
local function glide(v, pos, alt, speed, dive, pitch)
	local c = oapi.get_globalpos(earth)
	local function at(dn, de, r) return vec.sub(oapi.equ_to_global(earth, {lng=pos.lng + de, lat=pos.lat + dn, rad=r}), c) end
	local p0 = at(0, 0, pos.rad + alt)
	local up = vec.unit(p0)
	local north, east = vec.unit(vec.sub(at(1e-6, 0, pos.rad + alt), p0)), vec.unit(vec.sub(at(0, 1e-6, pos.rad + alt), p0))
	local ahead = vec.add(vec.mul(north, math.cos(HDG)), vec.mul(east, math.sin(HDG)))
	local function tilt(a) return vec.add(vec.mul(ahead, math.cos(a)), vec.mul(up, math.sin(a))), vec.sub(vec.mul(up, math.cos(a)), vec.mul(ahead, math.sin(a))) end
	local path = tilt(-rad(dive))
	local z, y = tilt(rad(pitch))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}; st.rpos = p0
	st.rvel = vec.add(vec.mul(east, 2 * math.pi / 86164.1 * (pos.rad + alt) * math.cos(pos.lat)), vec.mul(path, speed))
	st.arot = {x=math.atan2(z.y, z.z), y=-math.asin(z.x), z=math.atan2(y.x, x.x)}
	v:defset_status(st)
end

local function landing(n, pos, speed)
	local v = vessel.get_interface(n)
	oapi.set_focusobject(v:get_handle())
	v:set_channel("sys:ctrl:park_brk", 0)
	glide(v, pos, 40, speed, 2, 3)
	-- (hands off the ship carries its weight; the stick adds to it: a tenth of it per m/s of sink too much)
	local t0, down, sink, vdown, pdown, pmax, hop, most, vs, sum = oapi.get_simtime(), nil, 0, 0, 0, 0, 0, 0, 0, 0
	local floor
	while oapi.get_simtime() - t0 < 60 do
		local h = v:get_altitude(ALTMODE.GROUND)
		vs = v:get_airspeedvector(REFFRAME.HORIZON).y
		if not down then
			local want = -clamp(0.25 * (h - 3), 0.7, 4)
			sum = clamp(sum + 0.0008 * (want - vs), -0.5, 0.5)
			local e = clamp(0.1 * (want - vs) + sum - 0.5 * v:get_angvel().x, -1, 1)
			most = math.max(most, math.abs(e)); stick(v, e)
			if v:get_groundcontact() then down, sink, vdown, pdown, floor = oapi.get_simtime(), -vs, v:get_airspeed(), deg(v:get_pitch()), h end
		else
			stick(v, 0)
			if oapi.get_simtime() - down > 4 then v:set_wheelbrakelevel(1) end
			hop = math.max(hop, h - floor)
			if v:get_airspeed() < 1 then break end
		end
		pmax = math.max(pmax, deg(v:get_pitch()))
	end
	check(n .. " landing", down ~= nil and sink < 2.5 and pmax < 15 and hop < 2 and most < 0.95 and v:get_airspeed() < 1 and math.abs(deg(v:get_bank())) < 3,
		string.format("%.0f kg: down after %.0f s at %.0f m/s, sinking %.1f m/s, nose %.1f up (at most %.1f), hopped %.1f m, stick at most %.2f, stopped %s",
		v:get_mass(), (down or 0) - t0, vdown, sink, pdown, pmax, hop, most, tostring(v:get_airspeed() < 1)))
end

local function main()
	proc.wait_frames(3)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local pos = {}
	for _, n in ipairs({"FA", "FB", "FC"}) do
		local v = vessel.get_interface(n)
		pos[n] = oapi.global_to_equ(earth, v:get_globalpos())
		pos[n].rad = pos[n].rad - v:get_altitude(ALTMODE.GROUND)
	end
	takeoff("FA", 60, 118); landing("FA", pos.FA, 118)
	takeoff("FB", 50, 106); landing("FB", pos.FA, 95)
	takeoff("FC", 50, 106); landing("FC", pos.FA, 90)
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
