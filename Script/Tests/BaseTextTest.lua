-- A base keeps its text; a planet removes a base (Scenarios/Tests/BaseTextTest.scn,
-- run with ORBITER_TEST_REMOVE_BASE=Moon/Brighton Beach). [basebuilder]

local failed = false
local function log(s) oapi.write_log("BaseTextTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end

-- the VOR lines of a stock base file
local function vors(path)
	local n = 0
	for line in io.lines(path) do
		if line:match("^%s*VOR%s") then n = n + 1 end
	end
	return n
end

local function main()
	proc.wait_frames(2)
	local moon = oapi.get_objhandle("Moon")

	-- StockTextKept: a stock base's source text is its file's
	local d = oapi.get_basebyname(moon, "Daedalus")
	local txt = d and oapi.get_basesourcetext(d) or ""
	check("StockTextKept", txt:sub(1, 9) == "BASE-V2.0" and txt:find("Name = Daedalus", 1, true) ~= nil,
		"Daedalus keeps its BASE-V2.0 text (" .. #txt .. " bytes)")

	-- RemoveBaseDropsNav: Brighton Beach is gone, and with it its VOR
	local bb = oapi.get_basebyname(moon, "Brighton Beach")
	check("RemoveBaseDropsNav", bb == nil, "Brighton Beach removed")
	local navBefore = tonumber(os.getenv("ORBITER_TEST_REMOVE_BASE_NAVS") or "") -- (set by the hook: the count before)
	local nav = oapi.get_planetnavcount(moon)
	local nvor = vors("Config/Moon/Base/Brighton.cfg")
	check("RemoveBaseDropsNav", navBefore ~= nil and nav == navBefore - nvor,
		string.format("the Moon's transmitters %s -> %d (Brighton Beach had %d VOR)", tostring(navBefore), nav, nvor))

	-- the ship elsewhere is unaffected
	local a1 = vessel.get_interface("A1")
	check("Landed", a1:get_flightstatus() % 2 == 1, "A1 still landed at Daedalus")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
