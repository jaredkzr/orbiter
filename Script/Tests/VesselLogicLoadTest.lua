-- A vessel definition's logic state loaded (Scenarios/Tests/VlogicRoundtrip.scn,
-- saved by VesselLogicTest in the build tree): the STATE lines and the
-- script's own lines come back; the script carries on from them.

local failed = false
local function log(s) oapi.write_log("VesselLogicLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function saved_state(name, file)
	assert(oapi.savescenario(file, "VesselLogicLoadTest"), "scenario saved")
	local f = io.open("Scenarios/" .. file .. ".scn")
	local s = f:read("*a")
	f:close()
	local block = s:match("\n" .. name .. ":[^\n]*\n(.-\n)END\n") or ""
	local st, lg = {}, {}
	for id, v in block:gmatch("  STATE (%S+) ?([^\n]*)\n") do st[id] = v end
	for k, v in block:gmatch("  VLOG (%S+) (%S+)\n") do lg[k] = v end
	return st, lg, block, s
end

local function main()
	local f = io.open("Scenarios/Tests/VlogicRoundtrip.scn")
	local src = f:read("*a")
	f:close()
	local keys0, pre0 = src:match("\n  STATE keys (%d+)\n"), src:match("\n  STATE pre (%d+)\n")
	proc.wait_frames(2)
	local v = vessel.get_interface("VL1")
	local st, lg = saved_state("VL1", "Tests/VlogicCheck")
	check("STATE", st.keys == keys0 and st.ratio == "0.3" and lg.custom == "loaded",
		"keys " .. tostring(st.keys) .. " (saved " .. tostring(keys0) .. "), ratio, the script's own lines")
	check("STATE", tonumber(st.pre) > tonumber(pre0), "prestep carries on from the saved count (" .. pre0 .. " -> " .. tostring(st.pre) .. ")")
	-- (setclasscaps sets "classcaps", the VLOG line then gives the saved
	-- "classcaps,postcreation", and postcreation adds to it)
	check("loadstate", lg.phase == "classcaps,postcreation,postcreation", "setclasscaps, the scenario lines, then postcreation (" .. tostring(lg.phase) .. ")")
	check("channels", math.abs(v:get_animation(0) - 0.3) < 1e-9, "the door at the loaded ratio")
	local tank = v:get_propellanthandle(0)
	check("TANK", math.abs(v:get_propellantmass(tank) / v:get_propellantmaxmass(tank) - 0.5) < 1e-6, "the tank at half (TANK line, and the logic's channel)")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
