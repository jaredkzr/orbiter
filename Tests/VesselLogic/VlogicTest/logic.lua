-- The logic of the test vessel VlogicTest (Scenario.VesselLogicTest). It
-- records what it sees in its declared state; the test reads the state from
-- the saved scenario (STATE lines) and from what the logic does to the
-- vessel (tank, animation, beacon, thrusters).

local helper = require("helper")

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
		expect(oapi.openfile == nil and oapi.exit == nil and oapi.save_scenario == nil and oapi.savescenario == nil, "oapi files")
		expect(vi.export_def == nil, "export_def")
		expect(not pcall(require, "../VlogicTest/helper") and not pcall(require, "/etc/passwd"), "require outside")
		expect(_G.io == nil, "_G")
		expect(oapi.get_simtime ~= nil and THGROUP ~= nil and OAPI_KEY ~= nil and vec ~= nil and _V ~= nil, "API")
	else
		expect(io ~= nil and os.getenv ~= nil and debug ~= nil, "full access")
	end
	expect(helper.answer == 42 and helper.add(2, 3) == 5, "require helper")
	-- state types are checked
	expect(not pcall(function () state.pre = 1.5 end), "int type")
	expect(not pcall(function () state.armed = 1 end), "bool type")
	expect(not pcall(function () state.phase = 3 end), "string type")
	expect(not pcall(function () return state.nosuch end), "unknown state")
	return #bad == 0 and (def.restricted and "restricted-ok" or "full-ok") or table.concat(bad, ",")
end

function setclasscaps()
	state.phase = "classcaps"
	state.sandbox = sandbox_report()
	local ok = ids.thrusters.main and ids.thrusters.hover and ids.tanks.main and ids.docks.top
		and ids.airfoils.wing and ids.groups.main == THGROUP.MAIN and ids.groups.pitchup == THGROUP.ATT_PITCHUP
		and type(ids.groups.boost) == "userdata" and ids.anims.door == 0 and ids.meshes.core == 0
		and ids.beacons.nav and ids.beacons.nav.active == false and ids.lights.lamp
		and def.class == "VlogicTest" and vi:get_classname() == "VlogicTest"
	state.ids = ok and "ok" or "missing"
end

function postcreation()
	state.phase = state.phase .. ",postcreation"
	-- channels: set, then read back
	channel("tank:main", 0.5)
	channel("anim:door", state.ratio)
	ids.beacons.nav.active = true
	ids.lights.lamp:activate(true)
	local r = {}
	r[#r + 1] = math.abs(channel("tank:main") - 0.5) < 1e-9 and "tank" or "notank"
	r[#r + 1] = math.abs(channel("anim:door") - state.ratio) < 1e-9 and "anim" or "noanim"
	r[#r + 1] = channel("state:ratio") == state.ratio and "state" or "nostate"
	r[#r + 1] = channel("landed") == 0 and channel("alt") > 1e5 and "flight" or "noflight"
	r[#r + 1] = channel("nosuch") == nil and channel("anim:nosuch") == nil and "unknown" or "nounknown"
	r[#r + 1] = not pcall(channel, "landed", 1) and "readonly" or "noreadonly"
	state.channels = table.concat(r, ",")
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

local function limits()
	local r = {}
	local ok, err = pcall(function () local i = 0 while true do i = i + 1 end end)
	r[#r + 1] = (not ok and tostring(err):find("instructions")) and "steps" or ("nosteps:" .. tostring(err))
	ok, err = pcall(function () return string.rep("x", 256 * 1048576) end)
	r[#r + 1] = (not ok and tostring(err):find("memory")) and "memory" or ("nomemory:" .. tostring(err))
	collectgarbage("collect")
	return table.concat(r, ",")
end

function consumebufferedkey(key, down, kstate)
	if not down then return false end
	if key == OAPI_KEY.K then state.keys = state.keys + 1 return true end
	if key == OAPI_KEY.E then state.armed = true return true end
	if key == OAPI_KEY.L then
		if def.restricted then state.limits = limits() else state.limits = "none" end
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
	oapi.writescenario_string(scn, "VLOGIC", "the script's own line")
end

function loadstate(line)
	if line:match("^%s*VLOGIC ") then
		state.custom = "loaded"
		return true
	end
	return false
end

function destroy()
	-- (the vessel is being deleted: vi is no longer valid)
	oapi.write_log("VlogicTest: destroy hook (" .. def.class .. ", " .. state.pre .. " steps)")
end
