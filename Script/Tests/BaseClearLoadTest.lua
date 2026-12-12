-- [basebuilder] Loads Scenarios/Tests/BaseClearRoundtrip.scn (written by
-- Script/Tests/BaseClearSaveTest.lua): the saved base's office stands on
-- clear ground from the first frames.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local C = dofile("Script/Tests/BaseClearCommon.lua")
local T = B.new("BaseClearLoadTest")

T.run(function()
	proc.wait_frames(3)
	local h = C.earth()
	local hb = oapi.get_basebyname(h, "Saved Clear Base")
	T.check("Base", hb ~= nil, "the saved base")
	if not hb then return end
	local lng, lat = oapi.get_baseequpos(hb)
	local nb, ns = C.inside(h, lng, lat, C.office_rect(0, 0, 0))
	T.check("Cleared", nb == 0 and ns == 0, string.format("%d buildings, %d scatter objects within 10 m of the office", nb, ns))
end)
