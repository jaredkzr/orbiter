-- DeltaGlider V M5 task 8: plays back Flights/DGVSetDown (recorded by DGVSetDownTest); at every time noted there the same
-- payloads in the same places, and the switch thrown after the loads (the playback has not ended before).
local failed = false
local function log(s) oapi.write_log("DGVSetDownPlaybackTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state, same = dofile("Script/Tests/DGVSetDownState.lua")

local function main()
	local v = vessel.get_interface("SD")
	local t0 = oapi.get_simtime()
	local want = {}
	for l in io.lines("DGVSetDown.values") do want[#want + 1] = l end
	for i, t in ipairs({0.5, 1.5, 2.5, 3.5, 5.8}) do
		proc.wait_simdt(t - (oapi.get_simtime() - t0))
		local s = state(v)
		check(string.format("at %.1f s", t), same(s, want[i]), s .. (same(s, want[i]) and "" or "; recorded: " .. tostring(want[i])))
	end
	check("later switch", v:get_channel("sys:ctrl:lt_flood") == 1, "played")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
