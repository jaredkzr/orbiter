-- A staged ship loaded in the middle of its sequence (Scenarios/Tests/
-- StackFlightRoundtrip.scn, saved by StackFlightTest in the build tree, in
-- the 2 s wait after stage 1's separation): the stack is not made again,
-- the step under way goes on (the ship's engine lights when the wait is
-- over, at the saved throttle; the pilot throttles up), stage 1 still
-- burning behind it, and the ship flies on to orbit, dropping its fairing
-- as debris on the way.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("StackFlightLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, n) local ok, x = pcall(function() return v:get_channel(n) end); return ok and x or nil end

local function main()
	local e = dofile("Script/Tests/StackFlightRoundtrip_expect.lua")
	proc.wait_frames(1)
	local R, S1 = G.V("R"), G.V("R-s1")
	local thMain = R:get_thrusterhandle(0)
	local n = 0
	for i = 0, vessel.get_count() - 1 do
		local v = vessel.get_interface(vessel.get_handle(i))
		if v:get_classname():find("^StackRocket") then n = n + 1 end
	end
	check("loaded", n == 4 and S1 ~= nil, string.format("the ship and its three members, none made again (%d)", n))
	check("loaded", ch(R, "dock:aft") == 0 and ch(R, "stage:step") == e.step, string.format("stage 1 apart, step %s (saved %d)", tostring(ch(R, "stage:step")), e.step))
	check("loaded", math.abs(R:get_mass() - e.mass) < 0.05, string.format("mass %.3f kg (saved %.3f)", R:get_mass(), e.mass))
	check("wait", R:get_thrusterlevel(thMain) == 0, "the ship's engine still waits")
	local t0 = oapi.get_simtime()
	local tLit, tFair, tOrbit
	local nl = 0
	while oapi.get_simtime() - t0 < 1200 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		local alt = R:get_altitude(ALTMODE.GROUND)
		if tLit then G.steer(R, G.insert(R, 160e3, 180e3)) end
		if not tLit and R:get_thrusterlevel(thMain) > 0 then
			tLit = t
			check("wait", t > 0.5 and t < 2.1, string.format("the step went on: the engine lit %.2f s after loading", t))
			check("wait", math.abs(R:get_thrusterlevel(thMain) - 0.02) < 1e-6, string.format("at the throttle saved (%.3f)", R:get_thrusterlevel(thMain)))
			R:set_thrustergrouplevel(THGROUP.MAIN, 1)
		end
		if not tFair and ch(R, "stage:step") == 4 then tFair = t; check("fairing", alt > 110e3, string.format("dropped at %.0f km", alt / 1000)) end
		if tLit and G.pe(R) > 130e3 then R:set_thrustergrouplevel(THGROUP.MAIN, 0); tOrbit = t; break end
		if tLit and R:get_propellantmass(R:get_propellanthandle(0)) < 1 then break end
		if t >= nl then
			log(string.format("t %.0f: alt %.1f km, %.0f m/s, ap %.0f pe %.0f km", t, alt / 1000, R:get_airspeed(), G.ap(R) / 1000, G.pe(R) / 1000))
			nl = t + 20
		end
	end
	G.release(R)
	check("fairing", tFair ~= nil, "dropped")
	check("orbit", tOrbit ~= nil, string.format("in orbit: periapsis %.0f km, apoapsis %.0f km", G.pe(R) / 1000, G.ap(R) / 1000))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
