-- [basebuilder] Live base edits carried by saves (WorldBases::Record): a new
-- base on the Moon with a pad and a kit office, the ship on its pad;
-- Brighton Beach with its last object removed; Olympus (Mars) deleted.
-- Saved as Scenarios/Tests/BaseEditRoundtrip.scn (build tree), which
-- Scenario.BaseEditLoadTest runs (Script/Tests/BaseEditLoadTest.lua; the
-- counts it expects in Script/Tests/BaseEditRoundtrip.txt). The stock
-- base's file is not touched.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditSaveTest")

local function read(fn) local f = io.open(fn); if not f then return nil end; local s = f:read("*a"); f:close(); return s end

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local cfg0 = read("Config/Moon/Base/Brighton.cfg")
	oapi.base_create(hM, "Saved Base", B.SITE_LNG, B.SITE_LAT)
	oapi.base_add_pad(hM, "Saved Base", "medium", 0, 0, 0)
	oapi.base_add_mesh(hM, "Saved Base", "BaseKit\\office", 0, 150, 0)
	local nb = #oapi.base_objects(hM, "Brighton Beach")
	local ok, err = oapi.base_remove_object(hM, "Brighton Beach", nb - 1)
	local okd, errd = oapi.base_delete(oapi.get_objhandle("Mars"), "Olympus")
	B.settle()
	T.check("Edited", ok and okd and B.base("Saved Base") ~= nil and #oapi.base_objects(hM, "Brighton Beach") == nb - 1
		and oapi.get_basebyname(oapi.get_objhandle("Mars"), "Olympus") == nil, tostring(err) .. " " .. tostring(errd))
	B.land_on_pad(v, B.base("Saved Base"), 0)
	T.check("save", oapi.savescenario("Tests/BaseEditRoundtrip", "Saved by BaseEditSaveTest"), "scenario saved")
	local fn = "Scenarios/Tests/BaseEditRoundtrip.scn"
	local s = read(fn) or ""
	local n
	s, n = s:gsub("Script Tests/BaseEditSaveTest", "Script Tests/BaseEditLoadTest")
	local fo = io.open(fn, "w"); fo:write(s); fo:close()
	local fc = io.open("Script/Tests/BaseEditRoundtrip.txt", "w"); fc:write(tostring(nb - 1)); fc:close()
	T.check("Saved", n == 1 and s:find("BEGIN_BASES") ~= nil and s:find("Saved Base") ~= nil, "the save carries the bases")
	T.check("StockFile", read("Config/Moon/Base/Brighton.cfg") == cfg0, "Brighton Beach's file as it was")
end)
