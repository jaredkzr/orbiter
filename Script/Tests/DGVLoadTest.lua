-- DeltaGlider V M2 task 7: loads Scenarios/Tests/DGVRoundtrip.scn (saved by DGVSaveTest in the build tree) and
-- compares every channel with DGVRoundtrip.values: one frame in, everything as saved (temperatures within 0.05 K,
-- doors within two frames' travel); rx2 still starting with its start time kept; the gear and radiator carry on moving.

local failed = false
local function log(s) oapi.write_log("DGVLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C = dofile("Script/Tests/DGVChannels.lua")

local function main()
	local v = vessel.get_interface("SV")
	local want = C.read("DGVRoundtrip.values")
	check("values", want ~= nil, "DGVRoundtrip.values read")
	if not want then return end
	proc.wait_frames(1)
	local bad = C.compare(v, want, log)
	check("channels", bad == 0, string.format("%d of %d channels as saved", #C.list - bad, #C.list))
	C.cabin(check, "loaded")
	proc.wait_simdt(8)
	check("bed", vessel.get_interface("SM-living_module"):get_channel("at:BedL") == 1, "SM's left bed went on down")
	check("moving", v:get_channel("dgv:gear") == 0 and v:get_channel("dgv:radiator") > want["dgv:radiator"] + 0.1,
		string.format("gear up (%.2f), radiator still deploying (%.3f)", v:get_channel("dgv:gear"), v:get_channel("dgv:radiator")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
