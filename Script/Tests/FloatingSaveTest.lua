-- [basebuilder] M7: a floating base made at run time over Venus with a ship on
-- its pad, saved as Scenarios/Tests/FloatingRoundtrip.scn (build tree), which
-- FloatingLoadTest loads (Tests/CMakeLists.txt: fixture FloatingRoundtrip).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("FloatingSaveTest")

T.run(function()
	proc.wait_frames(10)
	local V = oapi.get_objhandle("Venus")
	local ok, err = oapi.base_create(V, "Cloud Save", math.rad(-40), math.rad(5), 52000)
	T.check("create", ok, tostring(err))
	B.settle()
	oapi.base_add_pad(V, "Cloud Save", "small", 40, 0, 0)
	B.settle()
	local h, lerr = oapi.launch_pad(V, "Cloud Save", 1, "DeltaGlider", "FS-1")
	T.check("launched", h ~= nil, tostring(lerr))
	if not h then return end
	F.wait_s(1)
	local v = vessel.get_interface(h)
	local f = io.open("Script/Tests/FloatingRoundtrip.txt", "w"); f:write(string.format("%.3f", F.meanalt(v, V))); f:close()
	T.check("save", oapi.savescenario("Tests/FloatingRoundtrip", "Saved by FloatingSaveTest"), "scenario saved")
	local fn = "Scenarios/Tests/FloatingRoundtrip.scn"
	local fi = io.open(fn); local s = fi and fi:read("*a") or ""; if fi then fi:close() end
	local n
	s, n = s:gsub("Script Tests/FloatingSaveTest", "Script Tests/FloatingLoadTest")
	local fo = io.open(fn, "w"); fo:write(s); fo:close()
	T.check("script", n == 1 and s:find("Altitude = 52000") ~= nil and s:find("BEGIN_DECKS") ~= nil, "the saved scenario runs FloatingLoadTest, its base floating")
end)
