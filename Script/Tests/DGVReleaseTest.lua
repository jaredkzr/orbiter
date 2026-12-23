-- DeltaGlider V M5 task 6 (Scenarios/Tests/DGVReleaseTest.scn): release from the bay in orbit. Refused unless armed, with
-- bay power and the doors open; the payload leaves straight up at the springs' speed, the ship takes the recoil, nothing
-- turns; the other keys keep their numbers. RB: the living module stays.
local failed = false
local function log(s) oapi.write_log("DGVReleaseTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, e) return math.abs(a - b) <= e end
local function vel(v) return oapi.get_globalvel(v:get_handle()) end

local function main()
	proc.wait_frames(3)
	local A, B = vessel.get_interface("RA"), vessel.get_interface("RB")
	local function n() return A:get_channel("dgv:payloads") end
	local function armed(k) return A:get_channel("sys:ctrl:cargo_arm" .. k) end
	check("no power", not A:do_action("arm:2") and armed(2) == 0, "not armed without bay power")
	A:set_channel("sys:ctrl:bay_power", 1)
	proc.wait_simdt(1)
	check("arm", A:do_action("arm:2") and armed(2) == 1 and not A:do_action("arm:4"), "satellite armed; nothing in slot 4")
	check("doors shut", not A:do_action("release:2") and n() == 3, "refused with the doors shut")
	A:set_channel("dgv:bay", 1)
	local t0 = oapi.get_simtime()
	while A:get_channel("dgv:bay") < 1 and oapi.get_simtime() - t0 < 60 do proc.wait_frames(1) end
	check("not armed", not A:do_action("release:1") and n() == 3, "an unarmed key does nothing")

	local function release(key, name, mass)
		local p = vessel.get_interface("RA-" .. name)
		local at0 = A:global2local(oapi.get_globalpos(p:get_handle()))
		local m0, v0 = A:get_mass(), vel(A)
		local ok = A:do_action("release:" .. key)
		proc.wait_frames(2)
		local rel = vec.sub(vel(p), vel(A))
		check(name .. " leaves", ok and p:get_attachmentstatus(p:get_attachmenthandle(true, 0)) == nil and near(vec.length(rel), 0.3 * (1 + mass / (m0 - mass)), 0.005) and near(A:get_mass(), m0 - mass, 1),
			string.format("at %.3f m/s, the ship %.0f kg lighter", vec.length(rel), m0 - A:get_mass()))
		t0 = oapi.get_simtime()
		local side, turn = 0, 0
		while oapi.get_simtime() - t0 < 20 do
			local q = A:global2local(oapi.get_globalpos(p:get_handle()))
			side = math.max(side, math.abs(q.x - at0.x), math.abs(q.z - at0.z))
			turn = math.max(turn, vec.length(A:get_angvel()), vec.length(p:get_angvel()))
			proc.wait_frames(1)
		end
		local q = A:global2local(oapi.get_globalpos(p:get_handle()))
		check(name .. " clear", q.y - at0.y > 5.5 and side < 0.05 and turn < 1e-3, string.format("%.1f m up after 20 s, %.3f m aside, turning at most %.5f rad/s", q.y - at0.y, side, turn))
	end
	release(2, "satellite", 600)
	check("keys", n() == 2 and armed(2) == 0 and not A:do_action("arm:2"), "slot 2 is empty and disarmed")
	A:do_action("arm:3"); A:do_action("arm:1")
	release(3, "crate_medium", 800)
	A:set_channel("sys:ctrl:bay_power", 0)
	proc.wait_simdt(1)
	check("power off", armed(1) == 0 and not A:do_action("release:1") and n() == 1, "without bay power it is disarmed")

	oapi.set_focusobject(B:get_handle())
	B:set_channel("sys:ctrl:bay_power", 1)
	proc.wait_simdt(1)
	check("fixed", not B:do_action("arm:1") and not B:do_action("release:1") and B:get_channel("dgv:payloads") == 2, "the living module stays")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
