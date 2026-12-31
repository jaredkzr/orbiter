-- Plays back Flights/DGVRing (Scenarios/Playback/DGVRing.scn, recorded by DGVRingRecordTest): no orders given, the ring,
-- its field and its charge are once a second as they were recorded.
local failed = false
local function log(s) oapi.write_log("DGVRingPlaybackTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state = dofile("Script/Tests/DGVRingState.lua")

local function main()
	local v = vessel.get_interface("RW")
	local t0 = oapi.get_simtime()
	local f = io.open("DGVRing.record")
	local worst, bad = 0, 0
	for t = 0, 24 do
		proc.wait_simdt(t + 0.5 - (oapi.get_simtime() - t0))
		local s, w = state(v), {f:read("*n", "*n", "*n", "*n")}
		for i = 2, 4 do worst = math.max(worst, math.abs(s[i] - w[i])) end
		if s[1] ~= w[1] then bad = bad + 1; log(string.format("at %d s: state %d, was %d", t, s[1], w[1])) end
	end
	f:close()
	check("states", bad == 0, string.format("%d of 25 other than recorded", bad))
	check("values", worst < 0.004, string.format("ring, field and charge within %.4f", worst))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
