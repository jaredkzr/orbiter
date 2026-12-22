-- The DeltaGlider V's cabin sound follows its systems (Tests/Audio/DGVCabin.scn, rendered with ORBITER_AUDIO_RENDER;
-- --fixedstep=0.02, 50 frames a second of sound; 5 s each):
--   0-5 s    the fans run
--   5-15 s   cabin pump and scrubber off: they run down, silence
--   15-20 s  the reactors' counts (both at power): clicks alone
--   20-25 s  counts off, the fans on again
--   then     a call-out (the RCS mode), and none with CALLOUTS off
local v = vessel.get_focusinterface()
local function set(c, x) v:set_channel("sys:ctrl:" .. c, x) end
local function next_frame()
	local t = oapi.get_simtime()
	while oapi.get_simtime() == t do proc.skip() end
end
local steps = {
	{5, function () oapi.set_cameramode({mode = "cockpit"}) end},
	{10, function () set("cab_pump", 0); set("scrubber", 0) end},
	{5, function () set("rx_count", 1) end},
	{5, function () set("rx_count", 0); set("cab_pump", 1); set("scrubber", 1) end},
}
for _, s in ipairs(steps) do
	s[2]()
	for k = 1, 50 * s[1] do next_frame() end
end
local function lines(mode)
	for k = 1, 5 do next_frame() end -- (a switch takes effect with the next step)
	local n = #audio.callouts()
	v:set_rcsmode(mode)
	for k = 1, 100 do next_frame() end
	return #audio.callouts() - n
end
local on = lines(2)
set("callouts", 0)
local off = lines(1)
set("callouts", 1)
local again = lines(2)
local good = on > 0 and off == 0 and again > 0
oapi.write_log(string.format("AudioDGVCabin: %s call-outs: on %d, off %d, on again %d", good and "PASS" or "FAIL", on, off, again))
oapi.exit(good and 0 or 1)
