-- DeltaGlider V M2 task 7 (Scenarios/Tests/DGVSaveTest.scn): the systems state saved; DGVLoadTest loads it.
-- SV in orbit, running: switches changed (lights off, bay power on, cabin set 291 K, rx2 off and on again so it is
-- starting), an hour at 100x so stores, battery and temperatures move, rx1's core forced to 480 K, the gear raised
-- and stopped mid-travel by saving while it moves, the radiator deploying; then saved (Scenarios/Tests/DGVRoundtrip.scn,
-- build tree) with every channel written to DGVRoundtrip.values for the load test.

local failed = false
local function log(s) oapi.write_log("DGVSaveTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C = dofile("Script/Tests/DGVChannels.lua")

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("SV")
	check("passengers", v:get_channel("dgv:passengers") == 3 and not v:set_channel("dgv:passengers", 1) and v:get_channel("dgv:passengers") == 3,
		"three aboard from the scenario; nobody leaves in flight")
	v:set_channel("sys:ctrl:lights", 0)
	v:set_channel("sys:ctrl:bay_power", 1)
	v:set_channel("sys:ctrl:rx1_mode", 3)
	v:set_channel("sys:ctrl:rx1_drums", 0.4)
	v:set_channel("sys:ctrl:lt_strobe", 0); v:set_channel("sys:ctrl:lt_area", 1)
	v:set_channel("sys:ctrl:cb_bay", 0); v:set_channel("sys:ctrl:park_brk", 1); v:set_channel("sys:ctrl:hov_set", 2.5)
	v:set_channel("sys:ctrl:cabin_temp_set", 291)
	local ship, room = vessel.get_interface("SM"), vessel.get_interface("SM-living_module")
	for _, id in ipairs({"Drawer1", "WcA", "BedR", "Read0", "Read3"}) do room:do_action("use:" .. id) end
	ship:do_action("use:SuitR")
	oapi.set_tacc(100)
	proc.wait_simdt(3600)
	oapi.set_tacc(1)
	v:set_channel("sys:ctrl:rx2", 0)
	proc.wait_simdt(1)
	v:set_channel("sys:ctrl:rx2", 1)
	v:set_channel("sys:node:rx1_core", 480)
	v:send_bufferedkey(OAPI_KEY.D)          -- radiator deploying (50 s)
	v:send_bufferedkey(OAPI_KEY.G)          -- gear going up (7 s)
	room:do_action("use:BedL")
	proc.wait_simdt(3)
	C.cabin(check, "before")
	local t = C.snapshot(v)
	check("state", t["sys:rx:rx2"] == 1 and t["dgv:gear"] > 0.3 and t["dgv:gear"] < 0.8 and t["dgv:radiator"] > 0 and t["dgv:radiator"] < 0.2
		and t["sys:ctrl:lights"] == 0 and t["sys:ctrl:bay_power"] == 1 and t["sys:store:o2"] < 60,
		string.format("rx2 starting %d, gear %.3f, radiator %.3f, O2 %.3f kg, battery %.4f, rx1 core %.1f K", t["sys:rx:rx2"], t["dgv:gear"],
			t["dgv:radiator"], t["sys:store:o2"], t["sys:bat:bat"], t["sys:node:rx1_core"]))
	check("save", oapi.savescenario("Tests/DGVRoundtrip", "Saved by DGVSaveTest"), "scenario saved")
	C.write("DGVRoundtrip.values", t)
	C.write_track("DGVRoundtrip.values")

	local fn = "Scenarios/Tests/DGVRoundtrip.scn"
	local f = io.open(fn)
	local s = f and f:read("*a") or ""
	if f then f:close() end
	local block = s:match("\nSV:DeltaGliderV\n(.-\n)END\n") or ""
	log("SV's lines:\n" .. block)
	check("lines", block:find("  SYS CTRL lights 0\n") and block:find("  SYS CTRL lt_area 1\n") and block:find("  SYS RX rx2 1 ") and block:find("  SYS STORE o2 ") and block:find("  GEAR 0%.") ~= nil,
		"SYS CTRL/RX/STORE and GEAR lines written")
	local n
	s, n = s:gsub("Script Tests/DGVSaveTest", "Script Tests/DGVLoadTest", 1)
	f = io.open(fn, "w"); f:write(s); f:close()
	check("load scenario", n == 1, "the load test's script set")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
