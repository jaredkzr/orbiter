-- DeltaGlider V M5 task 7 (Scenarios/Tests/DGVLoadRecordTest.scn): a load changed while the flight recorder runs.
-- RL on the SLF, doors open. 1 s: the satellite forward, the crate off, a hydrogen tank on; 2 s: two passengers; 3 s: the
-- satellite back again, a new crate; 4 s: a switch after it all. What is aboard at each second goes to DGVLoad.values.
local failed = false
local function log(s) oapi.write_log("DGVLoadRecordTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state = dofile("Script/Tests/DGVLoadState.lua")

local function main()
	local v = vessel.get_interface("RL")
	proc.wait_frames(3)
	local t0 = oapi.get_simtime()
	check("recorder", oapi.set_recorder(true, "DGVLoad"), "recording")
	local function at(t) proc.wait_simdt(t - (oapi.get_simtime() - t0)) end
	local f = io.open("DGVLoad.values", "w")
	local function note() local s = state(v); log(s); f:write(s, "\n") end
	at(0.5); note()
	at(1); check("load", v:do_action("payload:satellite 0 hydrogen_tank 2"), "changed")
	at(1.5); note()
	at(2); check("board", v:set_channel("dgv:passengers", 2), "two passengers")
	at(2.5); note()
	at(3); check("load again", v:do_action("payload:hydrogen_tank 0 satellite 2 crate_small 4"), "changed")
	at(3.5); note()
	at(4); v:set_channel("sys:ctrl:lt_flood", 1)
	at(5.8); note(); f:close()
	at(6)
	check("recorder", oapi.set_recorder(false), "stopped")
	f = io.open("Flights/DGVLoad/RL.atc")
	local s = f and f:read("*a") or ""
	if f then f:close() end
	log("RL.atc:\n" .. s)
	check("events", s:find("PAYLOAD satellite 0 1 hydrogen_tank 2 -1", 1, true) and s:find("PAYLOAD hydrogen_tank 0 2 satellite 2 0 crate_small 4 -1", 1, true) and s:find("CREW 3", 1, true), "loads and passengers recorded")
	local fn, n = "Scenarios/Playback/DGVLoad.scn"
	f = io.open(fn)
	local scn = f:read("*a"); f:close()
	scn, n = scn:gsub("Script Tests/DGVLoadRecordTest", "Script Tests/DGVLoadPlaybackTest", 1)
	f = io.open(fn, "w"); f:write(scn); f:close()
	check("playback", n == 1, "made the playback test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
