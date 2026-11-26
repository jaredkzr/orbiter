-- The logic of the test vessel VlogicTest (Scenario.VesselLogicTest). It
-- records what it sees: counts in its declared state (STATE lines), and
-- its findings as words in its own scenario lines ("VLOG <key> <value>",
-- written by savestate, read back by loadstate). The test reads both from
-- saved scenarios, and checks what the logic does to the vessel.

local helper = require("helper")
local report = {} -- key -> value (one word)

-- the Lua airfoil (aero.airfoils.wing): cl = 0.2 pi aoa, cm = -0.01 aoa, cd = 0.02 + aoa^2
function wing_coeff(hVessel, aoa, M, Re)
	return 0.2 * math.pi * aoa, -0.01 * aoa, 0.02 + aoa * aoa
end

local function sandbox_report()
	local bad = {}
	local function expect(cond, what) if not cond then bad[#bad + 1] = what end end
	if def.restricted then
		expect(io == nil, "io")
		expect(os.execute == nil and os.remove == nil and os.getenv == nil and os.time ~= nil, "os")
		expect(loadstring == nil and loadfile == nil and dofile == nil and load == nil, "load")
		expect(debug == nil and package == nil and proc == nil and run_global == nil, "debug/package/proc")
		expect(getfenv == nil and setfenv == nil, "fenv")
		expect(oapi.openfile == nil and oapi.exit == nil and oapi.save_scenario == nil and oapi.savescenario == nil, "oapi-files")
		expect(vi.export_def == nil, "export_def")
		expect(not pcall(require, "../VlogicTest/helper") and not pcall(require, "/etc/passwd"), "require-outside")
		expect(_G.io == nil, "_G")
		expect(oapi.get_simtime ~= nil and THGROUP ~= nil and OAPI_KEY ~= nil and vec ~= nil and _V ~= nil, "API")
	else
		expect(io ~= nil and os.getenv ~= nil and debug ~= nil, "full-access")
	end
	expect(helper.answer == 42 and helper.add(2, 3) == 5, "require-helper")
	-- state types are checked
	expect(not pcall(function () state.pre = 1.5 end), "int-type")
	expect(not pcall(function () state.armed = 1 end), "bool-type")
	expect(not pcall(function () state.ratio = "x" end), "number-type")
	expect(not pcall(function () return state.nosuch end), "unknown-state")
	return #bad == 0 and (def.restricted and "restricted-ok" or "full-ok") or table.concat(bad, ",")
end

function setclasscaps()
	report.phase = "classcaps"
	report.sandbox = sandbox_report()
	local ok = ids.thrusters.main and ids.thrusters.hover and ids.tanks.main and ids.docks.top
		and ids.airfoils.wing and ids.groups.main == THGROUP.MAIN and ids.groups.pitchup == THGROUP.ATT_PITCHUP
		and type(ids.groups.boost) == "userdata" and ids.anims.door == 0 and ids.meshes.core == 0
		and ids.beacons.nav and ids.beacons.nav.active == false and ids.lights.lamp
		and def.class == "VlogicTest" and vi:get_classname() == "VlogicTest"
	report.ids = ok and "ok" or "missing"
end

function postcreation()
	report.phase = report.phase .. ",postcreation"
	-- channels: set, then read back
	channel("tank:main", 0.5)
	channel("anim:door", state.ratio)
	ids.beacons.nav.active = true
	ids.lights.lamp:activate(true)
	local r = {}
	r[#r + 1] = math.abs(channel("tank:main") - 0.5) < 1e-9 and "tank" or "notank"
	r[#r + 1] = channel("state:ratio") == state.ratio and "state" or "nostate"
	r[#r + 1] = channel("landed") == 0 and channel("alt") > 1e5 and channel("groundspeed") > 7000 and "flight" or "noflight"
	r[#r + 1] = channel("nosuch") == nil and channel("anim:nosuch") == nil and "unknown" or "nounknown"
	r[#r + 1] = not pcall(channel, "landed", 1) and "readonly" or "noreadonly"
	report.channels = table.concat(r, ",")
end

function prestep(simt, simdt, mjd)
	state.pre = state.pre + 1
	state.scratch = simt
end

function poststep(simt, simdt, mjd)
	state.post = state.post + 1
	if state.armed then
		state.armed = false
		error("a deliberate error (the test's key E)")
	end
end

function navprocess(mode)
	if mode ~= 0 then state.navseen = mode end
	return mode
end

function drawhud(mode, hps, skp)
	state.hud = state.hud + 1
	skp:text(10, hps.H / 2, "VlogicTest", 10)
end

-- the action "ping" (key P): {"lua": "on_ping"}
function on_ping(action, playback)
	if action == "ping" and not playback then state.pings = state.pings + 1 end
end

local function limits()
	local r = {}
	local ok, err = pcall(function () local i = 0 while true do i = i + 1 end end)
	r[#r + 1] = (not ok and tostring(err):find("instructions")) and "steps" or "nosteps"
	ok, err = pcall(function () return string.rep("x", 256 * 1048576) end)
	r[#r + 1] = (not ok and tostring(err):find("memory")) and "memory" or "nomemory"
	collectgarbage("collect")
	return table.concat(r, ",")
end

function consumebufferedkey(key, down, kstate)
	if not down then return false end
	if key == OAPI_KEY.P then report.sawP = "yes" end -- (the action's key: not the logic's)
	if key == OAPI_KEY.K then state.keys = state.keys + 1 return true end
	if key == OAPI_KEY.E then state.armed = true return true end
	if key == OAPI_KEY.L then
		report.limits = def.restricted and limits() or "none"
		return true
	end
	if key == OAPI_KEY.M then -- (no pcall: the limit stops the call, the vessel goes on)
		if def.restricted then while true do end end
		return true
	end
	if key == OAPI_KEY.B then channel("group:boost", 0.2) return true end
	return false
end

function savestate(scn)
	for k, v in pairs(report) do oapi.writescenario_string(scn, "VLOG", k .. " " .. v) end
end

function loadstate(line)
	local k, v = line:match("^%s*VLOG (%S+) (%S+)")
	if not k then return false end
	report[k] = v
	report.loaded = "yes"
	return true
end

function destroy()
	-- (the vessel is being deleted: vi is no longer valid)
	oapi.write_log("VlogicTest: destroy hook (" .. def.class .. ")")
end
