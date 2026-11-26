-- A vessel definition's engine look and sound (Scenarios/Tests/VesselDefFxTest.scn).

local failed = false
local function log(s) oapi.write_log("VesselDefFxTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, tol) return a ~= nil and b ~= nil and math.abs(a - b) <= (tol or 1e-9) end

local DEF = [[{
  "format": 1,
  "class": "VdefFx",
  "meta": {"description": "Written by Script/Tests/VesselDefFxTest.lua"},
  "size": 3.5,
  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [2.28, 2.31, 0.79]} ],
  "tanks": [ {"id": "main", "capacity": 2000} ],
  "thrusters": [
    {"id": "main", "pos": [0, 0, -4.35], "dir": [0, 0, 1], "thrust": 30000, "isp": 3300, "tank": "main",
     "exhausts": [ {"length": 6, "width": 0.8, "pos": [-0.5, 0.3, -4.35]},
                   {"length": 6, "width": 0.8, "pos": [0.5, 0.3, -4.35], "plume": {"length": 2, "smoke": "none"}} ],
     "plume": {"type": "kerolox", "scale": 1.2, "brightness": 0.8,
               "smoke": {"colour": [0.6, 0.5, 0.4], "opacity": 0.4, "life": 10, "trail": 0.5}},
     "sound": {"level": 1.5, "pitch": 0.8},
     "light": {"range": 300, "colour": [1, 0.7, 0.4], "intensity": 1.5, "pos": [0, 0, -12]},
     "gimbal": {"range": 6, "rate": 0}},
    {"id": "hover", "pos": [0, -1.5, 0], "dir": [0, 1, 0], "thrust": 15000, "isp": 3300, "tank": "main",
     "exhausts": [ {"length": 4, "width": 0.6} ],
     "plume": {"type": "hydrolox"}, "light": "none"},
    {"id": "pu", "pos": [0, 0, 3], "dir": [0, 1, 0], "thrust": 200, "isp": 3000, "tank": "main"},
    {"id": "pd", "pos": [0, 0, 3], "dir": [0, -1, 0], "thrust": 200, "isp": 3000, "tank": "main"}
  ],
  "groups": {"main": ["main"], "hover": ["hover"], "rcs": {"pitchup": ["pu"], "pitchdown": ["pd"]}},
  "sound": {"engine_level": 1.2, "rumble": 1.5, "voice": "XRSound-VdefFx.cfg"}
}
]]

local function write(path, text)
	local dir = path:match("^(.*)/[^/]*$")
	if dir then os.execute("mkdir -p " .. dir) end
	local f = io.open(path, "w")
	if not f then return false end
	f:write(text)
	f:close()
	return true
end

local function read(path)
	local f = io.open(path, "r")
	if not f then return nil end
	local t = f:read("*a")
	f:close()
	return t
end

local function has(text, s) return text ~= nil and string.find(text, s, 1, true) ~= nil end

local function main()
	proc.wait_frames(2)

	-- ---- the definition, and side files it must win over (field by field)
	check("files", write("TestVessels/VdefFx/vessel.def", DEF), "definition written")
	write("TestVessels/VdefFx/XRSound-VdefFx.cfg", "[SYSTEM]\n")
	write("Config/VK/Plumes/VdefFx.cfg", "; written by Script/Tests/VesselDefFxTest.lua\nTHRUSTER main SCALE 3 LENGTH 1.7 BRIGHTNESS 2\n")
	write("Config/Sound/VdefFx.cfg", "; written by Script/Tests/VesselDefFxTest.lua\nengine_level = 3\n")
	local ref = vessel.get_interface("REF")
	local st = ref:get_status(1)
	st.rpos = vec.add(st.rpos, {x = 0, y = 0, z = 400})
	local g = vessel.get_interface(oapi.create_vessel("FXG", "VdefFx", st))
	st.rpos = vec.add(st.rpos, {x = 0, y = 0, z = 400})
	local r = vessel.get_interface(oapi.create_vessel("FXR", "VdefFx", st))
	check("create", g ~= nil and r ~= nil, "two VdefFx vessels created")
	proc.wait_frames(2)
	local thMain, thHover = g:get_thrusterhandle(0), g:get_thrusterhandle(1)
	check("exhausts", g:get_exhaustcount() == 3, "three exhausts (main 0, 1; hover 2): " .. tostring(g:get_exhaustcount()))

	-- ---- plumes as the client gets them
	local p0, p1, p2 = g:get_exhaustplume(0), g:get_exhaustplume(1), g:get_exhaustplume(2)
	check("plume0", p0.type == "kerolox" and near(p0.scale, 1.2) and near(p0.brightness, 0.8),
		string.format("the thruster's declaration: type %s scale %s brightness %s (the file's 3, 2 lose)", tostring(p0.type), tostring(p0.scale), tostring(p0.brightness)))
	check("plume0", near(p0.length, 1.7), "the file's LENGTH where the definition is silent: " .. tostring(p0.length))
	check("plume0", p0.smoke == "spec" and near(p0.smokeopacity, 0.4) and near(p0.smokelife, 10) and near(p0.smoketrail, 0.5) and near(p0.smokecolour.z, 0.4),
		"its smoke spec: " .. tostring(p0.smoke))
	check("plume1", near(p1.length, 2) and p1.smoke == "none" and near(p1.scale, 1.2) and p1.type == "kerolox",
		string.format("an exhaust's own plume over its thruster's: length %s smoke %s, the rest the thruster's", tostring(p1.length), tostring(p1.smoke)))
	check("plume2", p2.type == "hydrolox" and p2.light == "none" and p2.scale == nil,
		string.format("hover: type %s light %s, no file rule (scale %s)", tostring(p2.type), tostring(p2.light), tostring(p2.scale)))
	check("plume", g:get_exhaustplume(3) == nil, "no exhaust 3")

	-- ---- sound
	local s = g:get_thrustersound(thMain)
	check("sound", s ~= nil and near(s.level, 1.5) and near(s.pitch, 0.8) and s.file == "", "main: level 1.5, pitch 0.8, synthesized")
	check("sound", g:get_thrustersound(thHover) == nil, "hover: none declared (auto)")

	-- ---- light: follows the thruster's level
	local l = g:get_thrusterlight(thMain)
	check("light", l ~= nil and near(l.intensity, 1.5) and near(l.range, 300) and near(l.colour.y, 0.7, 1e-6) and near(l.pos.z, -12, 1e-6),
		"main: a point light, range 300, intensity 1.5, at z -12")
	check("light", l ~= nil and near(l.current, 0), "dark while the engine is off: " .. tostring(l and l.current))
	check("light", g:get_thrusterlight(thHover) == nil, "hover: none (\"none\": not even the flame's)")
	g:set_thrusterlevel(thMain, 0.5)
	proc.wait_frames(3)
	l = g:get_thrusterlight(thMain)
	check("light", near(l.current, 0.5, 1e-6), "at half thrust, half lit: " .. tostring(l.current))
	g:set_thrusterlevel(thMain, 0)

	-- ---- gimbal: a pitch command turns the main engine's thrust, the
	-- same way the pitch-up thrusters turn the vessel (FXR: those alone)
	local gb = g:get_thrustergimbal(thMain)
	check("gimbal", gb ~= nil and near(gb.range, math.rad(6), 1e-9) and near(gb.deflection, 0), "range 6 deg, not deflected")
	check("gimbal", g:get_thrustergimbal(thHover) == nil, "hover: not gimballed")
	proc.wait_frames(2)
	local w0g, w0r = g:get_angvel(), r:get_angvel()
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 0.5 do
		g:set_thrusterlevel(thMain, 1)
		g:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0.5)
		r:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 1)
		proc.wait_frames(1)
	end
	gb = g:get_thrustergimbal(thMain)
	local d = g:get_thrusterdir(thMain)
	local wg, wr = vec.sub(g:get_angvel(), w0g), vec.sub(r:get_angvel(), w0r)
	log(string.format("gimbal: deflection %.3f deg, dir (%.4f %.4f %.4f), angvel change %.5f %.5f %.5f (rcs alone: %.6f %.6f %.6f)",
		math.deg(gb.deflection), d.x, d.y, d.z, wg.x, wg.y, wg.z, wr.x, wr.y, wr.z))
	check("gimbal", gb.deflection > 0 and gb.deflection <= math.rad(6) + 1e-9, "deflected, within its range")
	check("gimbal", math.abs(d.x) < 1e-6 and math.abs(d.y) > 0.01, "turned in the pitch plane")
	check("gimbal", wg.x * wr.x > 0 and math.abs(wg.x) > 10 * math.abs(wr.x), "pitches the way the pitch-up thrusters do, harder")
	-- (the export while deflected writes the nominal direction)
	local text = nil
	local ok, notes = g:export_def("TestVessels/VdefFx_rt/vessel.def")
	text = read("TestVessels/VdefFx_rt/vessel.def")
	check("export", ok and text ~= nil, "the definition exported")
	check("export", has(text, '"type": "kerolox"') and has(text, '"length": 1.7') and has(text, '"smoke": "none"') and has(text, '"type": "hydrolox"'),
		"the plumes, resolved per exhaust (they differ)")
	check("export", has(text, '"level": 1.5') and has(text, '"pitch": 0.8'), "the sound")
	check("export", has(text, '"range": 300') and has(text, '"intensity": 1.5') and has(text, '"light": "none"'), "the lights")
	check("export", has(text, '"gimbal"') and not has(text, string.format("%.4f", d.y)), "the gimbal, with the nominal thrust direction")
	check("export", has(text, '"engine_level": 1.2') and has(text, '"voice": "XRSound-VdefFx.cfg"'), "the vessel's sound (the definition's engine_level over the file's 3)")
	check("export", not has(text, '"light1"'), "the thruster light not also in the lights list")
	for k = 1, 10 do
		g:set_thrusterlevel(thMain, 0)
		g:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0)
		proc.wait_frames(1)
	end
	gb = g:get_thrustergimbal(thMain)
	d = g:get_thrusterdir(thMain)
	check("gimbal", near(gb.deflection, 0, 1e-12) and near(d.z, 1, 1e-12), "back to nominal without a command")

	-- ---- the round trip: the exported definition builds the same look
	local rt = read("TestVessels/VdefFx_rt/vessel.def")
	if rt then write("TestVessels/VdefFxRt/vessel.def", (rt:gsub('"class": "VdefFx"', '"class": "VdefFxRt"'))) end
	st.rpos = vec.add(st.rpos, {x = 0, y = 0, z = 400})
	local h = oapi.create_vessel("FXRT", "VdefFxRt", st)
	local rtv = h and vessel.get_interface(h)
	if rtv then
		proc.wait_frames(1)
		local q0, q1 = rtv:get_exhaustplume(0), rtv:get_exhaustplume(1)
		check("roundtrip", q0.type == "kerolox" and near(q0.scale, 1.2) and near(q0.length, 1.7) and near(q1.length, 2) and q1.smoke == "none",
			"the exported definition's plumes (no side file for its class)")
		local l2 = rtv:get_thrusterlight(rtv:get_thrusterhandle(0))
		check("roundtrip", l2 ~= nil and near(l2.intensity, 1.5) and near(l2.range, 300), "its thruster light")
		local g2 = rtv:get_thrustergimbal(rtv:get_thrusterhandle(0))
		check("roundtrip", g2 ~= nil and near(g2.range, math.rad(6), 1e-9), "its gimbal")
		local d2 = rtv:get_thrusterdir(rtv:get_thrusterhandle(0))
		check("roundtrip", near(d2.z, 1, 1e-9), "its nominal thrust direction")
	else check("roundtrip", false, "VdefFxRt created") end

	-- ---- stock: Atlantis and its SRB keep their Config/VK/Plumes settings
	local atl, srb = vessel.get_interface("ATL"), vessel.get_interface("SRB")
	local n115, nother = 0, 0
	for i = 0, atl:get_exhaustcount() - 1 do
		local p = atl:get_exhaustplume(i)
		if p and near(p.scale, 1.15, 1e-12) then n115 = n115 + 1
		elseif p and next(p) ~= nil then nother = nother + 1 end
	end
	check("Atlantis", n115 >= atl:get_groupthrustercount(THGROUP.MAIN) and n115 > 0 and nother == 0,
		string.format("its main engines' exhausts scaled 1.15 (Config/VK/Plumes/Atlantis.cfg): %d of %d", n115, atl:get_exhaustcount()))
	local ps = srb:get_exhaustplume(0)
	check("Atlantis_SRB", ps and ps.type == "solid" and near(ps.scale, 1.9) and near(ps.length, 4.0),
		"exhaust 0: solid, scale 1.9, length 4 (Config/VK/Plumes/Atlantis_SRB.cfg)")
	ok = atl:export_def("TestVessels/AtlantisFx_rt/vessel.def")
	text = read("TestVessels/AtlantisFx_rt/vessel.def")
	check("Atlantis", ok and has(text, '"scale": 1.15') and not has(text, '"auto"'), "exported: the file's scale on the main engines; \"auto\" (the default) left out elsewhere")
	ok = srb:export_def("TestVessels/AtlantisSrbFx_rt/vessel.def")
	text = read("TestVessels/AtlantisSrbFx_rt/vessel.def")
	check("Atlantis_SRB", ok and has(text, '"type": "solid"') and has(text, '"scale": 1.9') and has(text, '"length": 4'), "exported: the file's plume")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
