-- [basebuilder] M6: a ship launched on Brighton Beach's pad 2, saved as
-- Scenarios/Tests/LaunchRoundtrip.scn (build tree), which LaunchLoadTest
-- loads (Tests/CMakeLists.txt: fixture LaunchRoundtrip).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("LaunchSaveTest")

T.run(function()
	proc.wait_frames(10)
	local M = B.moon()
	local h, err = oapi.launch_pad(M, "Brighton Beach", 2, "DeltaGlider")
	T.check("launched", h ~= nil, err)
	if not h then return end
	proc.wait_frames(30)
	local v = vessel.get_interface(h)
	local f = io.open("Script/Tests/LaunchRoundtrip.txt", "w"); f:write(string.format("%.3f", v:get_altitude())); f:close()
	T.check("save", oapi.savescenario("Tests/LaunchRoundtrip", "Saved by LaunchSaveTest"), "scenario saved")
	local fn = "Scenarios/Tests/LaunchRoundtrip.scn"
	local fi = io.open(fn); local s = fi and fi:read("*a") or ""; if fi then fi:close() end
	local n
	s, n = s:gsub("Script Tests/LaunchSaveTest", "Script Tests/LaunchLoadTest")
	local fo = io.open(fn, "w"); fo:write(s); fo:close()
	T.check("script", n == 1, "the saved scenario runs LaunchLoadTest")
end)
