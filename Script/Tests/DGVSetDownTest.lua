-- DeltaGlider V M5 task 8 (Scenarios/Tests/DGVSetDownTest.scn): SD on the SLF with a supply pack, a satellite and two small
-- crates, doors open, the flight recorder running. The satellite and a crate are set down beside the ship: clear of its
-- wings, standing still, not falling; the supply pack is fixed; a crate is taken up again. Saved for DGVSetDownLoadTest;
-- where all is goes to DGVSetDown.values for DGVSetDownPlaybackTest.
local failed = false
local function log(s) oapi.write_log("DGVSetDownTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local state = dofile("Script/Tests/DGVSetDownState.lua")

local function main()
	local v = vessel.get_interface("SD")
	proc.wait_frames(3)
	local t0 = oapi.get_simtime()
	check("recorder", oapi.set_recorder(true, "DGVSetDown"), "recording")
	local f = io.open("DGVSetDown.values", "w")
	local function at(t) proc.wait_simdt(t - (oapi.get_simtime() - t0)) end
	local function note() local s = state(v); log(s); f:write(s, "\n") end
	local function pos(n) return v:global2local(oapi.get_globalpos(vessel.get_interface(n):get_handle())) end
	at(0.5); note()
	at(1)
	local m0 = v:get_mass()
	check("fixed", not v:do_action("set_down:1"), "the supply pack stays")
	check("satellite", v:do_action("set_down:2"), "set down")
	local first = pos("SD-satellite")
	at(1.5); note()
	local p = vessel.get_interface("SD-satellite")
	local q = pos("SD-satellite")
	check("beside", q.x < -9.5 and math.abs(q.y - first.y) < 0.05 and math.abs(q.x - first.x) < 0.05, string.format("at %.2f %.2f %.2f, first %.2f %.2f %.2f", q.x, q.y, q.z, first.x, first.y, first.z))
	check("on the ground", p:get_groundcontact() and p:get_groundspeed() < 0.01, string.format("%.4f m/s", p:get_groundspeed()))
	check("lighter", math.abs(m0 - v:get_mass() - p:get_mass()) < 2, string.format("the ship %.0f kg lighter", m0 - v:get_mass()))
	at(2); check("crate", v:do_action("set_down:4"), "set down")
	at(2.5); note()
	local c = v:get_channel("dgv:nearby")
	local q2 = pos("SD-crate_small-2")
	check("apart", c == 2 and math.abs(q2.z - q.z) > 2.5 and q2.x < -9.5, string.format("%d nearby; the crate at %.2f %.2f %.2f", c, q2.x, q2.y, q2.z))
	at(3); check("up again", v:do_action("take_up:SD-satellite"), "the satellite")
	at(3.5); note()
	check("aboard", v:get_channel("dgv:payloads") == 3 and v:get_channel("dgv:nearby") == 1 and math.abs(pos("SD-satellite").x) < 0.01, "three aboard, one on the ground")
	at(4); v:set_channel("sys:ctrl:lt_flood", 1)
	at(5.8); note(); f:close()
	at(6); check("recorder", oapi.set_recorder(false), "stopped")
	v:set_channel("dgv:bay", 0)
	check("saved", oapi.save_scenario("Tests/DGVSetDownRoundtrip", "") ~= false, "for the load test")
	for fn, to in pairs({["Scenarios/Playback/DGVSetDown.scn"] = "DGVSetDownPlaybackTest", ["Scenarios/Tests/DGVSetDownRoundtrip.scn"] = "DGVSetDownLoadTest"}) do
		local h = io.open(fn); local s, n = h:read("*a"):gsub("Script Tests/DGVSetDownTest", "Script Tests/" .. to, 1); h:close()
		h = io.open(fn, "w"); h:write(s); h:close()
		check(to, n == 1, "its scenario made")
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
