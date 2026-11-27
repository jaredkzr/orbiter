-- [flightlog] The flight log's test pilot (Creator.FlightLog, Tests/Creator/FlightLogTest.cmake):
-- flies the stack test rocket (Tests/Stacks/StackRocket, copied as the test's own
-- class) in flights started from the hangar, pressing keys as a player would
-- (Space for the sequence; Numpad5, /, T and R once in orbit) and steering with
-- the ship's attitude and throttle commands (Script/Tests/StackGuide.lua). A
-- test's pilot, not a player feature: nothing flies the ship for the player.
--
-- What it does depends on FlightLogTest.phase (written by the test, in the
-- Orbiter folder):
--   ascent, first flight: notes the ship's state at the start
--     (FlightLogTest.start.lua), lights it and lifts off; the test's input script
--     presses Start over on the card;
--   ascent, again (after Start over): checks the state is the one noted, flies to
--     orbit pressing keys and writes their times (FlightLogTest.keys.json), opens
--     the flight menu (the input script goes back to the hangar);
--   resume (flown on from a restart point): checks the stage step and that it flies
--     on (a few seconds), opens the flight menu.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("FlightLogTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, n) local ok, x = pcall(function() return v:get_channel(n) end); return ok and x or nil end
local function readfile(fn) local f = io.open(fn, "r"); if not f then return nil end local s = f:read("*a"); f:close(); return s end
local function writefile(fn, s) local f = io.open(fn, "w"); f:write(s); f:close() end

local keys = {}   -- the keys pressed and the throttle set, with their simulation times
local function key(name, code)
	keys[#keys + 1] = string.format('{"key": "%s", "t": %.4f}', name, oapi.get_simtime())
	oapi.simulatebufferedkey(code)
	proc.wait_frames(1)
end
local function throttle(R, x)
	keys[#keys + 1] = string.format('{"throttle": %.4f, "t": %.4f}', x, oapi.get_simtime())
	R:set_thrustergrouplevel(THGROUP.MAIN, x)
end

local function state(R)
	local s = { step = ch(R, "stage:step"), v = {} }
	for _, n in ipairs({R:get_name(), R:get_name() .. "-s1", R:get_name() .. "-bl", R:get_name() .. "-br"}) do
		local v = G.V(n)
		if v then
			s.v[#s.v + 1] = string.format('{name="%s", mass=%.6f, fuel=%.6f, alt=%.4f}', n, v:get_mass(),
				v:get_propellantmass(v:get_propellanthandle(0)), v:get_altitude())
		end
	end
	return string.format("return { step = %d, v = { %s } }\n", s.step or -1, table.concat(s.v, ", "))
end

local function menu()
	proc.wait_frames(5)
	log("opening the flight menu")
	oapi.simulatebufferedkey(OAPI_KEY.ESCAPE)
end

local function firstFlight(R)
	writefile("FlightLogTest.start.lua", state(R))
	proc.wait_simdt(1)
	key("Space", OAPI_KEY.SPACE)
	throttle(R, 1)
	-- up and away until the input script presses Start over
	while true do
		proc.wait_frames(1)
		G.steer(R, 90)
	end
end

local function ascent(R)
	local S1, BL, BR = G.V(R:get_name() .. "-s1"), G.V(R:get_name() .. "-bl"), G.V(R:get_name() .. "-br")
	local thMain = R:get_thrusterhandle(0)
	proc.wait_simdt(1)
	key("Space", OAPI_KEY.SPACE)
	throttle(R, 1)
	local t0 = oapi.get_simtime()
	local tSep, tLit, tOrbit
	local nl = 0
	while oapi.get_simtime() - t0 < 1500 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		local alt = R:get_altitude(ALTMODE.GROUND)
		local elev = tLit and G.insert(R, 160e3, 180e3) or G.target(alt)
		if tSep and not tLit then G.release(R) else G.steer(R, elev) end
		if not tSep and ch(S1, "dock:left") == 0 and (ch(R, "stack:s1.tank:main") or 1) < 0.01 then
			throttle(R, 0.02)
			proc.wait_frames(2)
			key("Space", OAPI_KEY.SPACE)
			tSep = t
			log(string.format("stage 1 separated at %.1f s", t))
		end
		if tSep and not tLit and R:get_thrusterlevel(thMain) > 0 then
			throttle(R, 1)
			tLit = t
		end
		if tLit and G.pe(R) > 130e3 then
			throttle(R, 0)
			tOrbit = t
			break
		end
		if tLit and R:get_thrusterlevel(thMain) == 0 and R:get_propellantmass(R:get_propellanthandle(0)) < 1 then break end
		if t >= nl then
			log(string.format("t %.0f: alt %.1f km, %.0f m/s, ap %.0f pe %.0f km, step %s", t, alt / 1000, R:get_airspeed(),
				G.ap(R) / 1000, G.pe(R) / 1000, tostring(ch(R, "stage:step"))))
			nl = t + 30
		end
	end
	G.release(R)
	check("orbit", tOrbit ~= nil, string.format("in orbit at %.0f s: periapsis %.0f km, apoapsis %.0f km", tOrbit or -1, G.pe(R) / 1000, G.ap(R) / 1000))
	-- the pilot's keys in orbit: kill rotation, the RCS mode, time acceleration up and down
	proc.wait_simdt(3)
	key("Numpad5", OAPI_KEY.NUMPAD5)
	proc.wait_simdt(2)
	key("Divide", OAPI_KEY.DIVIDE)
	proc.wait_simdt(2)
	key("T", OAPI_KEY.T)
	proc.wait_simdt(20)
	key("R", OAPI_KEY.R)
	proc.wait_simdt(5)
	writefile("FlightLogTest.keys.json", "[\n  " .. table.concat(keys, ",\n  ") .. "\n]\n")
end

local function main()
	proc.wait_frames(2)
	local R = vessel.get_focusinterface()
	local phase = (readfile("FlightLogTest.phase") or "ascent"):gsub("%s", "")
	log("phase " .. phase .. ", ship " .. R:get_name())
	if phase == "resume" then
		local step = ch(R, "stage:step")
		check("resume", step ~= nil and step >= 3, string.format("flown on from a restart point after stage 1's separation (step %s)", tostring(step)))
		throttle(R, 1)
		local a0 = R:get_altitude()
		proc.wait_simdt(5)
		check("resume", R:get_altitude() > a0, string.format("flies on (%.1f km -> %.1f km)", a0 / 1000, R:get_altitude() / 1000))
		menu()
		return
	end
	local start = readfile("FlightLogTest.start.lua")
	if not start then
		firstFlight(R)
		return
	end
	-- after Start over: the same state as the first flight's start
	local s0 = loadstring(start)()
	local s1 = loadstring(state(R))()
	local same = s0.step == s1.step and #s0.v == #s1.v
	local worst = 0
	for i, a in ipairs(s0.v) do
		local b = s1.v[i]
		if not b or a.name ~= b.name then same = false
		else worst = math.max(worst, math.abs(a.mass - b.mass), math.abs(a.fuel - b.fuel), math.abs(a.alt - b.alt)) end
	end
	check("startover", same and worst < 1e-3, string.format("Start over: the same vessels, step, masses, fuel and heights (worst difference %.2g)", worst))
	ascent(R)
	menu()
end

local ok, err = xpcall(main, debug.traceback)
-- (the session ending under it - Start over - ends the script: not a failure)
if not ok and not tostring(err):find("thread terminated") then log("ERROR " .. tostring(err)); failed = true end
if failed then log("FAIL script (see above)") end
