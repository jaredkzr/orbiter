-- Saving a scenario's bases (Scenarios/Tests/WorldBasesSaveTest.scn): saved as
-- Scenarios/Tests/WorldBasesRoundtrip.scn (in the build tree), which
-- Scenario.WorldBasesLoadTest runs (Script/Tests/WorldBasesLoadTest.lua); its
-- BEGIN_BASES block is kept in Script/Tests/WorldBasesRoundtrip_bases.txt. [basebuilder]

local failed = false
local function log(s) oapi.write_log("WorldBasesSaveTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local W = dofile("Script/Tests/WorldBasesChecks.lua")

local function main()
	proc.wait_frames(2)
	W.bases(check)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 2 do proc.wait_frames(1) end
	check("save", oapi.savescenario("Tests/WorldBasesRoundtrip", "Saved by WorldBasesSaveTest"), "scenario saved")
	-- (the saved scenario runs the load test's script)
	local fn = "Scenarios/Tests/WorldBasesRoundtrip.scn"
	local fi = io.open(fn)
	local s = fi:read("*a")
	fi:close()
	local n
	s, n = s:gsub("Script Tests/WorldBasesSaveTest", "Script Tests/WorldBasesLoadTest")
	local fo = io.open(fn, "w")
	fo:write(s)
	fo:close()
	local b = W.block(fn)
	check("save", n == 1 and W.count(b) == 4, "the save runs the load test and carries the 4 entries (" .. W.count(b) .. ")")
	local fb = io.open("Script/Tests/WorldBasesRoundtrip_bases.txt", "w")
	fb:write(b)
	fb:close()
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
