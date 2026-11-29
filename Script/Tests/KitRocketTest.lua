-- [m2a] A rocket of kit parts flies its sequence (Scenarios/Tests/KitRocketTest.scn; design 5, M2a):
-- KitRocket (Tests/Kit/KitRocket, written by hand: kit types and sizes only, filled in by Save's
-- copy of the kit's values) - a crew pod and parachute on a stage of kit parts (the stack member
-- S1: decoupler, adapter, two tanks, the large kerosene engine) - stands on the launch stand. The
-- test's pilot uses Space and the throttle keys and nothing else: Space ignites the stage, the
-- throttle opens, it lifts off and climbs straight; at 3 km Space shuts the stage down and
-- separates it; past the top Space opens the parachute, the pod sinks slowly under it and lands
-- upright on its base.

local failed = false
local function log(s) oapi.write_log("KitRocketTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function V(n) local h = oapi.get_objhandle(n); return h and vessel.get_interface(h) or nil end
local function landed(v) return v:get_flightstatus() % 2 == 1 end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end
local function dist(a, b) return vec.length(vec.sub(a:get_globalpos(), b:get_globalpos())) end
-- the angle [deg] between the ship's axis (+z) and the local vertical
local function tilt(v)
	local earth = oapi.get_objhandle("Earth")
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(earth)))
	local axis = vec.unit(vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:get_globalpos()))
	return math.deg(math.acos(math.min(1, vec.dotp(up, axis))))
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end

local function main()
	proc.wait_frames(2)
	local R, S1, P = V("R"), V("R-s1"), V("P")
	check("made", R and S1 and P, "the pod, its first stage (the stack member) and the stand")
	local np = R:get_partcount() + S1:get_partcount()
	check("parts", R:get_partcount() == 2 and S1:get_partcount() == 5 and R:get_channel("dock:aft") == 1,
		string.format("the pod %d parts, the stage %d, docked %s", R:get_partcount(), S1:get_partcount(), tostring(R:get_channel("dock:aft") == 1)))
	local full = S1:get_propellantmass(S1:get_propellanthandle(0))
	log(string.format("on the stand: %.0f kg in all, the stage's propellant %.0f kg", R:get_mass() + S1:get_mass(), full))
	proc.wait_simdt(3)
	check("stand", landed(R), "held on the stand")
	-- ---- Space ignites the stage (the throttle closed: nothing burns yet), the keys open it
	space()
	check("step ignite", R:get_channel("stage:step") == 1, "Space ran the first step")
	local t0 = oapi.get_simtime()
	while R:get_thrustergrouplevel(THGROUP.MAIN) < 1 and oapi.get_simtime() - t0 < 20 do
		oapi.simulateimmediatekey(OAPI_KEY.ADD, OAPI_KEY.LCONTROL)
		proc.wait_frames(1)
	end
	check("throttle", R:get_thrustergrouplevel(THGROUP.MAIN) >= 1, string.format("full throttle by the keys after %.1f s", oapi.get_simtime() - t0))
	local a0 = R:get_altitude()
	local liftoff, worst = nil, 0
	while oapi.get_simtime() - t0 < 90 do
		proc.wait_frames(1)
		if not liftoff and not landed(R) and R:get_altitude() > a0 + 1 then liftoff = oapi.get_simtime() - t0 end
		if liftoff then worst = math.max(worst, tilt(R)) end
		if R:get_altitude() > 3000 then break end
	end
	local s = R:get_airspeedvector(REFFRAME.HORIZON)
	check("lift-off", liftoff ~= nil, string.format("off the stand %s s after the throttle opened", liftoff and string.format("%.1f", liftoff) or "never"))
	check("climb", R:get_altitude() > 3000 and s.y > 100, string.format("%.0f m up at %.0f m/s, %.0f s after the throttle opened", R:get_altitude(), s.y, oapi.get_simtime() - t0))
	check("straight", worst < 5, string.format("the nose at most %.1f deg from the vertical", worst))
	local burnt = full - S1:get_propellantmass(S1:get_propellanthandle(0))
	check("burns its own", burnt > 1000, string.format("the stage burnt %.0f kg of its own propellant", burnt))
	-- ---- Space: the stage shuts down and separates
	space()
	proc.wait_simdt(3)
	check("step separate", R:get_channel("stage:step") == 2 and R:get_channel("dock:aft") == 0,
		string.format("step %d, the pod's joint dock free: %s", R:get_channel("stage:step"), tostring(R:get_channel("dock:aft") == 0)))
	local d3 = dist(R, S1)
	check("apart", d3 > 9 and S1:get_thrustergrouplevel(THGROUP.MAIN) == 0, string.format("the stage %.1f m from the pod 3 s later, its engine %.0f", d3, S1:get_thrustergrouplevel(THGROUP.MAIN)))
	-- ---- coast to the top, then Space opens the parachute
	local top = 0
	while oapi.get_simtime() - t0 < 200 do
		proc.wait_frames(1)
		top = math.max(top, R:get_altitude())
		if R:get_airspeedvector(REFFRAME.HORIZON).y < -20 then break end
	end
	check("top", top > 4000, string.format("the pod coasted up to %.0f m", top))
	space()
	check("step chute", R:get_channel("stage:step") == 3, "Space ran the parachute step")
	proc.wait_simdt(15)
	local a1 = R:get_altitude()
	proc.wait_simdt(10)
	local sink = (a1 - R:get_altitude()) / 10
	check("under the parachute", R:get_channel("anim:deploy") == 1 and sink > 3 and sink < 15,
		string.format("the canopy open (%.2f), sinking at %.1f m/s, %.0f m up", R:get_channel("anim:deploy"), sink, R:get_altitude()))
	-- ---- down on its base (the heat shield), upright (some 9 minutes)
	local t2 = oapi.get_simtime()
	local vtouch = 0
	while oapi.get_simtime() - t2 < 900 and not R:get_groundcontact() do
		if R:get_altitude(ALTMODE.GROUND) > 5 then vtouch = R:get_airspeedvector(REFFRAME.HORIZON).y end
		proc.wait_frames(1)
	end
	proc.wait_simdt(5)
	check("down", R:get_groundcontact() and R:get_groundspeed() < 0.5 and vtouch > -15 and tilt(R) < 20,
		string.format("down %.0f s later at %.1f m/s, its axis %.1f deg from the vertical (on its base)", oapi.get_simtime() - t2, -vtouch, tilt(R)))
	check("the stage fell", S1:get_altitude() < 50, string.format("the spent stage %.0f m up", S1:get_altitude()))
	check("whole", lost(R) + lost(S1) == 0 and R:get_partcount() + S1:get_partcount() == np, string.format("%d parts lost", lost(R) + lost(S1)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
