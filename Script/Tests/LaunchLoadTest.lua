-- [basebuilder] M6: loads Scenarios/Tests/LaunchRoundtrip.scn (LaunchSaveTest):
-- the launched ship still on Brighton Beach's pad 2, at the height it was saved at.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("LaunchLoadTest")

T.run(function()
	proc.wait_frames(30)
	local M = B.moon()
	local hb = B.base("Brighton Beach")
	local h = oapi.get_objhandle("DeltaGlider-1")
	T.check("found", h ~= nil, "DeltaGlider-1")
	if not h then return end
	local v = vessel.get_interface(h)
	local st = v:get_status(1)
	local lng, lat = oapi.get_basepadequpos(hb, 1) -- (pads from 0 here)
	local ep = v:get_equpos(); local plng, plat = ep.lng, ep.lat
	local d = math.sqrt(((plng - lng) * math.cos(lat))^2 + (plat - lat)^2) * oapi.get_size(M)
	local f = io.open("Script/Tests/LaunchRoundtrip.txt"); local alt0 = tonumber(f:read("*a")); f:close()
	T.check("on_pad", st.status == 1 and st.base == hb and d < 5 and math.abs(v:get_altitude() - alt0) < 1,
		string.format("status %d, %.1f m from pad 2, altitude %.2f (saved %.2f)", st.status, d, v:get_altitude(), alt0))
end)
