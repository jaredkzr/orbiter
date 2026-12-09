-- A scenario's bases applied (Scenarios/Tests/WorldBasesApplyTest.scn). [basebuilder]

local failed = false
local function log(s) oapi.write_log("WorldBasesApplyTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local W = dofile("Script/Tests/WorldBasesChecks.lua")

local function main()
	proc.wait_frames(2)
	local op = W.bases(check)
	W.landed(check, op)
	-- UnknownTargetsKept: the two entries not applied are written back
	check("save", oapi.savescenario("Tests/WorldBasesApply_out", "Saved by WorldBasesApplyTest"), "scenario saved")
	local b = W.block("Scenarios/Tests/WorldBasesApply_out.scn")
	check("DamagedKept", b:find("NAME Damaged\n  BOGUS line\nEND\nEND_BASES\n", 1, true) ~= nil,
		"the damaged entry is written back as it was")
	check("UnknownTargetsKept", W.count(b) == 7 and b:find("PLANET Vulcan", 1, true) ~= nil and b:find("NAME No Such Base", 1, true) ~= nil,
		"the save keeps all 7 entries (" .. W.count(b) .. "), the 2 not applied too")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
