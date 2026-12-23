-- Loads Scenarios/Tests/DGVSetDownRoundtrip.scn (saved by DGVSetDownTest): the crate still stands where it was; it is taken
-- up; full or shut the bay takes nothing; nor from far away.
local failed = false
local function log(s) oapi.write_log("DGVSetDownLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state, same = dofile("Script/Tests/DGVSetDownState.lua")
local function main()
	proc.wait_frames(3)
	local v = vessel.get_interface("SD")
	local want
	for l in io.lines("DGVSetDown.values") do want = l end
	local s = state(v)
	check("as saved", same(s, want), s .. (same(s, want) and "" or "; saved: " .. want))
	v:set_channel("dgv:bay", 0); proc.wait_simdt(20)
	check("shut", not v:do_action("take_up:SD-crate_small-2"), "nothing through shut doors")
	v:set_channel("dgv:bay", 1); proc.wait_simdt(60)
	check("taken up", v:do_action("take_up:SD-crate_small-2") and v:get_channel("dgv:payloads") == 4, string.format("%d aboard, bay door at %.2f", v:get_channel("dgv:payloads"), v:get_channel("dgv:bay")))
	check("gone from the ground", v:get_channel("dgv:nearby") == 0, "none nearby")
	-- all three off it: each its own place
	for k = 4, 2, -1 do check("down " .. k, v:do_action("set_down:" .. k), "set down") end
	proc.wait_simdt(1)
	check("three on the ground", v:get_channel("dgv:nearby") == 3 and v:get_channel("dgv:payloads") == 1, state(v))
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
