-- DeltaGlider V M3b (Scenarios/Tests/DGVLightsTest.scn): the ship's lights and the heat in the engines' throats.
-- DV in a 400 km orbit, running:
-- - the cabin light is on, the others off; each key switches its circuit, and its load draws power;
-- - the landing lamps light only with the gear down, the bay's lamps only with its doors open;
-- - without main bus B every lamp is dark, and lights again when power returns;
-- - a main engine's throat warms under thrust, the other's does not, and it cools afterwards.

local failed = false
local function log(s) oapi.write_log("DGVLightsTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local LAMPS = {"land", "dock", "flood", "area", "cabin", "bay", "well"}

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("DV")
	local function ch(n) return v:get_channel("dgv:" .. n) end
	local function lamps()
		local t, s = {}, {}
		for _, l in ipairs(LAMPS) do t[l] = ch("lamp:" .. l); s[#s + 1] = string.format("%s %.2f", l, t[l]) end
		return t, table.concat(s, ", ")
	end
	local function warp(t) oapi.set_tacc(10); proc.wait_simdt(t); oapi.set_tacc(1) end
	v:set_channel("dgv:gear", 0)
	warp(12)

	local t, s = lamps()
	check("start", t.cabin == 1 and t.land == 0 and t.dock == 0 and t.flood == 0 and t.area == 0 and t.bay == 0 and t.well == 0, s)

	-- ---- the switches (Ctrl+L landing, Alt+L docking, Ctrl+Alt+L floodlights, the area lights: here by their channels)
	for _, c in ipairs({"lt_land", "lt_dock", "lt_flood", "lt_area"}) do v:set_channel("sys:ctrl:" .. c, 1) end
	proc.wait_simdt(2)
	t, s = lamps()
	check("gear up", t.land == 0 and t.dock == 1 and t.flood == 1 and t.area == 1, s)
	v:set_channel("dgv:gear", 1); v:set_channel("dgv:bay", 1)
	warp(30)
	t, s = lamps()
	check("open", t.land == 1 and t.area == 1 and t.bay == 1 and t.well == 1, s)

	-- ---- no power, no light
	v:set_channel("sys:ctrl:rx2", 0); v:set_channel("sys:ctrl:tie_ab", 0); v:set_channel("sys:ctrl:tie_b_ess", 0)
	proc.wait_simdt(2)
	t, s = lamps()
	local dark = true
	for _, l in ipairs(LAMPS) do if t[l] ~= 0 then dark = false end end
	check("no power", dark, s)
	v:set_channel("sys:ctrl:tie_ab", 1)
	proc.wait_simdt(2)
	t, s = lamps()
	check("power back", t.land == 1 and t.cabin == 1 and t.dock == 1 and t.area == 1, s)

	-- ---- the throats: a short burn on the left engine alone (reactor 2 is off; longer would spin the ship apart),
	-- then both engines
	local l0, r0 = ch("throat_l"), ch("throat_r")
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(1)
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	local l1, r1 = ch("throat_l"), ch("throat_r")
	check("one engine", l0 < 300 and r0 < 300 and l1 > 350 and r1 < 300,
		string.format("K: left %.0f, right %.0f; after 1 s %.0f, %.0f", l0, r0, l1, r1))
	v:do_action("quickstart")
	proc.wait_simdt(1)
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(20)
	local l2, r2 = ch("throat_l"), ch("throat_r")
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_simdt(20)
	local l3 = ch("throat_l")
	warp(200)
	local l4 = ch("throat_l")
	check("throats", l2 > 850 and l2 <= 950 and r2 > 850 and l3 < l2 - 200 and l3 > 600 and l4 < 300,
		string.format("K: 20 s of thrust %.0f, %.0f; 20 s after %.0f; 220 s after %.0f", l2, r2, l3, l4))

	log(failed and "FAILED" or "ALL PASSED")
	oapi.exit(failed and 1 or 0)
end
main()
