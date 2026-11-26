-- A vessel definition's logic script (Scenarios/Tests/VesselLogicTest.scn):
-- hooks, state, channels, ids, a Lua airfoil, the sandbox and its limits.
-- The logic (Tests/VesselLogic/VlogicTest/logic.lua) records what it sees
-- in its declared state; this script reads it from saved scenarios.
-- With ORBITER_LOGIC_ACCESS=full (Scenario.VesselLogicFullTest) the logic
-- has full access and no limits.

local failed = false
local function log(s) oapi.write_log("VesselLogicTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local full = os.getenv("ORBITER_LOGIC_ACCESS") == "full"
local nosave = os.getenv("VLOGIC_NO_SAVE") == "1"

-- the STATE lines (and the other lines) of a vessel in a saved scenario
local function saved_state(name, file)
	assert(oapi.savescenario(file, "VesselLogicTest"), "scenario saved")
	local f = io.open("Scenarios/" .. file .. ".scn")
	local s = f:read("*a")
	f:close()
	local block = s:match("\n" .. name .. ":[^\n]*\n(.-\n)END\n") or ""
	local st = {}
	for id, v in block:gmatch("  STATE (%S+) ?([^\n]*)\n") do st[id] = v end
	return st, block, s
end

local function main()
	proc.wait_frames(5)
	local v = vessel.get_interface("VL1")

	-- ---- made from the definition, its logic loaded
	local st, block = saved_state("VL1", "Tests/VlogicCheck")
	log("VL1's lines:\n" .. block)
	check("hooks", st.phase == "classcaps,postcreation", "setclasscaps, then postcreation (" .. tostring(st.phase) .. ")")
	check("sandbox", st.sandbox == (full and "full-ok" or "restricted-ok"), "the environment as expected: " .. tostring(st.sandbox))
	check("ids", st.ids == "ok", "ids of thrusters, tanks, groups, docks, airfoils, anims, meshes, lights, beacons")
	check("steps", tonumber(st.pre) >= 5 and tonumber(st.post) >= 4, "prestep " .. tostring(st.pre) .. ", poststep " .. tostring(st.post))
	check("STATE", st.ratio == "0.29999999999999999", "STATE ratio 0.3 read (" .. tostring(st.ratio) .. ")")
	check("STATE", st.keys == "0", "a STATE line with a bad value keeps the default (keys " .. tostring(st.keys) .. ")")
	check("STATE", st.nosuch == nil and st.scratch == nil, "unknown ids are not the logic's; saved = false is not written")
	check("STATE", st.armed == "0" and st.phase ~= nil and st.custom == "loaded", "bool as 0/1; the script's own line read by loadstate")
	check("savestate", block:find("\n  VLOGIC the script's own line\n") ~= nil, "the script's own line written by savestate")
	check("channels", st.channels == "tank,anim,state,flight,unknown,readonly", "channel(): " .. tostring(st.channels))
	local tank = v:get_propellanthandle(0)
	check("channels", math.abs(v:get_propellantmass(tank) / v:get_propellantmaxmass(tank) - 0.5) < 1e-9, "the tank set to half by channel()")
	check("channels", math.abs(v:get_animation(0) - 0.3) < 1e-9, string.format("the door animation at the STATE ratio (%.3f)", v:get_animation(0)))

	-- ---- the Lua airfoil
	local af = v:get_airfoil(0)
	check("airfoil", v:get_airfoil_count() == 1 and af ~= nil, "the Lua airfoil made")
	local cl, cm, cd = v:eval_airfoil(af, 0.1, 0.5)
	check("airfoil", math.abs(cl - 0.02 * math.pi) < 1e-12 and math.abs(cm + 0.001) < 1e-12 and math.abs(cd - 0.03) < 1e-12,
		string.format("the script's coefficients: cl %.6f cm %.6f cd %.6f", cl, cm, cd))
	local tbl = v:sample_airfoil(af)
	check("airfoil", tbl ~= nil and #tbl.aoaDeg > 10, "sampled (" .. (tbl and #tbl.aoaDeg or 0) .. " knots)")

	-- ---- keys, nav modes, errors, limits
	check("keys", v:send_bufferedkey(OAPI_KEY.K) == 1 and v:send_bufferedkey(OAPI_KEY.K) == 1, "consumebufferedkey takes K")
	check("keys", v:send_bufferedkey(OAPI_KEY.J) == 0, "and not J")
	v:set_navmode(NAVMODE.KILLROT)
	v:send_bufferedkey(OAPI_KEY.E) -- (the next poststep raises an error)
	proc.wait_frames(3)
	v:send_bufferedkey(OAPI_KEY.L)
	local t0 = os.clock()
	v:send_bufferedkey(OAPI_KEY.M) -- (an endless loop, stopped by the limit)
	local dt = os.clock() - t0
	v:send_bufferedkey(OAPI_KEY.B) -- (the user group "boost" at 0.2)
	local th = v:get_thrusterlevel(v:get_thrusterhandle(0))
	check("channels", math.abs(th - 0.2) < 1e-9, string.format("group:boost sets the main thruster to %.2f", th))
	v:set_thrustergrouplevel(v:get_thrustergrouphandlebyindex(0), 0)
	local post0 = 0
	st = saved_state("VL1", "Tests/VlogicCheck")
	post0 = tonumber(st.post)
	proc.wait_frames(3)
	st = saved_state("VL1", "Tests/VlogicCheck")
	check("keys", st.keys == "2", "keys counted: " .. tostring(st.keys))
	check("navprocess", tonumber(st.navseen) ~= 0, "navprocess saw the kill-rotation mode (" .. tostring(st.navseen) .. ")")
	check("errors", st.armed == "0" and tonumber(st.post) > post0, "after an error in poststep the hook still runs (" .. post0 .. " -> " .. tostring(st.post) .. ")")
	if full then
		check("limits", st.limits == "none", "full access: no limits")
	else
		check("limits", st.limits == "steps,memory", "the instruction and memory limits stop a call: " .. tostring(st.limits))
		check("limits", dt < 5, string.format("an endless loop in a hook is stopped (%.2f s)", dt))
	end
	log("HUD drawn " .. tostring(st.hud) .. " times (focus vessel in the cockpit view)")

	-- ---- a second one: its own interpreter and state; deleted
	local s2 = v:get_status(1)
	s2.rpos = vec.add(s2.rpos, {x = 0, y = 3000, z = 0})
	local h2 = oapi.create_vessel("VL2", "VlogicTest", s2)
	check("VL2", h2 ~= nil, "a second vessel made at run time")
	proc.wait_frames(3)
	local st2 = saved_state("VL2", "Tests/VlogicCheck")
	check("VL2", st2.ratio == "0.5" and st2.keys == "0" and tonumber(st2.pre) >= 3 and tonumber(st2.pre) < tonumber(saved_state("VL1", "Tests/VlogicCheck").pre),
		"its own state (ratio default 0.5, keys 0, prestep " .. tostring(st2.pre) .. ")")
	oapi.del_vessel(h2)
	proc.wait_frames(3)
	check("VL2", oapi.get_objhandle("VL2") == nil, "deleted (its destroy hook ran, its interpreter closed)")

	-- ---- the scenario the load test runs
	if not nosave then
		v:send_bufferedkey(OAPI_KEY.K)
		local _, s
		st, _, s = saved_state("VL1", "Tests/VlogicRoundtrip")
		local n
		s, n = s:gsub("Script Tests/VesselLogicTest", "Script Tests/VesselLogicLoadTest")
		local f = io.open("Scenarios/Tests/VlogicRoundtrip.scn", "w")
		f:write(s)
		f:close()
		check("save", n == 1 and st.keys == "3", "made the load test's scenario (keys 3)")
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
