-- A vessel definition's declared sound (Tests/Audio/DefSound.scn, rendered
-- with ORBITER_AUDIO_RENDER): three definitions alike but for their sound,
-- heard from the ground 300 m west of the middle one. Each fires its engine
-- for 3 s: PLAIN at 1 s, TUNE (engine_level 0.1) at 5 s, THR (the thruster's
-- level 0.1) at 9 s; the roar arrives 0.88 s later. Ends at 13.5 s.
local function at(t) while oapi.get_simtime() < t do proc.skip() end end
local mid = vessel.get_interface("TUNE")
local g = oapi.global_to_equ(oapi.get_objhandle("Earth"), oapi.get_globalpos(mid:get_handle()))
local R = oapi.get_size(oapi.get_objhandle("Earth"))
oapi.set_cameramode({mode = 'ground', ref = 'Earth', lng = math.deg(g.lng - 300.0 / (R * math.cos(g.lat))), lat = math.deg(g.lat), alt = 2})
oapi.write_log("AudioDefSound: listening")
for i, name in ipairs({"PLAIN", "TUNE", "THR"}) do
	local v = vessel.get_interface(name)
	local t0 = 1.0 + 4.0 * (i - 1)
	at(t0); v:set_thrustergrouplevel(THGROUP.MAIN, 1.0)
	at(t0 + 0.5); oapi.write_log(string.format("AudioDefSound: %s on: level %.2f, fuel %.0f kg", name, v:get_thrustergrouplevel(THGROUP.MAIN), v:get_totalpropellantmass()))
	at(t0 + 3.0); v:set_thrustergrouplevel(THGROUP.MAIN, 0.0); oapi.write_log("AudioDefSound: " .. name .. " off")
end
at(13.5); oapi.exit(0)
