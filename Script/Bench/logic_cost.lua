-- The per-vessel cost of vessel definitions' logic scripts
-- (Tests/Bench/LogicCost.scn). Writes two definitions into the build tree's
-- Vessels/ (copies of ShuttlePBDef with a logic block), then for each kind
-- and 1, 10, 100 vessels: the time to make them, the frame time, resident
-- memory and threads. Results in the log ("LogicCost:") and appended to
-- Testing/logic-cost.txt. LOGIC_COST=<class>:<n> measures one case (one
-- process per case gives cleaner memory numbers: Tests/Bench/logic_cost.sh).

local function log(s) oapi.write_log("LogicCost: " .. s) end
local out = {}
local function rec(s) log(s); out[#out + 1] = s end

local function status()
	local f = io.open("/proc/self/status")
	local s = f:read("*a")
	f:close()
	return tonumber(s:match("VmRSS:%s+(%d+)")), tonumber(s:match("Threads:%s+(%d+)"))
end

-- the definitions: ShuttlePBDef plus a logic block
local f = io.open("Vessels/ShuttlePBDef/vessel.def")
local base = f:read("*a")
f:close()
local function make(cls, logic, script, states)
	os.execute("mkdir -p Vessels/" .. cls)
	local d = base:gsub('"class": "ShuttlePBDef"', '"class": "' .. cls .. '"')
	d = d:gsub("\n}%s*$", ',\n  "states": ' .. states .. ',\n  "logic": ' .. logic .. "\n}\n")
	local o = io.open("Vessels/" .. cls .. "/vessel.def", "w")
	o:write(d)
	o:close()
	o = io.open("Vessels/" .. cls .. "/logic.lua", "w")
	o:write(script)
	o:close()
end
make("VlogicBench", '{"script": "logic.lua", "hooks": ["prestep", "poststep"]}', [[
function prestep(simt, simdt, mjd)
	state.t = simt
	local alt = channel("alt")
	if alt < 0 then vi:set_thrustergrouplevel(ids.groups.main, 0) end
end
function poststep(simt, simdt, mjd)
	state.n = state.n + 1
end
]], '[{"id": "n", "type": "int"}, {"id": "t"}]')
make("VlogicBenchIdle", '{"script": "logic.lua"}', "-- no hooks\n", '[{"id": "n", "type": "int"}]')

local anchor = vessel.get_interface("ANCHOR")
local FRAMES = 300

local function frame_time()
	proc.wait_frames(20)
	local t0 = oapi.get_systime()
	proc.wait_frames(FRAMES)
	return (oapi.get_systime() - t0) / FRAMES * 1000
end

local function run(cls, n)
	collectgarbage("collect")
	proc.wait_frames(10)
	local rss0, thr0 = status()
	local st = anchor:get_status(1)
	local t0 = os.clock() -- (CPU time: the Orbiter thread waits while this script runs)
	local h = {}
	for i = 1, n do
		local s = anchor:get_status(1)
		s.rpos = vec.add(st.rpos, {x = 0, y = 200 * i, z = 0})
		h[i] = oapi.create_vessel(string.format("B%s%d", cls, i), cls, s)
	end
	local tmake = (os.clock() - t0) * 1000
	local ft = frame_time()
	local rss1, thr1 = status()
	t0 = oapi.get_systime()
	for i = 1, n do oapi.del_vessel(h[i]) end
	proc.wait_frames(1) -- (deleted in the next frame)
	local tdel = (oapi.get_systime() - t0) * 1000
	return {make = tmake / n, ft = ft, rss = (rss1 - rss0) / n, thr = thr1 - thr0, del = tdel / n}
end

local function main()
	proc.wait_frames(10)
	local ft0 = frame_time()
	local rss0, thr0 = status()
	rec(string.format("baseline (one ShuttlePBDef): frame %.3f ms, RSS %d MB, %d threads", ft0, math.floor(rss0 / 1024), thr0))
	local only = os.getenv("LOGIC_COST")
	local kinds, counts = {"ShuttlePBDef", "VlogicBenchIdle", "VlogicBench", "ScriptPB"}, {1, 10, 100}
	if only then
		local c, n = only:match("^(.-):(%d+)$")
		kinds, counts = {c}, {tonumber(n)}
	end
	for _, cls in ipairs(kinds) do
		for _, n in ipairs(counts) do
			local r = run(cls, n)
			rec(string.format("%-16s n=%3d: frame %.3f ms (+%.4f ms per vessel), make %.2f ms, delete %.2f ms, RSS +%d KB, threads %+d per vessel",
				cls, n, r.ft, (r.ft - ft0) / n, r.make, r.del, math.floor(r.rss + 0.5), math.floor(r.thr / n + 0.5)))
		end
	end
	local o = io.open("Testing/logic-cost.txt", "a")
	o:write(table.concat(out, "\n") .. "\n")
	o:close()
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)) end
oapi.exit(ok and 0 or 1)
