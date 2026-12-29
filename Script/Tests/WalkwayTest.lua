-- [basebuilder] M9: aerostat walkways (basetext::MakeWalkway, the strip decks of
-- ElevationManager::AddStrip). Over Jupiter, a floating base's two aerostats
-- 320 m apart are joined: the walkway's 6 m strip is ground from deck to deck
-- (a ship dropped on its middle stays there), not beside it. Too far apart:
-- refused. An aerostat removed: its walkway goes, and its strip.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("WalkwayTest")

T.run(function()
	proc.wait_frames(10)
	local J = oapi.get_objhandle("Jupiter")
	local lng, lat = 0.2, 0.1
	local ok, err = oapi.base_create(J, "Walk Test", lng, lat, 1000)
	T.check("create", ok, tostring(err))
	B.settle()
	local ia, aerr = oapi.base_add_mesh(J, "Walk Test", "BaseKit\\space_aerostat", 0, 320, 0)
	B.settle()
	local iw, werr = oapi.base_add_walkway(J, "Walk Test", 0, ia or -1)
	B.settle()
	local n = #(oapi.base_objects(J, "Walk Test") or {})
	T.check("walkway", iw ~= nil and n == 11, string.format("%s %s: %d objects", tostring(aerr), tostring(werr), n))

	local function e(x, z) return (oapi.surface_elevation(J, F.offset(J, lng, lat, x, z))) end
	local mid, edge, side = e(0, 160), e(2.5, 160), e(5, 160)
	T.check("mid_deck", math.abs(mid - 1000) < 0.5, string.format("%.1f m at the middle", mid))
	T.check("edge_on", math.abs(edge - 1000) < 0.5, string.format("%.1f m 2.5 m off its line", edge))
	T.check("side_none", side < 500, string.format("%.1f m 5 m off its line", side))

	-- (a small one: a DeltaGlider on its gear, 7 m wide, does not fit on the 5 m strip)
	-- a ship dropped 0.3 m onto its middle: carried (no strip: 20 m down in 1.5 s)
	oapi.base_add_pad(J, "Walk Test", "small", 0, -30, 0)
	B.settle()
	local h, lerr = oapi.launch_pad(J, "Walk Test", 1, "ShuttlePB", "WJ-1")
	T.check("launch", h ~= nil, tostring(lerr))
	if h then
		local v = vessel.get_interface(h)
		F.lift(v, J, 0.3, 0, 190)
		F.wait_s(1.5)
		local a = F.meanalt(v, J)
		T.check("ship_mid", a > 999.5 and a < 1006, string.format("WJ-1 %.2f m over the mean radius (strip 1000)", a))
		-- (its aerostat, or the walkway, not removed from under it)
		F.wait_s(3)
		local okx, xerr = oapi.base_remove_object(J, "Walk Test", ia or -1)
		B.settle()
		T.check("ship_keeps_walkway", not okx and tostring(xerr):find("a ship is on that walkway") ~= nil and #(oapi.base_objects(J, "Walk Test") or {}) == 12,
			string.format("%s (status %d)", tostring(xerr), v:get_flightstatus()))
		local okw, werr2 = oapi.base_remove_object(J, "Walk Test", 3)
		B.settle()
		T.check("ship_keeps_span", not okw and tostring(werr2):find("a ship is on that walkway") ~= nil, tostring(werr2))
		oapi.del_vessel(h)
		proc.wait_frames(2)
		-- (its pad freed: a deleted ship's pad held no dangling ship for the next edit)
		local h2, perr = oapi.launch_pad(J, "Walk Test", 1, "DeltaGlider", "WJ-2")
		T.check("pad_freed", h2 ~= nil, tostring(perr))
		if h2 then oapi.del_vessel(h2); proc.wait_frames(2) end
	end

	-- too far: refused
	local ib = oapi.base_add_mesh(J, "Walk Test", "BaseKit\\space_aerostat", 0, -700, 0)
	B.settle()
	local ix, xerr = oapi.base_add_walkway(J, "Walk Test", 0, ib or -1)
	T.check("too_long", ix == nil and tostring(xerr):find("too long") ~= nil, tostring(xerr))

	-- the second aerostat removed: the walkway goes, its strip too
	local okr, rerr = oapi.base_remove_object(J, "Walk Test", ia or -1)
	B.settle()
	local objs = oapi.base_objects(J, "Walk Test") or {}
	local left = 0
	for _, o in ipairs(objs) do if tostring(o.text or ""):find("WALKWAY") then left = left + 1 end end
	T.check("orphans", okr and #objs == 3 and e(0, 160) < 500, string.format("%s: %d objects, %.1f m at the old middle", tostring(rerr), #objs, e(0, 160)))
end)
