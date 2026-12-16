-- DeltaGlider V M2 task 6 (Scenarios/Tests/DGVFailuresTest.scn): the Systems failures option.
-- Run twice by ctest: Scenario.DGVFailuresTest with ORBITER_SYSTEMS_FAILURES=0, Scenario.DGVFailuresOnTest with =1;
-- the script reads which from sys:failures. FV in a 400 km orbit, running; the scrubber switched off; 1000x warp
-- until cabin CO2 passes 4 kPa (the incapacitating level), then 300 s more:
-- - off: the CO2 warning (sys:alert:CO2_HIGH 2), the crew nominal, a switch still works, the main engines give thrust;
-- - both: the cabin's temperature stays 291..297 K through the warp (the CO2 is the only harm);
-- - on: the crew incapacitated within 120 s (+ one warp step) after passing 4 kPa, not before, with a reason; main thrust 0 at full
--   throttle; the quickstart action and a switch refused.

local failed = false
local function log(s) oapi.write_log("DGVFailuresTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("FV")
	local function ch(n) return v:get_channel(n) end
	local on = ch("sys:failures") == 1
	log("failures option " .. (on and "ON" or "off"))
	proc.wait_simdt(1)
	check("scrubber off", v:set_channel("sys:ctrl:scrubber", 0) and ch("sys:ctrl:scrubber") == 0, "switched off")
	local t0 = oapi.get_simtime()
	oapi.set_tacc(1000)
	local tCross, tIncap
	local tmin, tmax = 1e9, 0
	while oapi.get_simtime() - t0 < 4 * 86400 do
		proc.wait_frames(1)
		local T = ch("sys:node:cabin")
		tmin = math.min(tmin, T); tmax = math.max(tmax, T)
		if not tCross and ch("sys:pCO2") > 4000 then tCross = oapi.get_simtime() end
		if not tIncap and ch("sys:crew") == 2 then tIncap = oapi.get_simtime() end
		if tCross and oapi.get_simtime() - tCross > 300 then break end
	end
	oapi.set_tacc(1)
	proc.wait_simdt(0.5)
	check("co2", tCross ~= nil, string.format("CO2 passed 4 kPa %.1f h after the scrubber went off; now %.2f kPa, alert %d", ((tCross or t0) - t0) / 3600,
		ch("sys:pCO2") / 1e3, ch("sys:alert:CO2_HIGH")))
	check("cabin temperature", tmin > 291 and tmax < 297, string.format("cabin %.1f..%.1f K through the warp (only CO2 may harm the crew)", tmin, tmax))
	if not tCross then return end
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(6)
	local f = v:get_thrustvector().z
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	if not on then
		check("warned only", ch("sys:alert:CO2_HIGH") == 2 and ch("sys:crew") == 0 and ch("sys:warning") == 1,
			string.format("CO2 warning %d, master warning %d, crew %d (0 nominal)", ch("sys:alert:CO2_HIGH"), ch("sys:warning"), ch("sys:crew")))
		check("still flies", v:set_channel("sys:ctrl:lights", 0) and ch("sys:ctrl:lights") == 0 and f > 3e5,
			string.format("lights switched off: %d; main thrust %.0f N", ch("sys:ctrl:lights"), f))
	else
		check("incapacitated", tIncap ~= nil and tIncap >= tCross and tIncap - tCross <= 120 + 25 and ch("sys:reasonlen") > 0 and ch("dgv:locked") == 1,
			string.format("crew %d, %.0f s after CO2 passed 4 kPa (120 s + one warp step), reason %d characters, locked %d",
				ch("sys:crew"), (tIncap or 0) - tCross, ch("sys:reasonlen"), ch("dgv:locked")))
		check("refused", math.abs(f) < 1 and not v:do_action("quickstart") and not v:set_channel("sys:ctrl:lights", 0) and ch("sys:ctrl:lights") == 1,
			string.format("main thrust %.0f N; quickstart and a switch refused (lights %d)", f, ch("sys:ctrl:lights")))
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
