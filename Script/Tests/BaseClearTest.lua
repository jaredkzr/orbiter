-- [basebuilder] Base pieces clear the ground (Src/Orbiter/GroundClearing.h):
-- a base made among Houston's houses and trees clears nothing by itself;
-- an office placed there clears the buildings and scatter under its
-- footprint and 10 m about it, follows it when turned, and gives them back
-- when removed. Cape Canaveral, edited, keeps its own wide clearing.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local C = dofile("Script/Tests/BaseClearCommon.lua")
local T = B.new("BaseClearTest")

T.run(function()
	proc.wait_frames(2)
	local h = C.earth()
	local R = oapi.get_size(h)
	local v = vessel.get_focusinterface()
	local st = v:get_status(2)
	local lng, lat = C.site(h, st.surf_lng, st.surf_lat)
	T.check("Site", lng ~= nil, "a house 1.2 km north of the ship")
	if not lng then return end
	local near0, nNear0 = C.ring(h, lng, lat, 0, 60)
	local tree0, nTree0 = C.ring(h, lng, lat, 0, 60, true)
	local far0, nFar0 = C.ring(h, lng, lat, 150, 400)
	local looks0 = C.looks(h, lng, lat, 40, 150)
	T.log(string.format("before: %d buildings and %d scatter objects within 60 m, %d buildings 150-400 m", nNear0, nTree0, nFar0))

	-- a base made there: no piece, nothing cleared
	local ok, err = oapi.base_create(h, "Clear Base", lng, lat)
	B.settle()
	local far1, nFar1 = C.ring(h, lng, lat, 150, 400)
	local _, nNear1 = C.ring(h, lng, lat, 0, 60)
	T.check("Far", ok and nFar0 > 0 and C.same(far0, far1) and nNear1 == nNear0,
		string.format("%d buildings 150-400 m (%d before), %d within 60 m (%d before): %s", nFar1, nFar0, nNear1, nNear0, tostring(err)))

	-- an office placed on it: only the cells about it made again
	oapi.scatter_objects(h, lng, lat, 600); oapi.city_buildings(h, lng, lat, 2000) -- (the cells about it cached; scatter: 2 km is too many objects)
	local sg0, cg0 = oapi.scatter_generation(h), oapi.city_generation(h)
	local sc0, cc0 = oapi.scatter_cached(h), oapi.city_cached(h)
	oapi.base_add_mesh(h, "Clear Base", "BaseKit\\office", 0, 0, 0)
	B.settle()
	local sch, cch = oapi.scatter_changes(h, sg0), oapi.city_changes(h, cg0)
	local sc1, cc1 = oapi.scatter_cached(h), oapi.city_cached(h)
	T.check("OnlyNearCells", sch and #sch == 1 and sch[1].radius < 200 and cch and #cch == 1 and cch[1].radius < 400
		and sc1 >= 0.8 * sc0 and cc1 >= 0.8 * cc0,
		string.format("%s scatter areas (r %.0f m), %s city areas (r %.0f m); cells kept: scatter %d of %d, city %d of %d",
			sch and #sch or "nil", sch and sch[1] and sch[1].radius or -1, cch and #cch or "nil", cch and cch[1] and cch[1].radius or -1, sc1, sc0, cc1, cc0))
	local nb, ns = C.inside(h, lng, lat, C.office_rect(0, 0, 0))
	local looks1 = C.looks(h, lng, lat, 40, 150)
	local nl, nd = 0, 0
	for k, sd in pairs(looks1) do nl = nl + 1; if looks0[k] ~= sd then nd = nd + 1 end end
	T.check("NeighboursKept", nl > 0 and nd == 0, string.format("%d of the %d buildings 40-150 m away look different", nd, nl))
	T.check("Cleared", nNear0 > 0 and nb == 0 and ns == 0, string.format("%d buildings, %d scatter objects within 10 m of the office", nb, ns))
	far1 = C.ring(h, lng, lat, 150, 400)
	T.check("FarKept", C.same(far0, far1), "the buildings 150-400 m away as they were")

	-- turned 30 degrees
	oapi.base_move_object(h, "Clear Base", 0, 0, 0, math.rad(30))
	B.settle()
	nb, ns = C.inside(h, lng, lat, C.office_rect(0, 0, 30))
	T.check("RotatedFootprint", nb == 0 and ns == 0, string.format("turned: %d buildings, %d scatter objects within 10 m", nb, ns))

	-- removed: what was there is back
	oapi.base_remove_object(h, "Clear Base", 0)
	B.settle()
	local near2, nNear2 = C.ring(h, lng, lat, 0, 60)
	local tree2, nTree2 = C.ring(h, lng, lat, 0, 60, true)
	T.check("Restored", C.same(near0, near2) and C.same(tree0, tree2),
		string.format("%d buildings (%d), %d scatter objects (%d) within 60 m", nNear2, nNear0, nTree2, nTree0))

	-- more than 64 changes: the history does not reach back to the start
	for i = 1, 33 do
		oapi.base_add_mesh(h, "Clear Base", "BaseKit\\office", 300, 0, 0)
		B.settle()
		oapi.base_remove_object(h, "Clear Base", 0)
		B.settle()
	end
	T.check("OldHistory", oapi.scatter_changes(h, 0) == nil and oapi.city_changes(h, 0) == nil and oapi.scatter_changes(h, oapi.scatter_generation(h)) ~= nil,
		"changes since generation 0: nil (read everything again); since now: none")
	B.settle()

	-- a stock base edited: its wide clearing stays
	local hc = oapi.get_basebyname(h, "Cape Canaveral")
	local clng, clat = oapi.get_baseequpos(hc)
	local cape0, nCape0 = C.ring(h, clng, clat, 0, 3000)
	local idx
	for i, o in ipairs(oapi.base_objects(h, "Cape Canaveral")) do if not idx and o.kind == "MESH" then idx = i - 1 end end
	local o = oapi.base_objects(h, "Cape Canaveral")[idx + 1]
	local csg, ccg = oapi.scatter_generation(h), oapi.city_generation(h)
	ok, err = oapi.base_move_object(h, "Cape Canaveral", idx, o.x + 20, o.z, o.rot)
	B.settle()
	-- (acceptance: one building moved makes only the ground about it again, not the base's
	-- whole reach - kilometres at the Cape, seconds of scatter and cities made again)
	local function widest(ch) local r = 0; for _, a in ipairs(ch or {}) do r = math.max(r, a.radius) end; return r end
	local csch, ccch = oapi.scatter_changes(h, csg), oapi.city_changes(h, ccg)
	T.check("StockMoveNear", csch and ccch and #csch >= 1 and widest(csch) <= 520 and widest(ccch) <= 720, -- (Planet::LocalGroundChanges: up to 500 m merged; cities: their own 200 m more)
		string.format("%s scatter areas (widest %.0f m), %s city areas (widest %.0f m)", csch and #csch or "nil", widest(csch),
			ccch and #ccch or "nil", widest(ccch)))
	local cape1, nCape1 = C.ring(h, clng, clat, 0, 3000)
	T.check("StockCircleKept", ok and C.same(cape0, cape1), string.format("%d buildings within 3 km of Cape Canaveral (%d before): %s", nCape1, nCape0, tostring(err)))
end)
