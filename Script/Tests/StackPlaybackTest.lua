-- A staged ship's recording played back (Scenarios/Playback/StackRecord.scn,
-- written by StackRecordTest): the recorded jettison happens again - the
-- petal leaves as a debris body - and the stack is not staged by itself.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("StackPlaybackTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function pieces(src)
	local n = 0
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		if d.source == src then n = n + 1 end
	end
	return n
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local function main()
	local e = dofile("Script/Tests/StackRecord_expect.lua")
	proc.wait_frames(2)
	local R = G.V("R")
	check("start", R ~= nil and lost(R) == 0 and pieces("R") == 0, "the petals on at the start")
	while oapi.get_simtime() < e.t - 0.5 do proc.wait_frames(1) end
	check("jettison", lost(R) == 1 and pieces("R") == 1, string.format("played back: one petal off, a debris body (%d lost, %d pieces)", lost(R), pieces("R")))
	check("stack", R:get_channel("dock:aft") == 1, "the stack still docked")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
