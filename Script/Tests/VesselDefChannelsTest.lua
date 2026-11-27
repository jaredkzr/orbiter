-- A vessel definition's channels (Scenarios/Tests/VesselDefChannelsTest.scn):
-- one channel set for data actions, expressions and Lua; exhaust and stream
-- levels bound to channels; the Lua setters of the engine look and sound.

local failed = false
local function log(s) oapi.write_log("VesselDefChannelsTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, tol) return a ~= nil and b ~= nil and math.abs(a - b) <= (tol or 1e-9) end

local DIR = "TestVessels" -- (the tests' own folder: ORBITER_VESSEL_PATH)

local DEF = [[{
  "format": 1,
  "class": "VdefChan",
  "meta": {"description": "Written by Script/Tests/VesselDefChannelsTest.lua"},
  "size": 3.5,
  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [2.28, 2.31, 0.79]} ],
  "tanks": [ {"id": "main", "capacity": 2000} ],
  "thrusters": [
    {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 30000, "isp": 3300, "tank": "main",
     "exhausts": [ {"length": 6, "width": 0.8},
                   {"length": 3, "width": 0.5, "pos": [0, 1, -4], "level": "switch:vent"} ],
     "streams": [ {"pos": [0, 0, -5], "spec": {"size": 1, "rate": 10, "lifetime": 2}, "level": "state:smoke"},
                  {"spec": {"size": 1, "rate": 10, "lifetime": 2}} ]}
  ],
  "groups": {"main": ["main"]},
  "switches": [ {"id": "vent"} ],
  "states": [ {"id": "smoke"} ],
  "actions": [
    {"id": "burn", "do": {"set": "thruster:main", "value": 0.5}},
    {"id": "dump", "do": {"set": "tank:main", "value": 0.25}},
    {"id": "grp", "do": {"toggle": "group:main"}},
    {"id": "slow", "do": {"set": "switch:vent", "value": 1}, "enabledWhen": "groundspeed < 1"},
    {"id": "fast", "do": {"set": "state:smoke", "value": 0.75}, "enabledWhen": "groundspeed > 1000 && abs(aoa) <= 180"}
  ]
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

local function main()
	proc.wait_frames(2)
	check("files", write(DIR .. "/VdefChan/vessel.def", DEF), "definition written")
	local ref = vessel.get_interface("REF")
	local st = ref:get_status(1)
	st.rpos = vec.add(st.rpos, {x = 0, y = 0, z = 400})
	local v = vessel.get_interface(oapi.create_vessel("CH", "VdefChan", st))
	check("create", v ~= nil and v:get_classname() == "VdefChan", "a VdefChan vessel")
	if not v then return end
	proc.wait_frames(2)
	local th = v:get_thrusterhandle(0)
	local tk = v:get_propellanthandle(0)

	-- ---- Lua sets the levels the logic used to set by itself (one channel set)
	check("set", v:set_channel("thruster:main", 0.3) and near(v:get_thrusterlevel(th), 0.3), "thruster:main = 0.3")
	check("set", near(v:get_channel("thruster:main"), 0.3), "read back")
	check("set", v:set_channel("group:main", 0.7) and near(v:get_thrustergrouplevel(THGROUP.MAIN), 0.7), "group:main = 0.7")
	check("set", v:set_channel("tank:main", 0.5) and near(v:get_propellantmass(tk), 1000, 1e-6), "tank:main = 0.5 (1000 kg)")
	check("set", v:set_channel("tank:main", 7) and near(v:get_propellantmass(tk), 2000, 1e-6), "a fill clamps to 1")
	check("set", not v:set_channel("dock:none", 1) and not v:set_channel("groundspeed", 1), "no such channel; read-only")
	v:set_channel("thruster:main", 0)
	proc.wait_frames(2)
	local gs, aoa = v:get_channel("groundspeed"), v:get_channel("aoa")
	check("read", near(gs, v:get_groundspeed(), 1e-3) and gs > 1000, "groundspeed " .. tostring(gs))
	check("read", near(aoa, v:get_aoa() * DEG, 1e-9), "aoa " .. tostring(aoa) .. " deg (the API's in radians: " .. tostring(v:get_aoa()) .. ")")

	-- ---- data actions set them too
	check("action", v:do_action("burn") and near(v:get_thrusterlevel(th), 0.5), "burn: thruster:main 0.5")
	check("action", v:do_action("dump") and near(v:get_propellantmass(tk), 500, 1e-6), "dump: tank:main 0.25")
	v:set_channel("thruster:main", 0)
	check("action", v:do_action("grp") and near(v:get_thrustergrouplevel(THGROUP.MAIN), 1), "grp toggles group:main on")
	check("action", v:do_action("grp") and near(v:get_thrustergrouplevel(THGROUP.MAIN), 0), "... and off")
	check("expr", not v:do_action("slow"), "slow: not enabled in orbit (groundspeed < 1)")
	check("expr", v:do_action("fast") and near(v:get_channel("state:smoke"), 0.75), "fast: enabled (groundspeed > 1000 && abs(aoa) <= 180)")

	-- ---- an exhaust and a stream bound to channels
	proc.wait_frames(2)
	check("exhaust", v:get_exhaustcount() == 2 and near(v:get_exhaustlevel(1), 0), "the vent exhaust is off (switch:vent 0)")
	v:set_channel("thruster:main", 0.4)
	v:set_channel("switch:vent", 1)
	proc.wait_frames(2)
	check("exhaust", near(v:get_exhaustlevel(1), 1) and near(v:get_exhaustlevel(0), 0.4, 1e-9),
		string.format("vent on: its exhaust 1 (%.2f), the main flame its thruster's (%.2f)", v:get_exhaustlevel(1), v:get_exhaustlevel(0)))
	-- [m0b] the felt acceleration: the burn along +z (12 kN on its mass), nothing across
	local want = 0.4 * 30000 / v:get_mass() / 9.80665
	check("load", near(v:get_channel("loadz"), want, 0.01 * want) and math.abs(v:get_channel("load")) < 0.01,
		string.format("burning in orbit: loadz %.4f g (thrust/mass %.4f g), load %.4f g", v:get_channel("loadz"), want, v:get_channel("load")))
	v:set_channel("switch:vent", 0)
	v:set_channel("thruster:main", 0)
	proc.wait_frames(2)
	check("exhaust", near(v:get_exhaustlevel(1), 0), "vent off")
	local n = v:get_particlestreamcount()
	local s0, s1 = v:get_particlestreaminfo(0), v:get_particlestreaminfo(1)
	check("stream", n >= 2 and s0 and s0.kind == 1 and s0.fixedpos and near(s0.pos.z, -5, 1e-9) and near(s0.dir.z, -1, 1e-9),
		"stream 0 is level-bound, at z -5, flowing aft: kind " .. tostring(s0 and s0.kind))
	check("stream", s0 and near(s0.level, 0.75), "it follows state:smoke (0.75): " .. tostring(s0 and s0.level))
	check("stream", s1 and s1.kind == 0, "stream 1 follows its thruster")
	v:set_channel("state:smoke", 0.2)
	proc.wait_frames(2)
	s0 = v:get_particlestreaminfo(0)
	check("stream", near(s0.level, 0.2), "state:smoke 0.2: " .. tostring(s0.level))

	-- ---- the Lua setters of the engine look and sound
	check("lua", v:set_thrusterplume(th, {type = "solid", scale = 2, smoke = "none"}), "set_thrusterplume")
	local p0 = v:get_exhaustplume(0)
	check("lua", p0.type == "solid" and near(p0.scale, 2) and p0.smoke == "none", "exhaust 0 has the thruster's plume")
	check("lua", v:set_exhaustplume(1, {length = 3, smokeopacity = 0.2}), "set_exhaustplume")
	local p1 = v:get_exhaustplume(1)
	check("lua", near(p1.length, 3) and p1.type == "solid" and p1.smoke == "spec" and near(p1.smokeopacity, 0.2),
		"exhaust 1: its own length and smoke over the thruster's type")
	v:set_thrusterplume(th, nil)
	v:set_exhaustplume(1, nil)
	check("lua", next(v:get_exhaustplume(0)) == nil and next(v:get_exhaustplume(1)) == nil, "nil clears them")
	check("lua", v:set_thrustersound(th, 0.5, 1.2), "set_thrustersound")
	local s = v:get_thrustersound(th)
	check("lua", s and near(s.level, 0.5) and near(s.pitch, 1.2) and s.file == "", "its sound")
	local le = v:add_thrusterlight(th, {range = 50, intensity = 2, colour = {x = 1, y = 0.5, z = 0.2}})
	local l = v:get_thrusterlight(th)
	check("lua", le ~= nil and l and near(l.range, 50) and near(l.intensity, 2) and near(l.colour.y, 0.5, 1e-6) and near(l.pos.z, -4, 1e-9),
		"add_thrusterlight: at the thruster, range 50, intensity 2")
	check("lua", v:add_thrusterlight(ref:get_thrusterhandle(0)) == nil, "not another vessel's thruster")
	check("lua", v:set_thrustergimbal(th, math.rad(5), math.rad(20)), "set_thrustergimbal")
	local g = v:get_thrustergimbal(th)
	check("lua", g and near(g.range, math.rad(5)) and near(g.rate, math.rad(20)) and near(g.pitch, 0) and near(g.yaw, 0), "its gimbal")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
