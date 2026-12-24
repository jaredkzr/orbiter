-- The DeltaGlider V's cabin player (DgvComfort; Tests/Audio/DGVMusic.scn, rendered with ORBITER_AUDIO_RENDER;
-- --fixedstep=0.02, 50 frames a second of sound). The pilot in the seat, the fans off, the music from the living module:
--   0-8 s    the hatches open: the piece as it is
--   8-20 s   the inner hatch shut on the way: only what goes through it, the low notes
--   20-24 s  stopped: silence
local v = vessel.get_focusinterface ()
local function next_frame ()
	local t = oapi.get_simtime ()
	while oapi.get_simtime () == t do proc.skip () end
end
local function run (s) for k = 1, 50 * s do next_frame () end end
local function get (c) return v:get_channel (c) end
oapi.set_cameramode ({mode = "cockpit"})
v:set_channel ("sys:ctrl:cab_pump", 0) v:set_channel ("sys:ctrl:scrubber", 0)
run (8)
local plays, open = get ("dgv:cabin:playing"), get ("sys:ctrl:inner_valve")
v:set_channel ("sys:ctrl:inner_valve", 0)
run (12)
v:set_channel ("dgv:cabin:press", 1)
run (4)
local good = plays == 1 and open == 1 and get ("dgv:cabin:playing") == 0
oapi.write_log (string.format ("AudioDGVMusic: %s playing %s, hatch %s", good and "PASS" or "FAIL", tostring (plays), tostring (open)))
oapi.exit (good and 0 or 1)
