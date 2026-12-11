-- [basebuilder] Live base edits refused (Src/Orbiter/BaseEdit.h): edits
-- queued in one frame are made in order; an edit to a base deleted earlier
-- in the queue is refused; a pad a ship is on cannot be moved or removed
-- (the base's text unchanged); a stock base keeps its name; an unknown mesh
-- is refused. A refused edit queues nothing (the base keeps its handle); a
-- ship in orbit gets no base from a base being made; a free pad removed
-- before an occupied one: the ship's pad number follows.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditRefuseTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local o1 = vessel.get_interface("O1")
	-- (its landing target, VESSELSTATUS's base: none; a base being made must not become it)
	local function none(h) return h == nil or tostring(h) == "userdata: (nil)" end -- (a NULL handle: light userdata)
	local ob0 = o1:get_status(1).base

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
	T.check("OrbitNoBase", none(ob0) and none(o1:get_status(1).base), "the ship in orbit has no landing target (before " .. tostring(ob0) .. ", after " .. tostring(o1:get_status(1).base) .. ")")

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
	local hbb = B.base("Brighton Beach")
	local okn2, errn = oapi.base_rename(hM, "Brighton Beach", "Brighton Two")
	T.check("StockName", not okn2 and errn and errn:find("stock") ~= nil, tostring(errn))
	T.check("RefusedQueuesNothing", oapi.base_edit_pending() == 0, oapi.base_edit_pending() .. " edits queued")
	B.settle()
	T.check("RefusedKeepsHandle", B.base("Brighton Beach") == hbb, "Brighton Beach not made again")
	local im, erri = oapi.base_add_mesh(hM, "Refuse Base", "BaseKit\\no_such_mesh", 0, 300, 0)
	T.check("UnknownMesh", im == nil and erri and erri:find("mesh") ~= nil, tostring(erri))
	local ib, errb = oapi.base_add_pad(hM, "No Such Base", "small", 0, 0, 0)
	T.check("UnknownBase", ib == nil and errb and errb:find("no base") ~= nil, tostring(errb))

	-- a free pad before the ship's: removed, the ship's pad number follows
	oapi.base_create(hM, "Port Base", B.offset(B.SITE_LNG, B.SITE_LAT, -3000, 0))
	oapi.base_add_pad(hM, "Port Base", "small", 0, 0, 0)
	oapi.base_add_pad(hM, "Port Base", "small", 0, 150, 0)
	B.settle()
	B.land_on_pad(v, B.base("Port Base"), 1)
	local st0 = v:get_status(2)
	local okp, errp = oapi.base_remove_object(hM, "Port Base", 0)
	B.settle()
	proc.wait_frames(3)
	local hp = B.base("Port Base")
	local st1 = v:get_status(2)
	T.check("PortFollows", st0.port == 1 and okp and oapi.get_basepadcount(hp) == 1 and st1.base == hp and st1.port == 0,
		string.format("%s: port %s, then %s (%s)", tostring(errp), tostring(st0.port), tostring(st1.port), tostring(st1.base == hp)))
end)
