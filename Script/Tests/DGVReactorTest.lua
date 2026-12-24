-- DeltaGlider V M4 task 2 (Scenarios/Tests/DGVReactorTest.scn): the pilot's reactor controls, wired into the ship.
-- RV in a 400 km orbit, running: the modes, the cross-feed, the emergency cooling's and the dump's hydrogen, the
-- manual drums and start, the scram inhibit's wear, the scram button, the strobes' own switch, and the hand-back
-- to automatic above 100 times.

local failed = false
local function log(s) oapi.write_log("DGVReactorTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local FULL = 2 * 1.6e5 -- [N] both main engines in vacuum

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("RV")
	local function ch(n) return v:get_channel(n) end
	local function set(c, x) if not v:set_channel("sys:ctrl:" .. c, x) then log("FAIL " .. c .. " refused"); failed = true end end
	local function both(c, x) set("rx1_" .. c, x); set("rx2_" .. c, x) end
	local function fz() return v:get_thrustvector().z end
	local function burn(t) v:set_thrustergrouplevel(THGROUP.MAIN, 1); proc.wait_simdt(t); local f = fz(); v:set_thrustergrouplevel(THGROUP.MAIN, 0); proc.wait_simdt(0.2); return f end
	local function prop() return v:get_propellantmass(v:get_propellanthandle(0)) end
	proc.wait_simdt(1)

	-- modes
	local auto = burn(1.5)
	both("mode", 3); local hot = burn(1.5)
	both("mode", 2); local power = burn(1.5)
	both("mode", 0); proc.wait_simdt(0.2); local cap, cold = ch("sys:rxcap:rx1"), burn(1.5)
	both("mode", 1); proc.wait_simdt(0.2)
	check("modes", auto > 0.2 * FULL and auto < 0.4 * FULL and hot > 0.99 * FULL and power == 0 and cold == 0 and math.abs(cap - 1500) < 1,
		string.format("thrust after 1.5 s: automatic %.0f pct, hot standby %.0f, power %.0f, cold standby %.0f (its electricity %.0f W)",
		100 * auto / FULL, 100 * hot / FULL, 100 * power / FULL, 100 * cold / FULL, cap))

	-- cross-feed
	v:set_channel("sys:node:rx1_core", 600); v:set_channel("sys:node:rx2_core", 400)
	proc.wait_simdt(5)
	local apart = ch("sys:node:rx1_core") - ch("sys:node:rx2_core")
	set("x_feed", 1); proc.wait_simdt(30)
	local joined = ch("sys:node:rx1_core") - ch("sys:node:rx2_core")
	set("x_feed", 0)
	check("cross-feed", apart > 170 and joined < 0.85 * apart, string.format("cores apart by %.0f K shut, %.0f K after 30 s open", apart, joined))

	-- emergency cooling, dump
	v:set_channel("sys:node:rx1_core", 650)
	local m0 = prop(); proc.wait_simdt(1); local rest = m0 - prop()
	m0 = prop(); local T0 = ch("sys:node:rx1_core")
	set("rx1_cool", 1); proc.wait_simdt(4); local flow = ch("sys:rxcool:rx1"); set("rx1_cool", 0); proc.wait_simdt(0.1)
	local used, T1 = m0 - prop(), ch("sys:node:rx1_core")
	check("cooling", rest == 0 and math.abs(flow - 1) < 0.05 and math.abs(used - 4) < 0.2 and T1 < T0 - 5,
		string.format("%.2f kg of hydrogen in 4 s (%.2f kg/s), core %.0f to %.0f K", used, flow, T0, T1))
	m0 = prop(); set("h2_dump", 1); proc.wait_simdt(5); set("h2_dump", 0); proc.wait_simdt(0.1); used = m0 - prop()
	m0 = prop(); proc.wait_simdt(1)
	check("dump", math.abs(used - 100) < 2 and prop() == m0, string.format("%.1f kg in 5 s (20 kg/s), then shut", used))

	-- strobes apart from the navigation lights
	set("lt_strobe", 0); proc.wait_simdt(0.1)
	check("strobes", ch("sys:load:lt_strobe") == 0 and ch("sys:load:lights") == 1, "off with the navigation lights on")
	set("lt_strobe", 1)

	-- manual drums: the power follows them, the thrust is at most theirs
	v:set_channel("sys:node:rx1_core", 500); v:set_channel("sys:node:rx2_core", 500)
	both("drums", 0.5); both("manual", 1); proc.wait_simdt(25)
	local flux, half = ch("sys:rxflux:rx1"), burn(6)
	check("drums", math.abs(flux - 0.5) < 0.02 and math.abs(half - 0.5 * FULL) < 0.03 * FULL,
		string.format("drums at 50 pct: neutron power %.0f pct, thrust %.0f pct", 100 * flux, 100 * half / FULL))

	-- fast time hands back
	oapi.set_tacc(100); proc.wait_frames(3); local at100 = ch("sys:ctrl:rx1_manual")
	oapi.set_tacc(1000); proc.wait_frames(3); local at1000 = ch("sys:ctrl:rx1_manual") + ch("sys:ctrl:rx2_manual")
	oapi.set_tacc(1); proc.wait_frames(2)
	check("fast time", at100 == 1 and at1000 == 0, string.format("manual at 100x %d, at 1000x %d", at100, at1000))

	-- scram inhibit: hot past the limit it runs on, and wears
	set("rx1_inhibit", 1); v:set_channel("sys:node:rx1_core", 850); v:set_channel("sys:node:rx2_core", 750)
	proc.wait_simdt(3)
	local st1, st2, core = ch("sys:rx:rx1"), ch("sys:rx:rx2"), ch("sys:rxcore:rx1")
	v:set_channel("sys:node:rx1_core", 500); set("rx1_inhibit", 0); proc.wait_simdt(2)
	local core2 = ch("sys:rxcore:rx1")
	check("inhibit", st1 == 2 and st2 == 3 and core < 0.9999 and core > 0.98 and core2 == core and ch("sys:rxcore:rx2") == 1,
		string.format("at 850 K rx1 inhibited: state %d, integrity %.4f (then %.4f); rx2 without, at 750 K: state %d (3: scrammed)", st1, core, core2, st2))

	-- the scram button, and a manual start in under half the time
	set("rx1_scram", 1); proc.wait_simdt(0.1); set("rx1_scram", 0); proc.wait_simdt(0.1)
	check("scram button", ch("sys:rx:rx1") == 3, string.format("state %d", ch("sys:rx:rx1")))
	v:set_channel("sys:node:rx1_core", 450)
	set("rx1", 0); proc.wait_simdt(0.2); set("rx1_mstart", 1); set("rx1_drums", 0.35); set("rx1", 1)
	local t0, limit = oapi.get_simtime(), 120
	oapi.set_tacc(10)
	while ch("sys:rx:rx1") ~= 2 and ch("sys:rx:rx1") ~= 3 and oapi.get_simtime() - t0 < limit do
		-- as a pilot would: a little more than holds it, opening as it climbs (0.35 .. 0.65 holds it steady)
		set("rx1_drums", math.min(1, 0.35 + 0.3 * (oapi.get_simtime() - t0) / 75 + 0.35)); proc.wait_frames(1)
	end
	oapi.set_tacc(1)
	local took = oapi.get_simtime() - t0
	check("manual start", ch("sys:rx:rx1") == 2 and took < 110, string.format("state %d after %.0f s (240 by itself)", ch("sys:rx:rx1"), took))
	set("rx1_mstart", 0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
