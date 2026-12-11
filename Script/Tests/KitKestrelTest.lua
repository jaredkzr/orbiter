-- [impl18] The third acceptance playtest's Kestrel (Scenarios/Tests/KitKestrelTest.scn; damage on).
-- (4) Its upper engine burned from lift-off inside the interstage adapter: now it is held until the
-- step that drops the core fires it, and the main propellant gauge shows the burning stage's tank.
-- (6) 100x under the parachute broke it off (43 g) and the pod hit the ground at 406 m/s: coming down
-- below 10 km, and under the canopy, the time acceleration is held to 10x. (12) The pod was dragged
-- over a hillside by its canopy, never "landed": the chute is let go on touchdown, and the pod at rest
-- counts as landed.

local failed = false
local function log(s) oapi.write_log("KitKestrelTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- set going from above a place (lng, lat [deg]; nil: where it is): height alt [m], speed along a
-- path climbing [deg] above the horizon, its nose along the path (base first: retro)
local function launch(v, alt, speed, climb, retro, lng, lat)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	if lng then e.lng = math.rad(lng); e.lat = math.rad(lat) end
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local a = math.rad(climb)
	local z = vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a)))
	local y = vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a)))
	local vel = z
	if retro then z = vec.mul(z, -1); y = vec.mul(y, -1) end
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(vel, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end
local function lostCount(v) local n = 0; for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end; return n end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local K = vessel.get_interface(oapi.get_objhandle("K"))
	-- (4) high up, climbing, the main engines at full throttle: the core and the boosters burn, the upper engine waits
	launch(K, 60000, 2000, 10)
	proc.wait_frames(5)
	K:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(1)
	local up0, core0 = K:get_channel("thruster:main"), K:get_channel("thruster:engine2_main")
	check("held", up0 < 1e-6 and core0 > 0.99, string.format("upper engine %.2f, core %.2f at full throttle", up0, core0))
	local upper0 = K:get_channel("tank:main")
	-- the main propellant gauge (the default tank): the core's (tank2), not the pod's RCS store (tanks: rcs, main, tank2, ...)
	check("gauge", K:get_default_propellantresource() == K:get_propellanthandle(2), "the main propellant gauge shows the core's tank")
	space(); proc.wait_simdt(0.5) -- (release: nothing holds it up here)
	space(); proc.wait_simdt(1)   -- the boosters
	check("still held", K:get_channel("thruster:main") < 1e-6, "the upper engine waits while the core burns")
	space()                       -- the core leaves; 1 s later its step fires the upper engine
	proc.wait_simdt(0.5)
	check("not yet", K:get_channel("thruster:main") < 1e-6, string.format("0.5 s after the core: %.2f", K:get_channel("thruster:main")))
	proc.wait_simdt(1.5)
	check("fired", K:get_channel("thruster:main") > 0.99, string.format("the upper engine at %.2f after its step", K:get_channel("thruster:main")))
	check("burning", K:get_channel("tank:main") < upper0, string.format("the upper tank %.4f -> %.4f", upper0, K:get_channel("tank:main")))
	check("gauge up", K:get_default_propellantresource() == K:get_propellanthandle(1), "the gauge follows the upper stage's tank")
	K:set_thrustergrouplevel(THGROUP.MAIN, 0)
	space(); proc.wait_simdt(1)   -- the pod alone
	local n0 = lostCount(K)
	-- (6) the pod falls from 9 km at 30 m/s: slow (little dynamic pressure), but coming down near the ground
	launch(K, 9000, 30, -89, true, -81.2, 28.5)
	proc.wait_frames(3)
	oapi.set_tacc(100)
	proc.wait_frames(3)
	check("descent warp", oapi.get_tacc() <= 10.0001, string.format("100x asked for at 9 km coming down: %gx", oapi.get_tacc()))
	oapi.set_tacc(1)
	oapi.simulatebufferedkey(OAPI_KEY.P) -- (armed: opens below 180 m/s and 5 km)
	local t0, opened = oapi.get_simtime(), false
	while oapi.get_simtime() - t0 < 200 and not opened do
		proc.wait_frames(1)
		opened = K:get_channel("anim:deploy") > 0.5
	end
	check("opened", opened, string.format("at %.0f m, %.0f m/s", K:get_altitude(), K:get_airspeed()))
	if not opened then return end
	proc.wait_simdt(10)
	oapi.set_tacc(100)
	proc.wait_frames(3)
	check("chute warp", oapi.get_tacc() <= 10.0001, string.format("100x asked for under the canopy: %gx", oapi.get_tacc()))
	-- down at 10x, then: the canopy let go, the pod at rest and landed
	local peak, touched = 0, nil
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 900 and not touched do
		proc.wait_frames(1)
		peak = math.max(peak, math.sqrt(K:get_channel("load") ^ 2 + K:get_channel("loadz") ^ 2))
		if K:get_channel("contact") > 0 or K:get_flightstatus() % 2 == 1 then touched = oapi.get_simtime() end
	end
	oapi.set_tacc(1)
	check("down", touched ~= nil, string.format("touchdown after %.0f s, peak %.1f g under the canopy", (touched or 0) - t0, peak))
	if not touched then return end
	check("gentle", peak < 6.0, string.format("peak load %.2f g", peak))
	proc.wait_simdt(3)
	check("let go", K:get_channel("anim:deploy") < 0.9, string.format("the canopy's deploy %.2f, 3 s after touchdown", K:get_channel("anim:deploy")))
	local landed = false
	local t1 = oapi.get_simtime()
	while oapi.get_simtime() - t1 < 30 and not landed do proc.wait_frames(1); landed = K:get_flightstatus() % 2 == 1 end
	check("landed", landed, string.format("landed %.0f s after touchdown", oapi.get_simtime() - touched))
	check("whole", lostCount(K) == n0, string.format("%d parts lost coming down", lostCount(K) - n0))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
