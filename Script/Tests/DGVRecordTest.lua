-- DeltaGlider V M2 task 7 (Scenarios/Tests/DGVRecordTest.scn): systems events recorded.
-- RV in orbit, cold and dark, flight recorder on (Flights/DGVRecord): 1 s quick start (Alt+Q), 2 s lights off,
-- 3 s bay power on and the radiator deploying (D), 4 s gear up (G); at 10 s every channel is written to
-- DGVRecord.values and the playback scenario (Scenarios/Playback/DGVRecord.scn) given DGVPlaybackTest's script.

local failed = false
local function log(s) oapi.write_log("DGVRecordTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C = dofile("Script/Tests/DGVChannels.lua")

local function main()
	local v = vessel.get_interface("RV")
	proc.wait_frames(2)
	local t0 = oapi.get_simtime()
	check("recorder", oapi.set_recorder(true, "DGVRecord"), "recording")
	local function at(t) proc.wait_simdt(t - (oapi.get_simtime() - t0)) end
	at(1); v:send_bufferedkey(OAPI_KEY.Q, {alt = true})
	at(2); v:set_channel("sys:ctrl:lights", 0)
	at(3); v:set_channel("sys:ctrl:bay_power", 1); v:set_channel("sys:ctrl:rx1_mode", 2); v:set_channel("sys:ctrl:lt_strobe", 0); v:set_channel("sys:ctrl:cb_bay", 0); v:send_bufferedkey(OAPI_KEY.D)
	at(4); v:send_bufferedkey(OAPI_KEY.G)
	at(10)
	local t = C.snapshot(v)
	C.write("DGVRecord.values", t)
	check("live", t["sys:rx:rx1"] == 2 and t["sys:ctrl:lights"] == 0 and t["sys:ctrl:bay_power"] == 1 and t["dgv:gear"] < 0.2 and t["dgv:radiator"] > 0.1,
		string.format("reactors %d/%d, lights %d, bay %d, gear %.3f, radiator %.3f", t["sys:rx:rx1"], t["sys:rx:rx2"], t["sys:ctrl:lights"],
			t["sys:ctrl:bay_power"], t["dgv:gear"], t["dgv:radiator"]))
	check("recorder", oapi.set_recorder(false), "stopped")

	local f = io.open("Flights/DGVRecord/RV.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	log("RV.atc:\n" .. s)
	check("events", s:find("SYS @preset:running") ~= nil and s:find("SYS lights 0") ~= nil and s:find("SYS bay_power 1") ~= nil
		and s:find("SYS rad_switch 1") ~= nil and s:find("GEAR CLOSE") ~= nil, "quick start, switches, radiator and gear recorded")

	local fn = "Scenarios/Playback/DGVRecord.scn"
	f = io.open(fn)
	check("playback", f ~= nil, fn .. " written")
	if not f then return end
	local scn = f:read("*a")
	f:close()
	local n
	scn, n = scn:gsub("Script Tests/DGVRecordTest", "Script Tests/DGVPlaybackTest", 1)
	f = io.open(fn, "w"); f:write(scn); f:close()
	check("playback", n == 1, "made the playback test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
