-- DeltaGlider V M2 task 6 (Scenarios/Tests/DGVQuickStartTest.scn): quick start, and the cold-and-dark start by switches.
-- QV on the Cape's SLF, cold and dark (SYS PRESET cold):
-- - everything off; the quickstart action: all buses powered, both reactors on, no alerts 10 s later;
-- - the cold action: dark again; then the start in Doc/DeltaGliderV.md's order (battery, ties, avionics and
--   instruments, life support, reactor pump, reactors; valves and hydraulics once the reactors are on): within the
--   reactors' 240 s start the same state, no alerts.

local failed = false
local function log(s) oapi.write_log("DGVQuickStartTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("QV")
	local function ch(n) return v:get_channel(n) end
	local function state()
		return string.format("buses A %d B %d ESS %d, reactors %d/%d, alerts %d, battery %.2f", ch("sys:bus:main_a"), ch("sys:bus:main_b"),
			ch("sys:bus:ess"), ch("sys:rx:rx1"), ch("sys:rx:rx2"), ch("sys:alerts"), ch("sys:bat:bat"))
	end
	local function running() return ch("sys:bus:main_a") == 1 and ch("sys:bus:main_b") == 1 and ch("sys:bus:ess") == 1 and
		ch("sys:rx:rx1") == 2 and ch("sys:rx:rx2") == 2 and ch("sys:alerts") == 0 end
	proc.wait_simdt(1)
	check("cold", ch("sys:bus:ess") == 0 and ch("sys:rx:rx1") == 0 and ch("sys:rx:rx2") == 0, state())
	check("quickstart", v:do_action("quickstart"), "ran")
	proc.wait_simdt(10)
	check("running", running(), state())

	check("cold again", v:do_action("cold"), "ran")
	proc.wait_simdt(2)
	check("dark", ch("sys:bus:ess") == 0 and ch("sys:rx:rx1") == 0, state())

	local function set(list) for _, id in ipairs(list) do
		if not v:set_channel("sys:ctrl:" .. id, 1) then log("FAIL switch " .. id .. " refused"); failed = true end
		proc.wait_simdt(0.5)
	end end
	set({"bat", "tie_a_ess", "tie_b_ess", "tie_ab"})
	set({"avionics", "hud", "mfd_l", "mfd_r"})
	set({"o2_reg", "scrubber", "cab_pump", "cabin_heater", "lights"})
	set({"rx_pump", "rx1", "rx2"})
	local t0 = oapi.get_simtime()
	proc.wait_simdt(5)
	check("starting", ch("sys:rx:rx1") == 1 and ch("sys:rx:rx2") == 1 and ch("sys:alert:RX_START:rx1") == 1, state())
	oapi.set_tacc(10)
	while oapi.get_simtime() - t0 < 300 and not (ch("sys:rx:rx1") == 2 and ch("sys:rx:rx2") == 2) do proc.wait_frames(1) end
	oapi.set_tacc(1)
	local took = oapi.get_simtime() - t0
	set({"main_valves", "aux_valves", "rcs_valves", "hydraulics"})
	proc.wait_simdt(2)
	check("by switches", running() and took <= 245, string.format("reactors on %.0f s after their switches (start time 240); %s", took, state()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
