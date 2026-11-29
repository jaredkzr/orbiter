-- [m2a] A kit lander lands on its legs (Scenarios/Tests/KitLanderTest.scn; design 5, M2a):
-- KitLander (Tests/Kit/KitLander, written by hand: kit types and sizes only, filled in by Save's
-- copy of the kit's values; the hydrogen landing engine, which throttles down to a tenth) stands on
-- its legs on the Moon; the height it stands at is noted. It
-- is put 150 m up, upright, sinking at 5 m/s, with a fifth of its propellant. The test's pilot
-- works the throttle and nothing else - a sink rate that slows as the ground comes up, closed at
-- touchdown - and the lander must come down upright on its four feet, gently, at the height it
-- stood at, nothing broken (the scenario test runs with the damage model on).

local failed = false
local function log(s) oapi.write_log("KitLanderTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end
local moon
local function up(v) return vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(moon))) end
local function tilt(v)
	local axis = vec.unit(vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:get_globalpos()))
	return math.deg(math.acos(math.min(1, vec.dotp(up(v), axis))))
end

local function main()
	proc.wait_frames(2)
	moon = oapi.get_objhandle("Moon")
	local L = vessel.get_interface("L")
	local tank = L:get_propellanthandle(0)
	proc.wait_simdt(3)
	-- ---- standing on its legs: the height and the points it stands on
	local h0 = L:get_altitude(ALTMODE.GROUND)
	-- (the points it stands on: the legs' feet, 2.4 m out from its axis; the base under the engine
	-- bell, which it would stand on with its legs in, a ring of 0.4 m)
	local function feet()
		local a, b, c = L:get_touchdownpoints()
		return math.min(math.sqrt(a.x * a.x + a.y * a.y), math.sqrt(b.x * b.x + b.y * b.y), math.sqrt(c.x * c.x + c.y * c.y))
	end
	local tilt0 = tilt(L)
	check("stand", L:get_groundcontact() and L:get_channel("anim:deploy") == 1 and feet() > 2,
		string.format("on its legs, %.2f m up, its feet %.1f m out from its axis, %.1f deg from the vertical (the ground's slope)", h0, feet(), tilt0))
	-- ---- 150 m up, sinking at 5 m/s, upright, a fifth of the propellant left
	L:set_propellantmass(tank, 0.2 * L:get_propellantmaxmass(tank))
	-- (upright: +z along the local vertical, +y to the north)
	local st = L:get_status(2)
	local u = vec.unit(st.rpos)
	local r = vec.length(st.rpos)
	local e = oapi.global_to_equ(moon, L:get_globalpos())
	local c = oapi.get_globalpos(moon)
	local north = vec.sub(vec.sub(oapi.equ_to_global(moon, {lng = e.lng, lat = e.lat + 1e-6, rad = r}), c), st.rpos)
	local y = vec.unit(vec.sub(north, vec.mul(u, vec.dotp(north, u))))
	local z = u
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	st.status = 0
	st.rpos = vec.mul(u, r + 150)
	st.rvel = vec.add(vec.mul(st.rvel, (r + 150) / r), vec.mul(u, -5))
	st.vrot = {x = 0, y = 0, z = 0}
	local Rg = {m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z}
	st.arot = {x = math.atan2(Rg.m23, Rg.m33), y = -math.asin(Rg.m13), z = math.atan2(Rg.m12, Rg.m11)}
	L:defset_status(st)
	proc.wait_frames(2)
	check("aloft", not L:get_groundcontact() and L:get_altitude(ALTMODE.GROUND) > 140, string.format("%.0f m up, %.0f kg of propellant", L:get_altitude(ALTMODE.GROUND), L:get_propellantmass(tank)))
	-- ---- the pilot's throttle: the sink rate wanted falls with the height, the throttle follows it
	local g = 1.62
	local tmax = 0
	for i = 0, L:get_thrustercount() - 1 do
		local th = L:get_thrusterhandle(i)
		if L:get_thrusterdir(th).z > 0.9 then tmax = tmax + L:get_thrustermax0(th) end
	end
	local t0, touch, vtouch, worst = oapi.get_simtime(), nil, 0, 0
	local asked, lowest = 0, 1 -- (frames the pilot asked for less than the engine's 10 %; the lowest level it ran at)
	while oapi.get_simtime() - t0 < 120 do
		proc.wait_frames(1)
		local h = L:get_altitude(ALTMODE.GROUND) - h0
		local vs = L:get_airspeedvector(REFFRAME.HORIZON).y
		if L:get_groundcontact() or h < 0.2 then touch = oapi.get_simtime() - t0; vtouch = vs; break end
		local want = -math.min(6, math.max(1.2, 0.12 * h))
		local acc = g + 1.5 * (want - vs)
		-- (the level it ran at over the step just taken, then the pilot's new one)
		local th = L:get_thrusterhandle(0)
		for i = 0, L:get_thrustercount() - 1 do if L:get_thrusterdir(L:get_thrusterhandle(i)).z > 0.9 then th = L:get_thrusterhandle(i) end end
		local got = L:get_thrusterlevel(th)
		if got > 0 then lowest = math.min(lowest, got) end
		local want_lvl = math.max(0, math.min(1, L:get_mass() * acc / tmax))
		if want_lvl > 0 and want_lvl < 0.1 then asked = asked + 1 end
		L:set_thrustergrouplevel(THGROUP.MAIN, want_lvl)
		worst = math.max(worst, tilt(L))

	end
	L:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check("throttle range", asked == 0 or lowest >= 0.1 - 1e-6, string.format("the pilot asked for less than a tenth %d times; the engine ran at %.3f at least", asked, lowest))
	check("touchdown", touch ~= nil and vtouch > -2.5, string.format("down %s s after it was let go, at %.2f m/s", touch and string.format("%.1f", touch) or "never", -vtouch))
	proc.wait_simdt(8)
	local h1 = L:get_altitude(ALTMODE.GROUND)
	check("on its legs", math.abs(h1 - h0) < 0.15 and feet() > 2 and L:get_airspeed() < 0.05,
		string.format("standing still %.2f m up (%.2f before, with a full tank), on its feet", h1, h0))
	check("upright", worst < 1 and tilt(L) < 4, string.format("at most %.1f deg from the vertical coming down, %.1f deg standing", worst, tilt(L)))
	check("whole", lost(L) == 0 and L:get_partcount() == 7, string.format("%d parts, %d lost (damage model %s)", L:get_partcount(), lost(L), L:get_damagemodel() ~= 0 and "on" or "off"))
	log(string.format("propellant left %.0f kg", L:get_propellantmass(tank)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
