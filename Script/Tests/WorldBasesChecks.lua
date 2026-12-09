-- [basebuilder] What a scenario's bases must show once loaded (the apply,
-- save and load tests: Scenarios/Tests/WorldBases*.scn). check(name, cond, msg)
-- is the test's own.

local M = {}

-- the bases: Test Outpost new (1 pad), Brighton Beach edited (2 pads), Olympus removed
function M.bases(check)
	local moon, mars = oapi.get_objhandle("Moon"), oapi.get_objhandle("Mars")
	local op = oapi.get_basebyname(moon, "Test Outpost")
	check("NewBase", op ~= nil and oapi.get_basepadcount(op) == 1,
		"Test Outpost is on the Moon with 1 pad (" .. tostring(op and oapi.get_basepadcount(op)) .. ")")
	local bb = oapi.get_basebyname(moon, "Brighton Beach")
	check("Edited", bb ~= nil and oapi.get_basepadcount(bb) == 2,
		"Brighton Beach edited to 2 pads (" .. tostring(bb and oapi.get_basepadcount(bb)) .. ")")
	check("Removed", oapi.get_basebyname(mars, "Olympus") == nil, "Olympus removed from Mars")
	M.ground(check, op)
	return op
end

-- the ground the bases make: Aphrodite's deck (edited: 0.02 deg east of the
-- stock base) where the edit puts it and not where the stock base was;
-- Test Outpost's pad levelled
function M.ground(check, op)
	local venus, moon = oapi.get_objhandle("Venus"), oapi.get_objhandle("Moon")
	local DECK = 55000.0
	local enew = oapi.surface_elevation(venus, math.rad(105.02), math.rad(-5.00))
	local eold = oapi.surface_elevation(venus, math.rad(105.00), math.rad(-5.00))
	check("DeckMoved", math.abs(enew - DECK) < 0.01 and math.abs(eold) < 2000.0,
		string.format("Aphrodite's deck at the edited place (%.1f m), none at the stock one (%.1f m)", enew, eold))
	if not op then check("PadLevel", false, "no Test Outpost"); return end
	local R = oapi.get_size(moon)
	local plng, plat = oapi.get_basepadequpos(op, 0)
	local e0 = oapi.surface_elevation(moon, plng, plat)
	local worst = 0
	for _, d in ipairs({{15, 0}, {-15, 0}, {0, 15}, {0, -15}}) do
		local e = oapi.surface_elevation(moon, plng + d[1] / (R * math.cos(plat)), plat + d[2] / R)
		worst = math.max(worst, math.abs(e - e0))
	end
	check("PadLevel", worst < 0.05, string.format("Test Outpost's pad levelled: 15 m out the ground is within %.3f m of its centre's", worst))
end

-- A1 stays on Test Outpost's pad for 5 s
function M.landed(check, op)
	if not op then check("PadLanded", false, "no Test Outpost"); return end
	local moon = oapi.get_objhandle("Moon")
	local R = oapi.get_size(moon)
	local a1 = vessel.get_interface("A1")
	local plng, plat = oapi.get_basepadequpos(op, 0)
	local p0 = a1:get_equpos()
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 5 do proc.wait_frames(1) end
	local p = a1:get_equpos()
	local d = R * math.sqrt(((p.lng - plng) * math.cos(plat)) ^ 2 + (p.lat - plat) ^ 2)
	check("PadLanded", d < 2.0 and math.abs(p.rad - p0.rad) < 0.5 and a1:get_flightstatus() % 2 == 1,
		string.format("A1 %.2f m from the pad, radius moved %.3f m, landed %s", d, p.rad - p0.rad, tostring(a1:get_flightstatus() % 2 == 1)))
end

-- a saved scenario's BEGIN_BASES..END_BASES block ("" if none)
function M.block(path)
	local f = io.open(path, "r")
	if not f then return "" end
	local s = f:read("*a")
	f:close()
	return s:match("(BEGIN_BASES\n.-END_BASES\n)") or ""
end

-- its entries (NEW, EDIT, REMOVE lines)
function M.count(block)
	local n = 0
	for line in block:gmatch("[^\n]+") do
		if line == "NEW" or line == "EDIT" or line == "REMOVE" then n = n + 1 end
	end
	return n
end

return M
