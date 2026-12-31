-- The DeltaGlider V's warp drive (Scenarios/Tests/DGVRingTest.scn).
-- WA in orbit: the ring unfolds, stops and goes on; meanwhile main, hover and retro engines, bay doors and radiator are
-- locked and the RCS is not; it charges from the reactors. WF, unfolded and charged: its field comes up and moves nothing;
-- a part of the ship breaks off: the field falls, the ring still folds; then the drive is gone and the engines are free.
-- WD, unfolded, takes no ship at its port; WE, folded, does, and then does not unfold. WG stands on the runway: not there.
-- Then WA folds, and is saved on the way for DGVRingLoadTest.
local failed = false
local function log(s) oapi.write_log("DGVRingTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, e) return math.abs(a - b) <= e end
local function ch(v, n) return v:get_channel(n) or -1 end
local STOWED, DEPLOYING, DEPLOYED, CHARGING, READY, FIELD, COLLAPSING, FAULT, FOLDING, STOPPED = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9
local function state(v) return ch(v, "dgv:warp:state") end
local function way(v) return ch(v, "dgv:warp:way") end
local function focus(v) oapi.set_focusobject(v:get_handle()); proc.wait_simdt(0.5) end

-- v2 nose to nose with v1, their ports 3 m apart, closing
local PORT = {x = 0, y = 0.0, z = 0}
local function approach(v1, v2, speed)
	local R = v1:get_rotationmatrix()
	local T = {m11 = -1, m12 = 0, m13 = 0, m21 = 0, m22 = 1, m23 = 0, m31 = 0, m32 = 0, m33 = -1}
	local R2 = mat.mmul(R, T)
	local s1, st = v1:get_status(2), v2:get_status(2)
	st.rpos = vec.sub(vec.add(vec.add(s1.rpos, mat.mul(R, PORT)), mat.mul(R, {x = 0, y = 0, z = 3})), mat.mul(R2, PORT))
	st.rvel = vec.add(s1.rvel, mat.mul(R, {x = 0, y = 0, z = -speed}))
	st.arot = {x = math.atan2(R2.m23, R2.m33), y = -math.asin(R2.m13), z = math.atan2(R2.m12, R2.m11)}
	st.vrot = {x = 0, y = 0, z = 0}
	v2:defset_status(st)
end
local function docked(v) return v:get_dockstatus(v:get_dockhandle(0)) ~= nil and v:get_dockstatus(v:get_dockhandle(0)) ~= 0 end
local function thrust(v, group)                    -- [N] this group gives, wide open
	v:set_thrustergrouplevel(group, 1)
	proc.wait_simdt(6)                               -- (the reactors take 5 s to full thrust)
	local t = vec.length(v:get_thrustvector())
	v:set_thrustergrouplevel(group, 0)
	proc.wait_simdt(0.1)
	return t
end

local function main()
	local A, F, D, D2, E, E2, G = vessel.get_interface("WA"), vessel.get_interface("WF"), vessel.get_interface("WD"), vessel.get_interface("WD2"),
		vessel.get_interface("WE"), vessel.get_interface("WE2"), vessel.get_interface("WG")
	proc.wait_frames(3)
	PORT = D:get_dockparams(D:get_dockhandle(0))
	approach(D, D2, 0.2)
	approach(E, E2, 0.2)
	proc.wait_simdt(0.5)
	check("mass", near(ch(A, "dgv:payload"), 4900, 0.5) and near(vessel.get_interface("WA-warp_drive"):get_mass(), 4900, 0.5), "4900 kg in the bay")
	check("stowed", state(A) == STOWED and way(A) == 0, "folded")
	check("not released", not A:do_action("arm:1") and not A:do_action("release:1") and ch(A, "dgv:payloads") == 1, "fixed to the ship")
	check("charge stowed", not A:set_channel("sys:ctrl:wd_charge", 1) and not A:set_channel("sys:ctrl:wd_field", 1), "neither charge nor field while folded")

	-- out
	A:set_thrustergrouplevel(THGROUP.MAIN, 0.2)
	proc.wait_frames(2)
	check("engines on", not A:set_channel("sys:ctrl:wd_unfold", 1) and way(A) == 0, "not with the engines running")
	A:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_frames(2)
	A:set_channel("dgv:rcover", 1)                    -- (the retro doors: open, so that only the drive is in the retros' way)
	check("unfold", A:do_action("toggle:wd_unfold"), "ordered")
	proc.wait_simdt(10)
	check("on its way", state(A) == DEPLOYING and near(way(A), 10 / 134, 0.002), string.format("%.4f after 10 s", way(A)))
	local m, h, r = thrust(A, THGROUP.MAIN), thrust(A, THGROUP.HOVER), thrust(A, THGROUP.RETRO)
	check("engines locked", m == 0 and h == 0 and r == 0, string.format("main %.0f N, hover %.0f N, retro %.0f N", m, h, r))
	local w0 = A:get_angvel().x
	A:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 1); proc.wait_simdt(0.5); A:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0)
	check("rcs", math.abs(A:get_angvel().x - w0) > 0.002, string.format("the RCS turns the ship: %.4f rad/s", A:get_angvel().x - w0))
	check("doors held", not A:set_channel("dgv:bay", 0) and not A:set_channel("dgv:radiator", 0) and not A:do_action("toggle:rad_switch"), "bay doors and radiator refuse")
	proc.wait_simdt(1)
	check("doors open", ch(A, "dgv:bay") == 1 and ch(A, "dgv:radiator") == 1, "and stay")
	check("hold", A:do_action("toggle:wd_unfold"), "the same key stops it")
	proc.wait_frames(2)
	local at = way(A)
	proc.wait_simdt(3)
	check("stopped", state(A) == STOPPED and way(A) == at and at > 0.2, string.format("at %.4f", way(A)))
	A:do_action("toggle:wd_unfold"); proc.wait_simdt(2)
	check("back", state(A) == FOLDING and near(way(A), at - 2 / 134, 0.002), string.format("the next press sends it back: %.4f", way(A)))
	A:set_channel("sys:ctrl:wd_unfold", 1)

	-- the port of an unfolded ship takes nobody
	check("docking", not docked(D) and docked(E), string.format("unfolded: %s; folded: %s", docked(D) and "docked" or "refused", docked(E) and "docked" or "refused"))
	focus(E)
	check("docked", not E:set_channel("sys:ctrl:wd_unfold", 1) and way(E) == 0, "does not unfold while docked")
	focus(G)
	check("ground", not G:set_channel("sys:ctrl:wd_unfold", 1) and way(G) == 0, "does not unfold on the ground")

	-- the field, and damage
	focus(F)
	check("ready", state(F) == READY and near(ch(F, "dgv:warp:energy"), 1, 1e-6), "unfolded and charged as the scenario says")
	local sma = F:get_elements().a
	check("field", F:do_action("toggle:wd_field"), "ordered")
	proc.wait_simdt(10)
	check("rises", state(F) == FIELD and near(ch(F, "dgv:warp:field"), 0.5, 0.01), string.format("%.3f after 10 s", ch(F, "dgv:warp:field")))
	proc.wait_simdt(11)
	check("up", ch(F, "dgv:warp:field") == 1 and near(F:get_elements().a, sma, 60), string.format("the orbit's semi-major axis changed by %.1f m", F:get_elements().a - sma))
	local n = 0
	while n < 200 and F:get_partinfo(n + 1) and F:get_partinfo(n + 1).name ~= "right fin" do n = n + 1 end
	check("break", F:break_part(n + 1, 0.5) > 0, "the right fin breaks off")
	proc.wait_simdt(0.5)
	check("fault", state(F) == FAULT and ch(F, "sys:alert:WARP_DRIVE") > 0 and ch(F, "sys:ctrl:wd_field") == 0, "an alert, and the field falls")
	proc.wait_simdt(4)
	check("field down", ch(F, "dgv:warp:field") == 0 and way(F) == 1 and not F:set_channel("sys:ctrl:wd_field", 1), "gone in 4 s, and stays down")
	check("folds", F:set_channel("sys:ctrl:wd_unfold", 0), "the ring still folds")
	proc.wait_simdt(3)
	check("folding", state(F) == FOLDING and way(F) < 0.98, string.format("%.3f", way(F)))
	oapi.del_vessel("WF-warp_drive")
	proc.wait_simdt(0.5)
	F:set_channel("dgv:rcover", 1)
	proc.wait_simdt(12)
	local t, h2, r2 = thrust(F, THGROUP.MAIN), thrust(F, THGROUP.HOVER), thrust(F, THGROUP.RETRO)
	check("lost", state(F) == STOWED and ch(F, "dgv:payloads") == 0 and ch(F, "dgv:warp:energy") == 0 and t > 1e5 and h2 > 1e4 and r2 > 1e4,
		string.format("the drive gone: nothing locked, main engines give %.0f kN, hover %.0f kN, retro %.0f kN", t / 1000, h2 / 1000, r2 / 1000))

	-- WA: unfolded by now (it goes on while another ship is flown); the reactors charge it
	focus(A)
	local t0 = oapi.get_simtime()
	while way(A) < 1 and oapi.get_simtime() - t0 < 165 do proc.wait_frames(1) end
	proc.wait_frames(2)
	check("open", state(A) == DEPLOYED and way(A) == 1, "the ring is closed")
	check("field early", not A:set_channel("sys:ctrl:wd_field", 1), "no field without a charge")
	check("charge", A:do_action("toggle:wd_charge"), "ordered")
	proc.wait_simdt(1)
	local e0, rx0 = ch(A, "sys:acc:warp"), ch(A, "sys:rxout:rx1") + ch(A, "sys:rxout:rx2")
	proc.wait_simdt(10)
	local got = (ch(A, "sys:acc:warp") - e0) * 100e6 / 10
	check("charging", state(A) == CHARGING and near(got, 19000, 100) and near(ch(A, "sys:accfeed:warp"), 20000, 1) and rx0 > 20000,
		string.format("%.0f W stored of %.0f W, the reactors give %.0f W", got, ch(A, "sys:accfeed:warp"), rx0))
	A:set_channel("sys:ctrl:rx1", 0); A:set_channel("sys:ctrl:rx2", 0)
	proc.wait_simdt(1)
	local e1 = ch(A, "sys:acc:warp")
	proc.wait_simdt(3)
	check("no reactors", ch(A, "sys:acc:warp") == e1 and state(A) == DEPLOYED, "reactors off: nothing goes in, not from the battery")

	-- back, saved on the way
	check("fold", A:do_action("toggle:wd_unfold"), "ordered")
	proc.wait_simdt(20)
	check("folding", state(A) == FOLDING and near(way(A), 1 - 20 / 134, 0.003), string.format("%.4f", way(A)))
	check("save", oapi.savescenario("Tests/DGVRingRoundtrip", "Saved by DGVRingTest"), "scenario saved")
	local f = io.open("DGVRing.values", "w")
	f:write(string.format("%.6f %.9f\n", way(A), ch(A, "sys:acc:warp"))); f:close()
	local fn = "Scenarios/Tests/DGVRingRoundtrip.scn"
	f = io.open(fn); local s = f:read("*a"); f:close()
	local k
	s, k = s:gsub("Script Tests/DGVRingTest", "Script Tests/DGVRingLoadTest", 1)
	f = io.open(fn, "w"); f:write(s); f:close()
	check("lines", k == 1 and s:find("WARPDRIVE 0.8", 1, true) ~= nil and s:find("RING 0.8", 1, true) ~= nil, "WARPDRIVE and RING lines written")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
