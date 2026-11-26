-- A vessel definition's actions, played back (Scenarios/Playback/VdefRecord.scn,
-- recorded by VesselDefRecordTest): the gear goes up at about 1 s, the nose
-- cone opens and the navigation lights come on at about 3 s, from the
-- recorded events (no keys pressed).

local failed = false
local function log(s) oapi.write_log("VesselDefPlaybackTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	local v = vessel.get_interface("REC")
	local t0 = oapi.get_simtime()
	check("playback", v:get_channel("anim:gear") == 1 and v:get_channel("anim:nosecone") == 0,
		"at the start: gear down, nose cone closed")
	proc.wait_simdt(0.5)
	check("before", v:get_channel("anim:gear") == 1, string.format("at %.2f s the gear is still down", oapi.get_simtime() - t0))
	proc.wait_simdt(1.5)
	local g = v:get_channel("anim:gear")
	check("gear", g < 1 and g > 0.7, string.format("at %.2f s the gear goes up (%.3f)", oapi.get_simtime() - t0, g))
	check("nose", v:get_channel("anim:nosecone") == 0 and v:get_channel("switch:nav") == 0, "the nose cone is still closed, the lights off")
	proc.wait_simdt(2)
	local n = v:get_channel("anim:nosecone")
	check("nose", n > 0, string.format("at %.2f s the nose cone opens (%.3f)", oapi.get_simtime() - t0, n))
	check("lights", v:get_channel("switch:nav") == 1, "the navigation lights are on")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
