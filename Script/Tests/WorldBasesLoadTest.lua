-- Loading saved bases (Scenarios/Tests/WorldBasesRoundtrip.scn, written by
-- Scenario.WorldBasesSaveTest): the same bases, A1 still on its pad, and a
-- second save writes the same BEGIN_BASES block. [basebuilder]

local failed = false
local function log(s) oapi.write_log("WorldBasesLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local W = dofile("Script/Tests/WorldBasesChecks.lua")

local function main()
	proc.wait_frames(2)
	local op = W.bases(check)
	W.landed(check, op)
	check("save", oapi.savescenario("Tests/WorldBasesRoundtrip2", "Saved by WorldBasesLoadTest"), "scenario saved again")
	local f = io.open("Script/Tests/WorldBasesRoundtrip_bases.txt")
	local first = f and f:read("*a") or ""
	if f then f:close() end
	local second = W.block("Scenarios/Tests/WorldBasesRoundtrip2.scn")
	check("ResaveIdentical", #first > 0 and first == second,
		string.format("the second save's BEGIN_BASES is the first's (%d / %d bytes)", #first, #second))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
