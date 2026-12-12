-- [basebuilder] M7: loads Scenarios/Tests/FloatingRoundtrip.scn (FloatingSaveTest):
-- the floating base and its deck are back, the ship still on its pad on the deck.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("FloatingLoadTest")

T.run(function()
	proc.wait_frames(10)
	local V = oapi.get_objhandle("Venus")
	local hb = oapi.get_basebyname(V, "Cloud Save")
	local e = oapi.surface_elevation(V, math.rad(-40), math.rad(5))
	T.check("base", hb ~= nil and math.abs(e - 52000) < 0.5, string.format("deck %.1f m", e))
	local h = oapi.get_objhandle("FS-1")
	T.check("found", h ~= nil, "FS-1")
	if not h then return end
	local v = vessel.get_interface(h)
	F.wait_s(2)
	local f = io.open("Script/Tests/FloatingRoundtrip.txt"); local alt0 = tonumber(f:read("*a")); f:close()
	local a = F.meanalt(v, V)
	T.check("on_deck", v:get_flightstatus() == 1 and math.abs(a - alt0) < 1, string.format("%.2f m (saved %.2f m)", a, alt0))
end)
