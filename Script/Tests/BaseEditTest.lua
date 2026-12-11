-- [basebuilder] Live base edits (Src/Orbiter/BaseEdit.h): a base made on the
-- Moon, a pad and a kit mesh added, the mesh moved, the base renamed; a ship
-- set down on its pad keeps it when a second pad is added; the base cannot be
-- deleted with the ship on it, can be once the ship is off. Brighton Beach,
-- whose VOR the ship's NAV1 is tuned to, deleted: the receiver loses it, and
-- nothing breaks. An edit costs its frame little (< 50 ms).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()

	-- a base made
	local ok, err = oapi.base_create(hM, "Edit Outpost", B.SITE_LNG, B.SITE_LAT)
	T.check("CreateQueued", ok and oapi.base_edit_pending() == 1, tostring(err))
	T.check("NotYet", B.base("Edit Outpost") == nil, "made at the end of the frame")
	local t0 = oapi.get_systime()
	proc.wait_frames(1)
	local dt = oapi.get_systime() - t0
	B.settle()
	local hb = B.base("Edit Outpost")
	T.check("Created", hb ~= nil and oapi.get_basepadcount(hb) == 0, "the base is there")
	T.check("CreateFrame", dt < 0.05, string.format("the edit's frame took %.1f ms", dt * 1000))

	-- a pad and a kit mesh added; the mesh moved
	local pad, perr = oapi.base_add_pad(hM, "Edit Outpost", "medium", 0, 0, 0)
	local mesh, merr = oapi.base_add_mesh(hM, "Edit Outpost", "BaseKit\\hangar", 100, 0, 0)
	T.check("AddQueued", pad == 0 and mesh == 1, tostring(perr) .. " " .. tostring(merr))
	t0 = oapi.get_systime()
	proc.wait_frames(1)
	dt = oapi.get_systime() - t0
	B.settle()
	local hb2 = B.base("Edit Outpost")
	T.check("Added", hb2 ~= nil and oapi.get_basepadcount(hb2) == 1 and #oapi.base_objects(hM, "Edit Outpost") == 2, "a pad and a mesh")
	T.check("NewHandle", hb2 ~= hb, "an edited base is a new one")
	T.check("AddFrame", dt < 0.05, string.format("the edit's frame took %.1f ms", dt * 1000))
	-- the old handle (a map's selection, a script's) still reads the base it was, frames later
	proc.wait_frames(10)
	local oname = oapi.get_objname(hb)
	T.check("OldHandle", oname == "Edit Outpost" and oapi.get_basepadcount(hb) == 0, "the old handle reads " .. tostring(oname))
	ok, err = oapi.base_move_object(hM, "Edit Outpost", 1, 120, 30, 0.5)
	local objs = oapi.base_objects(hM, "Edit Outpost")
	T.check("MovedPending", ok and math.abs(objs[2].x - 120) < 1e-6 and math.abs(objs[2].z - 30) < 1e-6 and math.abs(objs[2].rot - 0.5) < 1e-4,
		string.format("%s at %.1f %.1f %.3f", tostring(err), objs[2].x, objs[2].z, objs[2].rot))
	B.settle()

	-- renamed
	ok, err = oapi.base_rename(hM, "Edit Outpost", "Edit Outpost 2")
	B.settle()
	T.check("Renamed", ok and B.base("Edit Outpost 2") ~= nil and B.base("Edit Outpost") == nil, tostring(err))

	-- a ship on its pad keeps it through an edit
	B.land_on_pad(v, B.base("Edit Outpost 2"), 0)
	local st = v:get_status(2)
	T.check("OnPad", v:get_flightstatus() % 2 == 1 and st.base == B.base("Edit Outpost 2") and st.port == 0, "landed on pad 1")
	oapi.base_add_pad(hM, "Edit Outpost 2", "small", 250, 0, 0)
	B.settle()
	proc.wait_frames(5)
	local hb3 = B.base("Edit Outpost 2")
	st = v:get_status(2)
	T.check("KeptPad", hb3 ~= nil and oapi.get_basepadcount(hb3) == 2 and st.base == hb3 and st.port == 0 and v:get_flightstatus() % 2 == 1,
		"still landed on pad 1 of the new base (port " .. tostring(st.port) .. ")")

	-- not deleted with the ship on it; deleted once it is off
	ok, err = oapi.base_delete(hM, "Edit Outpost 2")
	T.check("DeleteRefused", not ok and err and err:find("pad 1") ~= nil, tostring(err))
	local lng, lat = B.offset(B.SITE_LNG, B.SITE_LAT, 0, 600)
	B.land_at(v, lng, lat)
	ok, err = oapi.base_delete(hM, "Edit Outpost 2")
	B.settle()
	T.check("Deleted", ok and B.base("Edit Outpost 2") == nil, tostring(err))

	-- a stock base the ship's NAV1 is tuned to (Brighton Beach's VOR, 116.30 MHz) deleted
	v:set_navchannel(0, math.floor((116.30 - 108.0) * 20 + 0.5))
	proc.wait_frames(5)
	T.check("Tuned", v:get_navsource(0) ~= nil, "NAV1 receives Brighton Beach's VOR")
	ok, err = oapi.base_delete(hM, "Brighton Beach")
	B.settle()
	proc.wait_frames(10)
	T.check("StockDeleted", ok and B.base("Brighton Beach") == nil, tostring(err))
	T.check("NavLost", v:get_navsource(0) == nil, "NAV1 has no signal")
	proc.wait_frames(10)
	T.check("StillRunning", v:get_flightstatus() % 2 == 1, "the ship still landed, the session runs")
end)
