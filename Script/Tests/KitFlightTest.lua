-- [catalogue] A ship built from kit parts lifts off (Scenarios/Tests/KitFlightTest.scn): the pilot
-- ship, the definition the creator's kit model assembles (Creator.Kit), stands on its legs with its
-- tanks full (no tank line: the definition's initial fill), and the test's pilot opens the throttle
-- by its keys - Ctrl+Numpad+ held, as a player holds it - and nothing else. It lifts off, climbs
-- past 1000 m close to straight up, stages nothing and loses nothing.

local failed = false
local function log(s) oapi.write_log("KitFlightTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local HEIGHT = 1000   -- [m] the height to reach

-- the angle [deg] between the ship's axis (+z) and the local vertical
local function tilt(v)
	local earth = oapi.get_objhandle("Earth")
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(earth)))
	local axis = vec.unit(vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:get_globalpos()))
	return math.deg(math.acos(math.min(1, vec.dotp(up, axis))))
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local function main()
	proc.wait_frames(2)
	local k = vessel.get_interface("K")
	local nv, np = vessel.get_count(), k:get_partcount()
	-- ---- full tanks (the scenario has no tank line), standing on its legs
	local full = true
	for i = 0, k:get_propellantcount() - 1 do
		local h = k:get_propellanthandle(i)
		if k:get_propellantmass(h) < k:get_propellantmaxmass(h) - 1e-6 then full = false end
	end
	check("tanks", full and k:get_propellantcount() == 2, string.format("%d tanks, all full: %.0f kg", k:get_propellantcount(), k:get_mass() - k:get_emptymass()))
	proc.wait_simdt(5)
	local a0 = k:get_altitude(ALTMODE.GROUND)
	check("stand", k:get_groundcontact() and k:get_channel("anim:deploy") == 1, string.format("on its legs, %.2f m up", a0))
	-- ---- the pilot holds Ctrl+Numpad+ until the throttle is full
	local t0 = oapi.get_simtime()
	while k:get_thrustergrouplevel(THGROUP.MAIN) < 1 and oapi.get_simtime() - t0 < 20 do
		oapi.simulateimmediatekey(OAPI_KEY.ADD, OAPI_KEY.LCONTROL)
		proc.wait_frames(1)
	end
	local lvl = k:get_thrustergrouplevel(THGROUP.MAIN)
	check("throttle", lvl >= 1, string.format("full throttle by the keys after %.1f s (%.2f)", oapi.get_simtime() - t0, lvl))
	-- ---- up
	local liftoff, worst, top = nil, 0, 0
	while oapi.get_simtime() - t0 < 60 do
		proc.wait_frames(1)
		local alt = k:get_altitude(ALTMODE.GROUND)
		if not liftoff and alt > a0 + 1 then liftoff = oapi.get_simtime() - t0 end
		if liftoff then worst = math.max(worst, tilt(k)) end
		top = math.max(top, alt)
		if alt > HEIGHT then break end
	end
	check("lift-off", liftoff ~= nil, string.format("off the ground %s s after the throttle opened", liftoff and string.format("%.1f", liftoff) or "never"))
	local s = k:get_horizonairspeedvector()
	check("climb", top > HEIGHT and s.y > 50, string.format("%.0f m up (to reach %d) at %.0f m/s, %.0f s after the throttle opened", top, HEIGHT, s.y, oapi.get_simtime() - t0))
	check("straight", worst < 10, string.format("the nose at most %.1f deg from the vertical", worst))
	-- ---- nothing staged, nothing lost
	check("whole", vessel.get_count() == nv and k:get_partcount() == np and lost(k) == 0,
		string.format("%d vessels (as at the start), %d parts, %d lost", vessel.get_count(), k:get_partcount(), lost(k)))
	k:set_thrustergrouplevel(THGROUP.MAIN, 0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
