-- [basebuilder] Cleared ground carried by saves: an office placed on a new
-- base among Houston's houses, saved as Scenarios/Tests/BaseClearRoundtrip.scn
-- (build tree), which Scenario.BaseClearLoadTest loads (Script/Tests/
-- BaseClearLoadTest.lua): its ground is clear from the start.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local C = dofile("Script/Tests/BaseClearCommon.lua")
local T = B.new("BaseClearSaveTest")

local function read(fn) local f = io.open(fn); if not f then return nil end; local s = f:read("*a"); f:close(); return s end

T.run(function()
	proc.wait_frames(2)
	local h = C.earth()
	local st = vessel.get_focusinterface():get_status(2)
	local lng, lat = C.site(h, st.surf_lng, st.surf_lat)
	T.check("Site", lng ~= nil, "a house 1.2 km north of the ship")
	if not lng then return end
	local _, n0 = C.ring(h, lng, lat, 0, 60)
	oapi.base_create(h, "Saved Clear Base", lng, lat)
	oapi.base_add_mesh(h, "Saved Clear Base", "BaseKit\\office", 0, 0, 0)
	B.settle()
	T.check("save", oapi.savescenario("Tests/BaseClearRoundtrip", "Saved by BaseClearSaveTest"), "scenario saved")
	local fn = "Scenarios/Tests/BaseClearRoundtrip.scn"
	local s, n = (read(fn) or ""):gsub("Script Tests/BaseClearSaveTest", "Script Tests/BaseClearLoadTest")
	local fo = io.open(fn, "w"); fo:write(s); fo:close()
	T.check("Saved", n == 1 and n0 > 0 and s:find("Saved Clear Base") ~= nil, "the save carries the base (" .. n0 .. " buildings were within 60 m)")
end)
