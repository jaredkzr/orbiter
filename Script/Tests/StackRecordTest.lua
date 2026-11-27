-- A staged ship's flight recorded (Scenarios/Tests/StackRecordTest.scn): the
-- stack lifts off and a petal is jettisoned while docked; the recording
-- holds the jettison as an event (JETTISON <part> <push>), for
-- StackPlaybackTest.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("StackRecordTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_simdt(6) -- (at rest on the pad)
	local R = G.V("R")
	check("recorder", oapi.set_recorder(true, "StackRecord"), "recording")
	proc.wait_simdt(1)
	R:set_thrustergrouplevel(THGROUP.MAIN, 1)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE)
	proc.wait_simdt(3)
	check("jettison", R:do_action("petal"), "a petal off, docked and climbing")
	proc.wait_simdt(2)
	local e = io.open("Script/Tests/StackRecord_expect.lua", "w")
	e:write(string.format("return { t = %.3f }\n", oapi.get_simtime()))
	e:close()
	check("recorder", oapi.set_recorder(false), "stopped")
	local f = io.open("Flights/StackRecord/R.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	check("events", s:find("JETTISON petal_l 2\n") ~= nil, "JETTISON petal_l 2 recorded")
	local fn = "Scenarios/Playback/StackRecord.scn"
	f = io.open(fn)
	check("playback", f ~= nil, fn .. " written")
	if not f then return end
	local scn = f:read("*a")
	f:close()
	local n1
	scn, n1 = scn:gsub("Script Tests/StackRecordTest", "Script Tests/StackPlaybackTest", 1)
	f = io.open(fn, "w")
	f:write(scn)
	f:close()
	check("playback", n1 == 1 and scn:find("STACK made") ~= nil, "the playback scenario (the stack in it, not made again)")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
