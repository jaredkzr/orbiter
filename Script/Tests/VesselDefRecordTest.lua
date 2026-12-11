-- A vessel definition's actions, recorded (Scenarios/Tests/VesselDefRecordTest.scn):
-- keys run actions, the flight recorder writes them as events.

local failed = false
local function log(s) oapi.write_log("VesselDefRecordTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function key(k, ...) oapi.simulatebufferedkey(k, ...); proc.wait_frames(2) end

local function main()
	local v = vessel.get_interface("REC")
	proc.wait_frames(2)
	check("recorder", oapi.set_recorder(true, "VdefRecord"), "recording")
	proc.wait_simdt(1)
	key(OAPI_KEY.G)                          -- gear up
	proc.wait_simdt(2)
	key(OAPI_KEY.K)                          -- nose cone open
	key(OAPI_KEY.N, OAPI_KEY.LCONTROL)       -- navigation lights
	proc.wait_simdt(3)
	local g, n = v:get_channel("anim:gear"), v:get_channel("anim:nosecone")
	check("live", g < 0.5 and n > 0 and v:get_channel("switch:nav") == 1, string.format("gear %.3f, nose cone %.3f, nav lights on", g, n))
	check("recorder", oapi.set_recorder(false), "stopped")

	local f = io.open("Flights/VdefRecord/REC.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	log("REC.atc:\n" .. s)
	check("events", s:find("GEAR gear 0\n") ~= nil, "GEAR gear 0 (the gear's new target)")
	check("events", s:find("NOSECONE nosecone 1\n") ~= nil, "NOSECONE nosecone 1")
	check("events", s:find("LIGHTS nav 1\n") ~= nil, "LIGHTS nav 1")

	-- the playback test's script in the playback scenario
	local fn = "Scenarios/Playback/VdefRecord.scn"
	f = io.open(fn)
	check("playback", f ~= nil, fn .. " written")
	if not f then return end
	local scn = f:read("*a")
	f:close()
	local n1
	scn, n1 = scn:gsub("Script Tests/VesselDefRecordTest", "Script Tests/VesselDefPlaybackTest", 1)
	f = io.open(fn, "w")
	f:write(scn)
	f:close()
	check("playback", n1 == 1, "made the playback test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
