-- [impl13] Radial boosters: drag and throttle after staging (Scenarios/Tests/KitBoostersTest.scn).
-- The acceptance playtest's rocket (Tests/Kit/KitBoosters, one ship: a pod on a hydrogen core with
-- four solid boosters on side decouplers; its steps jettison parts) is set going at 25 km. Two
-- blockers the playtest found, flown as the player would, with the keys:
--  - drag: after the first jettison the ship had no drag at all (the parts' drag elements act at
--    the centre-of-gravity station, which the core took for a jettisoned decoupler's place);
--  - throttle: after the boosters were dropped Ctrl+Num+ could not bring the core engine back
--    (the main group still averaged in the four lost boosters' engines at 0).

local failed = false
local function log(s) oapi.write_log("KitBoostersTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local earth, R
-- set going east from above where it stands: height alt [m], airspeed along a path climbing
-- [deg] above the horizon, its nose along the path; no rotation
local function launch(v, alt, speed, climb)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local a = math.rad(climb)
	local z = vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a)))
	local y = vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a)))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(z, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end

-- the drag's cw x area [m^2]: the drag over the dynamic pressure
local function cwa(v) local q = v:get_dynpressure(); return q > 0 and v:get_drag() / q or 0 end
local function main_level(v) return v:get_thrustergrouplevel(THGROUP.MAIN) end
-- Ctrl+Num+ held (at most 20 s): the main engines' level after
local function throttle_up(v)
	local t0 = oapi.get_simtime()
	while main_level(v) < 1 and oapi.get_simtime() - t0 < 20 do
		oapi.simulateimmediatekey(OAPI_KEY.ADD, OAPI_KEY.LCONTROL)
		proc.wait_frames(1)
	end
	return main_level(v), oapi.get_simtime() - t0
end
local function cut(v)
	for i = 1, 3 do oapi.simulateimmediatekey(OAPI_KEY.MULTIPLY); proc.wait_frames(1) end -- (Num*: held, as a key is)
	proc.wait_frames(2)
	return main_level(v)
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local h = oapi.get_objhandle("B")
	local B = h and vessel.get_interface(h)
	check("made", B ~= nil and B:get_partcount() == 19, "the rocket of 19 parts")
	if not B then return end
	launch(B, 25000, 700, 30)
	proc.wait_simdt(1)
	local a0 = cwa(B)
	log(string.format("at %.0f m, %.0f m/s, q %.1f kPa: drag %.1f kN, cw x area %.2f m^2", B:get_altitude(), B:get_airspeed(), B:get_dynpressure() / 1000, B:get_drag() / 1000, a0))
	check("drag before", a0 > 1, string.format("the whole rocket's drag: cw x area %.2f m^2", a0))
	-- ---- the throttle keys open the boosters and the core, Num* cuts them
	local l1, t1 = throttle_up(B)
	check("throttle", l1 >= 0.999, string.format("main %.3f by the keys after %.1f s", l1, t1))
	proc.wait_simdt(1)
	check("cut", cut(B) == 0, "Num* cuts the main engines")
	-- ---- Space drops the boosters and their decouplers
	space()
	proc.wait_simdt(1)
	local a1 = cwa(B)
	check("boosters dropped", lost(B) == 8 and B:get_channel("stage:step") == 1, string.format("step %d: %d parts lost", B:get_channel("stage:step"), lost(B)))
	check("drag after boosters", a1 > 0.5 and a1 < a0, string.format("the core's drag: cw x area %.2f m^2 (%.2f with the boosters)", a1, a0))
	-- ---- the throttle keys relight the core engine
	local l2, t2 = throttle_up(B)
	proc.wait_frames(2)
	local T = vec.length(B:get_thrustvector())
	check("relight", l2 >= 0.999 and T > 50000, string.format("main %.3f by the keys after %.1f s, thrust %.0f kN", l2, t2, T / 1000))
	check("cut again", cut(B) == 0, "Num* cuts the core engine")
	-- ---- Space drops the core: the pod alone keeps its drag
	space()
	proc.wait_simdt(1)
	local a2 = cwa(B)
	check("core dropped", lost(B) == 12 and B:get_channel("stage:step") == 2, string.format("step %d: %d parts lost", B:get_channel("stage:step"), lost(B)))
	check("drag of the pod", a2 > 0.5, string.format("the pod's drag: cw x area %.2f m^2", a2))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
