-- The Lua HST sample against its port to a vessel definition and logic
-- script (Scenarios/Tests/VesselLogicHSTTest.scn): the same scripted keys go
-- to both; their animations must move alike, frame by frame.

local failed = false
local function log(s) oapi.write_log("VesselLogicHSTTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local lua, def = vessel.get_interface("LUA"), vessel.get_interface("DEF")
	check("class", lua:get_classname() == "HST.lua" and def:get_classname() == "HSTDef", "the sample and its port")

	-- what clbk_setclasscaps built, and the definition builds
	local function near(a, b, tol) return math.abs(a - b) <= tol end
	check("static", near(lua:get_emptymass(), def:get_emptymass(), 1e-9) and near(lua:get_size(), def:get_size(), 1e-12),
		string.format("mass %.1f / %.1f kg, size %.2f / %.2f m", lua:get_emptymass(), def:get_emptymass(), lua:get_size(), def:get_size()))
	local p1, p2 = lua:get_pmi(), def:get_pmi()
	log(string.format("inertia %.4f %.4f %.4f / %.4f %.4f %.4f", p1.x, p1.y, p1.z, p2.x, p2.y, p2.z))
	check("static", vec.length(vec.sub(p1, p2)) < 1e-9 * vec.length(p1), "the same inertia")
	check("static", lua:get_meshcount() == def:get_meshcount() and lua:get_thrustercount() == def:get_thrustercount(), "the same meshes and thrusters")

	-- the scripted keys: {time [s], key, ctrl}
	local K = OAPI_KEY
	local events = {
		{1, K.KEY1, true},   -- antenna: opening
		{2, K.KEY3, true},   -- arrays (folded at 0.4): opening
		{5, K.KEY2, true},   -- hatch: opening
		{20, K.KEY1, true},  -- antenna: closing again, half way
		{25, K.KEY2, false}, -- no Ctrl: not a command
		{40, K.KEY3, true},  -- arrays: closing
		{52, K.KEY1, true},  -- antenna: opening again
	}
	local t0 = oapi.get_simtime()
	local nextev, frames, maxdiff, consumed = 1, 0, 0, true
	local seen = {0, 0, 0}
	while oapi.get_simtime() - t0 < 60 do
		local t = oapi.get_simtime() - t0
		while events[nextev] and t >= events[nextev][1] do
			local e = events[nextev]
			local mods = e[3] and {ctrl = true} or nil
			local r1, r2 = lua:send_bufferedkey(e[2], mods), def:send_bufferedkey(e[2], mods)
			if r1 ~= r2 or (r1 == 1) ~= e[3] then
				consumed = false
				log(string.format("key %d (ctrl %s): sample %d, port %d", e[2], tostring(e[3]), r1, r2))
			end
			nextev = nextev + 1
		end
		proc.wait_frames(1)
		frames = frames + 1
		for a = 0, 2 do
			local s1, s2 = lua:get_animation(a), def:get_animation(a)
			maxdiff = math.max(maxdiff, math.abs(s1 - s2))
			seen[a + 1] = math.max(seen[a + 1], s1)
		end
	end
	check("keys", consumed, "both take Ctrl+1..3 and leave a key without Ctrl")
	check("animations", maxdiff == 0, string.format("%d frames: antenna, hatch and arrays alike (largest difference %g)", frames, maxdiff))
	check("animations", seen[1] > 0.3 and seen[2] > 0.9 and seen[3] == 1, string.format("they moved (antenna to %.3f, hatch to %.3f, arrays to %.3f)", seen[1], seen[2], seen[3]))
	log(string.format("at the end: antenna %.4f, hatch %.4f, arrays %.4f", def:get_animation(0), def:get_animation(1), def:get_animation(2)))

	-- saved: the sample's ANT/HATCH/FOLD lines, the port's STATE lines
	assert(oapi.savescenario("Tests/VlogicHSTCheck", "VesselLogicHSTTest"))
	local f = io.open("Scenarios/Tests/VlogicHSTCheck.scn")
	local s = f:read("*a")
	f:close()
	local bl = s:match("\nLUA:HST%.lua\n(.-\n)END\n") or ""
	local bd = s:match("\nDEF:HSTDef\n(.-\n)END\n") or ""
	log("the port's lines:\n" .. bd)
	local same = true
	for _, p in ipairs({{"ANT", "ant"}, {"HATCH", "hatch"}, {"FOLD", "array"}}) do
		local st, pr = bl:match("  " .. p[1] .. " (%d) (%S+)\n")
		local st2 = bd:match("  STATE " .. p[2] .. "_status (%S+)\n")
		local pr2 = bd:match("  STATE " .. p[2] .. "_proc (%S+)\n")
		if not (st and st2 and tonumber(st) == tonumber(st2) and math.abs(tonumber(pr) - tonumber(pr2)) < 1e-12) then
			same = false
			log(string.format("%s: sample %s %s, port %s %s", p[1], tostring(st), tostring(pr), tostring(st2), tostring(pr2)))
		end
	end
	check("save", same and not bd:find("\n  ANT "), "the port saves the same status and positions as STATE lines")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
