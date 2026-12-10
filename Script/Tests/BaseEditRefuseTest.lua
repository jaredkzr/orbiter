-- [basebuilder] Live base edits refused (Src/Orbiter/BaseEdit.h): edits
-- queued in one frame are made in order; an edit to a base deleted earlier
-- in the queue is refused; a pad a ship is on cannot be moved or removed
-- (the base's text unchanged); a stock base keeps its name; an unknown mesh
-- is refused.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditRefuseTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()

	-- three edits in one frame: in order
	local ok = oapi.base_create(hM, "Refuse Base", B.SITE_LNG, B.SITE_LAT)
	local p = oapi.base_add_pad(hM, "Refuse Base", "large", 0, 0, 0)
	local m = oapi.base_add_mesh(hM, "Refuse Base", "BaseKit\\hangar", 150, 0, 0)
	local mv = oapi.base_move_object(hM, "Refuse Base", m or -1, 160, 10, 0)
	B.settle()
	local objs = oapi.base_objects(hM, "Refuse Base") or {}
	T.check("InOrder", ok and p == 0 and m == 1 and mv and #objs == 2 and objs[1].kind == "LPAD2" and math.abs(objs[2].x - 160) < 1e-6,
		"pad then the moved mesh (" .. #objs .. " objects)")
	local hb = B.base("Refuse Base")
	T.check("Made", hb ~= nil and oapi.get_basepadcount(hb) == 1, "one pad")

	-- deleted, then edited in the same frame: the edit refused
	oapi.base_create(hM, "Gone Base", B.offset(B.SITE_LNG, B.SITE_LAT, 2000, 0))
	B.settle()
	local d = oapi.base_delete(hM, "Gone Base")
	local idx, err = oapi.base_add_pad(hM, "Gone Base", "small", 0, 0, 0)
	B.settle()
	T.check("AfterDelete", d and idx == nil and err and err:find("no base") ~= nil and B.base("Gone Base") == nil, tostring(err))

	-- a ship on pad 1: the pad not moved, not removed
	B.land_on_pad(v, B.base("Refuse Base"), 0)
	local before = oapi.get_basesourcetext(B.base("Refuse Base"))
	local okm, errm = oapi.base_move_object(hM, "Refuse Base", 0, 50, 0, 0)
	local okr, errr = oapi.base_remove_object(hM, "Refuse Base", 0)
	B.settle()
	T.check("MoveRefused", not okm and errm and errm:find("pad 1") ~= nil, tostring(errm))
	T.check("RemoveRefused", not okr and errr and errr:find("pad 1") ~= nil, tostring(errr))
	T.check("Unchanged", oapi.get_basesourcetext(B.base("Refuse Base")) == before and oapi.base_edit_pending() == 0, "the base's text as it was")
	-- the mesh can still be moved with the ship on the pad
	local okn = oapi.base_move_object(hM, "Refuse Base", 1, 170, 10, 0)
	B.settle()
	local st = v:get_status(2)
	T.check("OtherMoved", okn and st.base == B.base("Refuse Base") and st.port == 0, "the ship keeps pad 1")

	-- a stock base keeps its name; an unknown mesh
	local okn2, errn = oapi.base_rename(hM, "Brighton Beach", "Brighton Two")
	T.check("StockName", not okn2 and errn and errn:find("stock") ~= nil, tostring(errn))
	local im, erri = oapi.base_add_mesh(hM, "Refuse Base", "BaseKit\\no_such_mesh", 0, 300, 0)
	T.check("UnknownMesh", im == nil and erri and erri:find("mesh") ~= nil, tostring(erri))
	local ib, errb = oapi.base_add_pad(hM, "No Such Base", "small", 0, 0, 0)
	T.check("UnknownBase", ib == nil and errb and errb:find("no base") ~= nil, tostring(errb))
end)
