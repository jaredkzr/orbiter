-- [basebuilder] Whole-list edits and reset to stock (baseedit::Editor::SetObjects,
-- ResetBase): a base's objects set in one edit; a list that would move an
-- occupied pad refused; Brighton Beach edited, then reset to its stock file
-- (its own lights again, still a stock base, no EDIT entry in a save).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseBuilderCoreTest")

local function read(fn) local f = io.open(fn); if not f then return nil end; local s = f:read("*a"); f:close(); return s end

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	-- a scratch base's objects as text, set on another base in one edit
	oapi.base_create(hM, "Scratch", B.SITE_LNG, B.SITE_LAT + 0.0005)
	oapi.base_add_mesh(hM, "Scratch", "BaseKit\\office", 60, 0, 0)
	oapi.base_add_pad(hM, "Scratch", "medium", 0, 0, 0)
	oapi.base_create(hM, "Core Base", B.SITE_LNG, B.SITE_LAT)
	B.settle()
	local text = oapi.base_objects_text(hM, "Scratch")
	local ok, err = oapi.base_set_objects(hM, "Core Base", text)
	B.settle()
	local hb = B.base("Core Base")
	T.check("SetObjects", ok and hb ~= nil and #oapi.base_objects(hM, "Core Base") == 2 and oapi.get_basepadcount(hb) == 1
		and oapi.base_objects_text(hM, "Core Base") == text, tostring(err))

	-- the ship on its pad: a list moving the pad 50 m is refused
	B.land_on_pad(v, hb, 0)
	local moved = text:gsub("POS 0 0 0", "POS 50 0 0", 1)
	ok, err = oapi.base_set_objects(hM, "Core Base", moved)
	B.settle()
	T.check("SetObjectsRefused", not ok and err and err:find("pad") ~= nil and oapi.base_objects_text(hM, "Core Base") == text, tostring(err))

	-- Brighton Beach: an object removed, then reset to stock
	local stock = #oapi.base_objects(hM, "Brighton Beach")
	local src0 = oapi.get_basesourcetext(B.base("Brighton Beach"))
	oapi.base_remove_object(hM, "Brighton Beach", stock - 1)
	B.settle()
	local edited = #oapi.base_objects(hM, "Brighton Beach")
	ok, err = oapi.base_reset(hM, "Brighton Beach")
	B.settle()
	local hbb = B.base("Brighton Beach")
	local okr, errr = oapi.base_rename(hM, "Brighton Beach", "Brighton Two")
	T.check("ResetBase", ok and edited == stock - 1 and #oapi.base_objects(hM, "Brighton Beach") == stock
		and oapi.get_basesourcetext(hbb) == src0 and oapi.base_vklights(hbb) == nil and not okr,
		string.format("%d objects (%d edited, %d stock), lights %s, rename: %s; %s", #oapi.base_objects(hM, "Brighton Beach"), edited, stock,
			tostring(oapi.base_vklights(hbb) and "own" or "the stock file"), tostring(errr), tostring(err)))

	ok, err = oapi.base_reset(hM, "Core Base")
	T.check("ResetNotStock", not ok and err and err:find("not a stock base") ~= nil, tostring(err))

	-- saved after the reset: no EDIT entry for Brighton Beach
	oapi.savescenario("Tests/BaseBuilderCoreSave", "Saved by BaseBuilderCoreTest")
	local s = read("Scenarios/Tests/BaseBuilderCoreSave.scn") or ""
	T.check("ResetSaved", s ~= "" and s:find("NAME Core Base", 1, true) ~= nil and s:find("EDIT\n  PLANET Moon\n  NAME Brighton Beach", 1, true) == nil,
		"the save has the new base and no EDIT entry for Brighton Beach")
	os.remove("Scenarios/Tests/BaseBuilderCoreSave.scn")
end)
