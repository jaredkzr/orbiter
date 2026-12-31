-- The DeltaGlider V's warp drive recorded (Scenarios/Tests/DGVRingRecordTest.scn): RW, unfolded and charged.
-- 1 s field up, 6 s field down, 8 s fold (the ring waits for the field), 16 s stop, 18 s unfold; once a second how it
-- stands goes to DGVRing.record.
local failed = false
local function log(s) oapi.write_log("DGVRingRecordTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state = dofile("Script/Tests/DGVRingState.lua")

local function main()
	local v = vessel.get_interface("RW")
	proc.wait_frames(2)
	local t0 = oapi.get_simtime()
	check("recorder", oapi.set_recorder(true, "DGVRing"), "recording")
	local f, least, most = io.open("DGVRing.record", "w"), 1, 0
	local orders = {[1] = "toggle:wd_field", [6] = "toggle:wd_field", [8] = "toggle:wd_unfold", [16] = "toggle:wd_unfold", [18] = "toggle:wd_unfold"}
	for t = 0, 24 do
		proc.wait_simdt(t + 0.5 - (oapi.get_simtime() - t0))
		local s = state(v)
		least, most = math.min(least, s[2]), math.max(most, s[3])
		f:write(string.format("%d %.6f %.6f %.6f\n", s[1], s[2], s[3], s[4]))
		if orders[t + 1] then
			proc.wait_simdt(t + 1 - (oapi.get_simtime() - t0))
			check("order", v:do_action(orders[t + 1]), string.format("%d s: %s", t + 1, orders[t + 1]))
		end
	end
	f:close()
	check("live", least < 0.95 and least > 0.8 and most > 0.2, string.format("the ring folded to %.3f, the field came to %.3f", least, most))
	proc.wait_simdt(26 - (oapi.get_simtime() - t0))
	check("recorder", oapi.set_recorder(false), "stopped")
	f = io.open("Flights/DGVRing/RW.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	log("RW.atc:\n" .. s)
	check("events", s:find("SYS wd_field 1") and s:find("SYS wd_field 0") and s:find("SYS wd_unfold 0") and s:find("SYS wd_hold 1") and s:find("SYS wd_unfold 1"), "the pilot's orders recorded")
	local fn, n = "Scenarios/Playback/DGVRing.scn"
	f = io.open(fn)
	local scn = f:read("*a"); f:close()
	scn, n = scn:gsub("Script Tests/DGVRingRecordTest", "Script Tests/DGVRingPlaybackTest", 1)
	f = io.open(fn, "w"); f:write(scn); f:close()
	check("playback", n == 1, "made the playback test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
