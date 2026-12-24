-- DeltaGlider V M2 task 7: plays back Flights/DGVRecord (Scenarios/Playback/DGVRecord.scn, recorded by DGVRecordTest):
-- cold and dark at the start; at 10 s (no keys pressed) every channel as DGVRecordTest wrote it in DGVRecord.values.

local failed = false
local function log(s) oapi.write_log("DGVPlaybackTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C = dofile("Script/Tests/DGVChannels.lua")

local function main()
	local v = vessel.get_interface("RV")
	local t0 = oapi.get_simtime()
	local want = C.read("DGVRecord.values")
	check("values", want ~= nil, "DGVRecord.values read")
	if not want then return end
	proc.wait_frames(1)
	check("start", v:get_channel("sys:rx:rx1") == 0 and v:get_channel("sys:bus:ess") == 0, "cold and dark at the start")
	proc.wait_simdt(10 - (oapi.get_simtime() - t0))
	local bad = C.compare(v, want, log)
	check("channels", bad == 0, string.format("at %.2f s %d of %d channels as recorded", oapi.get_simtime() - t0, #C.list - bad, #C.list))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
