-- DeltaGlider V M5 task 3 (Scenarios/Tests/DGVPayloadTest.scn): payloads as attached vessels.
-- PA stands on the SLF: the load changes only with the bay doors open; its mass and centre of mass follow; a moved
-- payload is the same vessel; taken off, the ship is as it was. PB, in orbit, was given its load by a PAYLOAD line:
-- its engines push the whole mass. PC's line is not possible: its bay stays empty.
-- Then the scenario is saved for DGVPayloadLoadTest.
local failed = false
local function log(s) oapi.write_log("DGVPayloadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, e) return math.abs(a - b) <= e end
local function ch(v, n) return v:get_channel(n) end

local function main()
	proc.wait_frames(3)
	local A, B, C = vessel.get_interface("PA"), vessel.get_interface("PB"), vessel.get_interface("PC")
	local n0 = vessel.get_count()
	local m0, cg0 = A:get_mass(), ch(A, "dgv:cg")
	local own = 0.5 * 12900 + 600
	local ship = 8580 * -1.751 + (m0 - own - 8580) * 0.541 + own * -0.838         -- (DgvHull.h MASS_*)
	check("empty", ch(A, "dgv:payloads") == 0 and near(m0, 11000 + own, 1) and near(cg0, ship / m0, 0.002),
		string.format("no payload: %.1f kg, centre of mass at %.4f", m0, cg0))
	check("doors shut", not A:do_action("payload:crate_small 0") and ch(A, "dgv:payloads") == 0, "nothing loaded with the bay doors shut")
	A:set_channel("dgv:bay", 1)
	local t0 = oapi.get_simtime()
	while ch(A, "dgv:bay") < 1 and oapi.get_simtime() - t0 < 60 do proc.wait_frames(1) end
	check("wrong", not A:do_action("payload:crate_small 0 satellite 0") and not A:do_action("payload:nothing 1") and ch(A, "dgv:payloads") == 0, "two in one place, an unknown one: refused")

	-- loaded
	check("load", A:do_action("payload:living_module 0 supply_pack 3"), "living module and supply pack")
	proc.wait_frames(3)
	local m1, cg1 = A:get_mass(), ch(A, "dgv:cg")
	local want = (ship + 1400 * (2.9 - 1.5) + 300 * (2.9 - 3.5)) / (m0 + 1700)
	check("mass", near(m1, m0 + 1700, 1) and near(cg1, want, 0.002) and ch(A, "dgv:payload") == 1700,
		string.format("%.1f kg more, centre of mass from %.3f to %.3f (%.3f)", m1 - m0, cg0, cg1, want))
	check("vessels", vessel.get_count() == n0 + 2, (vessel.get_count() - n0) .. " vessels more")
	local mod, pack = vessel.get_interface("PA-living_module"), vessel.get_interface("PA-supply_pack")
	check("names", mod ~= nil and pack ~= nil and near(mod:get_mass(), 1400, 0.1), "the living module weighs its 1400 kg")
	local function at(v) return A:global2local(oapi.get_globalpos(v:get_handle())) end
	local p = at(mod)
	check("place", near(p.x, 0, 0.01) and near(p.y, 0.31, 0.01) and near(p.z, 1.4, 0.01), string.format("module at %.2f %.2f %.2f", p.x, p.y, p.z))
	proc.wait_simdt(5)
	check("stands", A:get_groundcontact() and A:get_groundspeed() < 0.05, string.format("the ship stands (%.3f m/s)", A:get_groundspeed()))

	check("module", ch(A, "sys:ctrl:module") == 1 and ch(A, "sys:load:module_env") == 1 and near(ch(A, "dgv:supplies"), 46, 0.1),
		string.format("its air joined and its fan powered; supplies for %.1f days", ch(A, "dgv:supplies")))

	-- moved and changed: the pack goes back a metre, the module off, a crate on
	check("change", A:do_action("payload:crate_small 0 supply_pack 4"), "another load")
	proc.wait_frames(3)
	local q = at(vessel.get_interface("PA-supply_pack"))
	check("moved", vessel.get_count() == n0 + 2 and vessel.get_interface("PA-living_module") == nil and vessel.get_interface("PA-supply_pack-2") == nil
		and near(q.z, 2.9 - 4.5, 0.01), string.format("the same supply pack, now at z %.2f; the module is gone", q.z))
	check("empty again", A:do_action("payload:EMPTY"), "all off")
	proc.wait_frames(3)
	check("as before", vessel.get_count() == n0 and near(A:get_mass(), m0, 0.5) and near(ch(A, "dgv:cg"), cg0, 0.001) and ch(A, "sys:ctrl:module") == 0,
		string.format("%.1f kg, centre of mass at %.4f", A:get_mass(), ch(A, "dgv:cg")))

	-- in orbit: from the scenario's line, and its mass is pushed
	local tank, crate = vessel.get_interface("PB-hydrogen_tank"), vessel.get_interface("PB-crate_small")
	check("from the line", tank ~= nil and crate ~= nil and near(B:get_mass(), 11000 + own + 2650, 5),
		string.format("tank and crate made; %.0f kg", B:get_mass()))
	local left = 2100 - (2650 - ch(B, "dgv:payload"))
	check("feeds", left < 2100 and near(tank:get_mass(), 200 + left, 0.2) and near(B:get_propellantmass(B:get_propellanthandle(0)), 6450 + 2100 - left, 0.5),
		string.format("the tank's hydrogen runs into the ship's: %.0f kg left in it", left))
	check("bad line", ch(C, "dgv:payloads") == 0 and vessel.get_interface("PC-living_module") == nil, "a living module at section 1: the bay stays empty")
	check("in flight", not B:do_action("payload:EMPTY") and ch(B, "dgv:payloads") == 2, "the load does not change in flight")
	local earth = oapi.get_objhandle("Earth")
	local function push(v)                        -- the acceleration along the nose [m/s2]: flown, and from thrust, weight and mass
		oapi.set_focusobject(v:get_handle())
		proc.wait_simdt(1)
		v:set_thrustergrouplevel(THGROUP.MAIN, 1)
		proc.wait_simdt(8)
		local function rel() return vec.sub(oapi.get_globalvel(v:get_handle()), oapi.get_globalvel(earth)) end
		local function now() return (v:get_thrustvector().z + v:get_weightvector().z) / v:get_mass() end
		local v0, t0, sum, n = rel(), oapi.get_simtime(), 0, 0
		while oapi.get_simtime() - t0 < 2 do sum, n = sum + now(), n + 1; proc.wait_frames(1) end
		local z = vec.unit(vec.sub(v:local2global({x=0, y=0, z=1000}), v:local2global({x=0, y=0, z=0})))
		local a = vec.dotp(vec.sub(rel(), v0), z) / (oapi.get_simtime() - t0)
		local f = v:get_thrustvector().z
		v:set_thrustergrouplevel(THGROUP.MAIN, 0)
		return a, sum / n, f, math.abs(v:get_angvel().x)
	end
	local aB, wB, fB, pB = push(B)
	local aC, wC, fC, pC = push(C)
	check("thrust", math.abs(aB / wB - 1) < 0.005 and math.abs(aC / wC - 1) < 0.005 and aC / aB > 1.1 and math.abs(fB / fC - 1) < 0.01,
		string.format("with 2650 kg %.3f m/s2 (thrust over mass %.3f), without %.3f (%.3f)", aB, wB, aC, wC))
	check("straight", pB < 0.002 and pC < 0.002, string.format("10 s of main engines, hands off: turning at %.4f and %.4f rad/s in pitch", pB, pC))
	local z0 = B:global2local(oapi.get_globalpos(tank:get_handle()))
	check("rides along", near(z0.z, 2.9 - 1, 0.01), "the tank stays in its place under thrust")

	check("load to save", A:do_action("payload:living_module 0 satellite 3"), "PA loaded again")
	proc.wait_frames(3)
	-- the module by night: the table goes, the beds come down (12 s)
	local home = vessel.get_interface("PA-living_module")
	local day = ch(home, "dgv:night")
	A:set_channel("sys:ctrl:mod_night", 1)
	proc.wait_simdt(5)
	local mid = ch(home, "dgv:night")
	proc.wait_simdt(9)
	check("beds", day == 0 and mid > 0.3 and mid < 0.6 and ch(home, "dgv:night") == 1, string.format("day %.2f, after 5 s %.2f, then %.2f", day, mid, ch(home, "dgv:night")))
	check("save", oapi.savescenario("Tests/DGVPayloadRoundtrip", "Saved by DGVPayloadTest"), "scenario saved")
	local fn = "Scenarios/Tests/DGVPayloadRoundtrip.scn"
	local f = io.open(fn); local s = f:read("*a"); f:close()
	local n
	s, n = s:gsub("Script Tests/DGVPayloadTest", "Script Tests/DGVPayloadLoadTest", 1)
	f = io.open(fn, "w"); f:write(s); f:close()
	check("lines", n == 1 and s:find("PAYLOAD living_module 0 satellite 3", 1, true) ~= nil, "PAYLOAD line written")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
