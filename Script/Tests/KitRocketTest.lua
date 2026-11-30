-- [m2a] A rocket of kit parts flies its sequence (Scenarios/Tests/KitRocketTest.scn; design 5, M2a):
-- KitRocket (Tests/Kit/KitRocket, written by hand: kit types and sizes only, filled in by Save's
-- copy of the kit's values) - a crew pod and parachute on two stages of kit parts (the stack
-- members S2: a 2.0 m tank and the small kerosene engine in an interstage; S1: two 3.0 m tanks on
-- the engine plate with five small kerosene engines) - stands on the launch stand. The test's pilot
-- uses Space and the throttle keys and nothing else: Space ignites the first stage, the throttle
-- opens, it lifts off and climbs straight; at 3 km Space drops the first stage and lights the
-- second; when the second burns out (a part load: near 10 km) Space drops it; past the top Space
-- opens the parachute, the pod sinks slowly under it and lands upright on its base.
-- [aero] The stages drop spent, as stages do: with the parts' drag shielded along the stack, the
-- pod (2.7 m^2 of drag on 3 t) slows faster than a second stage still heavy with propellant, which
-- would run into it after the separation.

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
	local R, S2, S1, P = V("R"), V("R-s2"), V("R-s1"), V("P")
	check("made", R and S2 and S1 and P, "the pod, its two stages (the stack members) and the stand")
	local np = R:get_partcount() + S2:get_partcount() + S1:get_partcount()
	check("parts", R:get_partcount() == 2 and S2:get_partcount() == 4 and S1:get_partcount() == 9 and R:get_channel("dock:aft") == 1,
		string.format("the pod %d parts, the second stage %d, the first %d, docked %s", R:get_partcount(), S2:get_partcount(), S1:get_partcount(), tostring(R:get_channel("dock:aft") == 1)))
	S2:set_propellantmass(S2:get_propellanthandle(0), 1500) -- [aero] (the part load: it burns out near 10 km)
	local full = S1:get_propellantmass(S1:get_propellanthandle(0))
	local full2 = S2:get_propellantmass(S2:get_propellanthandle(0))
	log(string.format("on the stand: %.0f kg in all, the stages' propellant %.0f and %.0f kg", R:get_mass() + S2:get_mass() + S1:get_mass(), full, full2))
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
	check("burns its own", burnt > 1000 and S2:get_propellantmass(S2:get_propellanthandle(0)) == full2,
		string.format("the first stage burnt %.0f kg of its own propellant, the second none", burnt))
	-- ---- Space: the first stage shuts down and separates, the second lights 1 s later
	space()
	proc.wait_simdt(3)
	local d3 = dist(S2, S1)
	check("stage 1", R:get_channel("stage:step") == 2 and R:get_channel("dock:aft") == 1 and S1:get_thrustergrouplevel(THGROUP.MAIN) == 0 and d3 > 9,
		string.format("step %d: the first stage %.1f m off 3 s later, its engines %.0f; the pod still on the second", R:get_channel("stage:step"), d3, S1:get_thrustergrouplevel(THGROUP.MAIN)))
	local T2 = vec.length(S2:get_thrustvector())
	check("stage 2 lit", T2 > 150000, string.format("the second stage's engine at %.0f kN", T2 / 1000))
	while oapi.get_simtime() - t0 < 200 and S2:get_propellantmass(S2:get_propellanthandle(0)) > 0 do proc.wait_frames(1) end
	local burnt2 = full2 - S2:get_propellantmass(S2:get_propellanthandle(0))
	check("climb on stage 2", R:get_altitude() > 8000 and R:get_airspeedvector(REFFRAME.HORIZON).y > 150 and burnt2 > 1400,
		string.format("burnt out %.0f m up at %.0f m/s, the second stage burnt %.0f kg", R:get_altitude(), R:get_airspeedvector(REFFRAME.HORIZON).y, burnt2))
	-- ---- Space: the spent second stage separates
	space()
	proc.wait_simdt(3)
	check("stage 2", R:get_channel("stage:step") == 3 and R:get_channel("dock:aft") == 0 and dist(R, S2) > 5,
		string.format("step %d: the pod free, the second stage %.1f m off", R:get_channel("stage:step"), dist(R, S2)))
	-- ---- coast to the top, then Space opens the parachute (some 30 m/s up high in the thin air, 10 m/s at the ground)
	local top = 0
	while oapi.get_simtime() - t0 < 600 do
		proc.wait_frames(1)
		top = math.max(top, R:get_altitude())
		if R:get_airspeedvector(REFFRAME.HORIZON).y < -20 then break end
	end
	check("top", top > 12000, string.format("the pod coasted up to %.0f m", top))
	space()
	check("step chute", R:get_channel("stage:step") == 4, "Space ran the parachute step")
	-- [impl13] the step arms the chute: it opens by itself once below 180 m/s and 5 km over the ground
	proc.wait_simdt(2)
	check("armed", R:get_channel("anim:deploy") == 0 and R:get_altitude(ALTMODE.GROUND) > 5000,
		string.format("still packed at %.0f m (armed): canopy %.2f", R:get_altitude(ALTMODE.GROUND), R:get_channel("anim:deploy")))
	local ta = oapi.get_simtime()
	local openAlt, openSpd
	while oapi.get_simtime() - ta < 600 and R:get_channel("anim:deploy") == 0 do
		openAlt, openSpd = R:get_altitude(ALTMODE.GROUND), R:get_airspeed()
		proc.wait_frames(1)
	end
	check("opened", R:get_channel("anim:deploy") > 0 and openAlt and openAlt <= 5050 and openSpd < 181,
		string.format("it opened by itself at %.0f m and %.0f m/s", openAlt or -1, openSpd or -1))
	proc.wait_simdt(15)
	local a1 = R:get_altitude()
	proc.wait_simdt(10)
	local sink = (a1 - R:get_altitude()) / 10
	check("under the parachute", R:get_channel("anim:deploy") == 1 and sink > 3 and sink < 40,
		string.format("the canopy open (%.2f), sinking at %.1f m/s, %.0f m up", R:get_channel("anim:deploy"), sink, R:get_altitude()))
	-- ---- down on its base (the heat shield), upright (some 9 minutes)
	local t2 = oapi.get_simtime()
	local vtouch = 0
	while oapi.get_simtime() - t2 < 4000 and not R:get_groundcontact() do
		if R:get_altitude(ALTMODE.GROUND) > 5 then vtouch = R:get_airspeedvector(REFFRAME.HORIZON).y end
		proc.wait_frames(1)
	end
	proc.wait_simdt(5)
	check("down", R:get_groundcontact() and R:get_groundspeed() < 0.5 and vtouch > -15 and tilt(R) < 20,
		string.format("down %.0f s later at %.1f m/s, its axis %.1f deg from the vertical (on its base)", oapi.get_simtime() - t2, -vtouch, tilt(R)))
	check("the stages fell", S1:get_altitude() < 50 and S2:get_altitude() < 50, string.format("the spent stages %.0f and %.0f m up", S1:get_altitude(), S2:get_altitude()))
	check("whole", lost(R) + lost(S2) + lost(S1) == 0 and R:get_partcount() + S2:get_partcount() + S1:get_partcount() == np, string.format("%d parts lost", lost(R) + lost(S2) + lost(S1)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
