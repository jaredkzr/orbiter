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
	T.log(string.format("before: %d buildings and %d scatter objects within 60 m, %d buildings 150-400 m", nNear0, nTree0, nFar0))

	-- a base made there: no piece, nothing cleared
	local ok, err = oapi.base_create(h, "Clear Base", lng, lat)
	B.settle()
	local far1, nFar1 = C.ring(h, lng, lat, 150, 400)
	local _, nNear1 = C.ring(h, lng, lat, 0, 60)
	T.check("Far", ok and nFar0 > 0 and C.same(far0, far1) and nNear1 == nNear0,
		string.format("%d buildings 150-400 m (%d before), %d within 60 m (%d before): %s", nFar1, nFar0, nNear1, nNear0, tostring(err)))

	-- an office placed on it
	oapi.base_add_mesh(h, "Clear Base", "BaseKit\\office", 0, 0, 0)
	B.settle()
	local nb, ns = C.inside(h, lng, lat, C.office_rect(0, 0, 0))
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

	-- a stock base edited: its wide clearing stays
	local hc = oapi.get_basebyname(h, "Cape Canaveral")
	local clng, clat = oapi.get_baseequpos(hc)
	local cape0, nCape0 = C.ring(h, clng, clat, 0, 3000)
	local idx
	for i, o in ipairs(oapi.base_objects(h, "Cape Canaveral")) do if not idx and o.kind == "MESH" then idx = i - 1 end end
	local o = oapi.base_objects(h, "Cape Canaveral")[idx + 1]
	ok, err = oapi.base_move_object(h, "Cape Canaveral", idx, o.x + 20, o.z, o.rot)
	B.settle()
	local cape1, nCape1 = C.ring(h, clng, clat, 0, 3000)
	T.check("StockCircleKept", ok and C.same(cape0, cape1), string.format("%d buildings within 3 km of Cape Canaveral (%d before): %s", nCape1, nCape0, tostring(err)))
end)
