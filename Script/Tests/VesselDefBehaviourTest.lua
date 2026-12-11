-- A vessel definition's behaviour (Scenarios/Tests/VesselDefBehaviourTest.scn):
-- keys run animations and switches, channels drive the touchdown set, drag,
-- lights and docking; old lines are read; the state is saved mid-animation.

local failed = false
local function log(s) oapi.write_log("VesselDefBehaviourTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, tol) return a and b and math.abs(a - b) <= tol end
local function ch(v, name) return v:get_channel(name) end
local function key(k, ...) oapi.simulatebufferedkey(k, ...); proc.wait_frames(2) end
local function tdy(v) return v:get_touchdownpoints(0).pos.y end
local function gearDrag(v) return v:get_dragelementinfo(0).value end

-- the distance between two vessels' first docking ports
local function portGap(a, b)
	local pa = a:local2global((a:get_dockparams(a:get_dockhandle(0))))
	local pb = b:local2global((b:get_dockparams(b:get_dockhandle(0))))
	return vec.length(vec.sub(pa, pb))
end

local function main()
	local gl = vessel.get_interface("GL")
	proc.wait_frames(2)

	-- ---- old lines: a module's GEAR line, an ANIM line by index
	local leg = vessel.get_interface("LEG")
	check("legacy", ch(leg, "anim:gear") < 0.5 and ch(leg, "anim:gear") > 0.45, string.format("GEAR 0.5 -0.15: the gear was half-way and going up (%.4f)", ch(leg, "anim:gear")))
	check("legacy", ch(leg, "anim:airbrake") == 1, "ANIM 2 1.0 OPEN: the third animation (airbrake) open")

	-- ---- docking: a closed nose cone does not capture (and is solid);
	-- open ones dock
	local da, db, dc, dd = vessel.get_interface("DA"), vessel.get_interface("DB"), vessel.get_interface("DC"), vessel.get_interface("DD")
	local gapab, gapcd = portGap(da, db), portGap(dc, dd)
	check("dock", near(gapab, 1.2, 0.01) and near(gapcd, 1.2, 0.01), string.format("port gaps at the start: DA-DB %.3f m, DC-DD %.3f m", gapab, gapcd))
	check("dock", ch(da, "anim:nosecone") == 0 and ch(db, "anim:nosecone") == 1 and ch(dc, "anim:nosecone") == 1, "DA's nose cone closed, the others open")
	local docked_cd, docked_ab, mingap = false, false, gapab
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 20 do
		proc.wait_frames(1)
		if dc:get_dockstatus(dc:get_dockhandle(0)) then docked_cd = true end
		if da:get_dockstatus(da:get_dockhandle(0)) then docked_ab = true end
		mingap = math.min(mingap, portGap(da, db))
	end
	check("dock", docked_cd, "DC and DD (nose cones open) dock")
	local gapend = portGap(da, db)
	check("dock", not docked_ab and mingap > 1.1 and mingap < gapab - 0.03 and gapend > mingap + 0.1,
		string.format("DA (nose cone closed) does not dock with DB: the noses meet (ports %.3f m apart at the closest, the nose tips' length) and part (%.3f m)", mingap, gapend))
	check("dock", ch(dc, "dock:nose") == 1 and ch(da, "dock:nose") == 0, "the dock channel says so")

	-- ---- channels at the start: gear down (start 1), the wheels' touchdown set
	check("start", ch(gl, "anim:gear") == 1 and ch(gl, "anim:nosecone") == 0 and ch(gl, "switch:nav") == 0,
		string.format("gear %s, nose cone %s, nav %s", tostring(ch(gl, "anim:gear")), tostring(ch(gl, "anim:nosecone")), tostring(ch(gl, "switch:nav"))))
	check("start", near(tdy(gl), -2.57, 1e-9), string.format("touchdown set: wheels (first point y %.3f)", tdy(gl)))
	check("start", near(gearDrag(gl), 1, 1e-12), string.format("gear drag element at %.3f", gearDrag(gl)))
	check("channels", ch(gl, "landed") == 0 and ch(gl, "tank:main") == 1 and ch(gl, "group:main") == 0 and ch(gl, "nosuch:x") == nil,
		"flight values, tanks, groups; nil for an unknown name")

	-- ---- the gear by its key: up (closing, ~6.7 s), then down again
	key(OAPI_KEY.G)
	local g1 = ch(gl, "anim:gear")
	check("gear key", g1 < 1, string.format("G: the gear moves up (%.4f)", g1))
	-- lights by their keys: nav on, the landing light (off -> docking -> landing)
	key(OAPI_KEY.N, OAPI_KEY.LCONTROL)
	key(OAPI_KEY.L, OAPI_KEY.LCONTROL)
	key(OAPI_KEY.L, OAPI_KEY.LCONTROL)
	check("switches", ch(gl, "switch:nav") == 1 and ch(gl, "switch:landing") == 2,
		string.format("Ctrl+N: nav %s; Ctrl+L twice: landing light position %s", tostring(ch(gl, "switch:nav")), tostring(ch(gl, "switch:landing"))))
	local dock_l, land_l = gl:get_lightemitter(1), gl:get_lightemitter(2)
	check("lights", land_l:is_active() and not dock_l:is_active(), "the landing light is on, the docking light off")
	-- the engine glow follows the main engines
	gl:set_thrustergrouplevel(THGROUP.MAIN, 0.5)
	proc.wait_frames(2)
	local glow = gl:get_lightemitter(0):get_intensity()
	gl:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check("lights", near(glow, 0.5, 1e-6), string.format("engine glow intensity %.3f with the main engines at 0.5", glow))

	-- save mid-animation (the gear going up)
	proc.wait_simdt(2.5)
	local gsave = ch(gl, "anim:gear")
	check("save", oapi.savescenario("Tests/VdefBehaviourRoundtrip", "Saved by VesselDefBehaviourTest"), string.format("scenario saved with the gear at %.4f", gsave))
	check("mid", gsave > 0.2 and gsave < 0.8, string.format("the gear is mid-way (%.4f)", gsave))
	check("mid", near(gearDrag(gl), gsave, 1e-9), string.format("the gear's drag follows it (%.4f)", gearDrag(gl)))
	-- the exporter: animations with the mesh's group labels, states as at export
	local ok, notes = gl:export_def("VdefBehaviourExport.def")
	local fe = io.open("VdefBehaviourExport.def")
	local ex = fe and fe:read("*a") or ""
	if fe then fe:close() end
	check("export", ok and ex:find('"NWheelStrut1"') ~= nil and ex:find('"NConeTL1"') ~= nil, "groups exported by LABEL")
	check("export", ex:find('"start": 0%.5') ~= nil, "the gear's state at export as its start")

	proc.wait_simdt(5)
	check("gear up", ch(gl, "anim:gear") == 0, string.format("the gear is up (%.4f)", ch(gl, "anim:gear")))
	check("gear up", near(tdy(gl), -1.5, 1e-9) and gearDrag(gl) == 0, string.format("belly touchdown set (first point y %.3f), no gear drag", tdy(gl)))
	key(OAPI_KEY.G)
	proc.wait_simdt(7)
	check("gear down", ch(gl, "anim:gear") == 1 and near(tdy(gl), -2.57, 1e-9), "G again: the gear is down, the wheels' touchdown set")

	-- ---- airbrake: B out, Ctrl+B in
	key(OAPI_KEY.B)
	proc.wait_simdt(3.5)
	local ab = ch(gl, "anim:airbrake")
	key(OAPI_KEY.B, OAPI_KEY.LCONTROL)
	proc.wait_simdt(3.5)
	check("airbrake", ab == 1 and ch(gl, "anim:airbrake") == 0, string.format("B: out (%.3f); Ctrl+B: in (%.3f)", ab, ch(gl, "anim:airbrake")))
	check("airbrake", near(gl:get_dragelementinfo(2).value, 0, 1e-12), "the airbrake's drag follows it")

	-- ---- the API: actions by id, channels set
	check("api", gl:do_action("nosecone") and ch(gl, "anim:nosecone") == 0, "do_action runs an action")
	proc.wait_frames(3)
	check("api", ch(gl, "anim:nosecone") > 0, "the nose cone opens")
	check("api", gl:set_channel("anim:nosecone", 0) and gl:set_channel("switch:nav", 0) and ch(gl, "switch:nav") == 0, "set_channel")
	check("api", not gl:do_action("nosuch") and not gl:set_channel("landed", 1), "an unknown action, a read-only channel: refused")

	-- ---- a class with neither a definition nor a cfg: a plain vessel
	local ghost = vessel.get_interface("GHOST")
	check("missing class", ghost ~= nil and ghost:get_channel("anim:gear") == nil, "GHOST exists (a plain vessel; the error is logged)")

	-- ---- the load test's scenario (in the build tree)
	local fn = "Scenarios/Tests/VdefBehaviourRoundtrip.scn"
	local fi = io.open(fn)
	local s = fi:read("*a")
	fi:close()
	local block = (s:match("\nGL:DGDef\n(.-\n)END\n") or "")
	log("GL's lines:\n" .. block)
	check("save", block:find("  ANIM gear 0%.%d+ CLOSING\n") ~= nil, "ANIM gear ... CLOSING written")
	check("save", block:find("  SWITCH nav 1\n") ~= nil and block:find("  SWITCH landing 2\n") ~= nil, "SWITCH nav 1, SWITCH landing 2 written")
	check("save", block:find("  ANIM nosecone 0%.0000 CLOSED\n") ~= nil, "a closed animation written as CLOSED")
	local n1
	s, n1 = s:gsub("Script Tests/VesselDefBehaviourTest", "Script Tests/VesselDefBehaviourLoadTest")
	local fo = io.open(fn, "w")
	fo:write(s)
	fo:close()
	check("save", n1 == 1, "made the load test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
