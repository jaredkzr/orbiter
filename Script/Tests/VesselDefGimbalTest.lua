-- A vessel definition's gimbal (Scenarios/Tests/VesselDefGimbalTest.scn): its
-- pitch and yaw animations, and the autopilots on a vessel whose only
-- attitude control is the gimbal (kill rotation ends though the roll it
-- cannot control drifts).

local failed = false
local function log(s) oapi.write_log("VesselDefGimbalTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function near(a, b, tol) return a ~= nil and b ~= nil and math.abs(a - b) <= (tol or 1e-9) end

local DIR = "TestVessels" -- (the tests' own folder: ORBITER_VESSEL_PATH)

local DEF = [[{
  "format": 1,
  "class": "VdefGimbal",
  "meta": {"description": "Written by Script/Tests/VesselDefGimbalTest.lua"},
  "size": 3.5,
  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [2.28, 2.31, 0.79]} ],
  "tanks": [ {"id": "main", "capacity": 2000} ],
  "thrusters": [
    {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 3000, "isp": 3300, "tank": "main",
     "exhausts": [ {"length": 4, "width": 0.5} ],
     "gimbal": {"range": 6, "rate": 30, "anim": {"pitch": "tiltP", "yaw": "tiltY"}}}
  ],
  "groups": {"main": ["main"]},
  "animations": [ {"id": "tiltP"}, {"id": "tiltY"} ]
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

local function run(t, fn)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < t do fn(); proc.wait_frames(1) end
end

local function main()
	proc.wait_frames(2)
	check("files", write(DIR .. "/VdefGimbal/vessel.def", DEF), "definition written")
	local ref = vessel.get_interface("REF")
	local st = ref:get_status(1)
	st.rpos = vec.add(st.rpos, {x = 0, y = 0, z = 400})
	local v = vessel.get_interface(oapi.create_vessel("GB", "VdefGimbal", st))
	check("create", v ~= nil and v:get_groupthrustercount(THGROUP.ATT_PITCHUP) == 0, "a VdefGimbal vessel, no attitude thrusters")
	if not v then return end
	proc.wait_frames(2)
	local th = v:get_thrusterhandle(0)
	local RANGE = math.rad(6)
	check("anim", near(v:get_animation(0), 0.5) and near(v:get_animation(1), 0.5), "both animations at 0.5 (nominal)")

	-- ---- commands to the empty rotation groups turn the gimbal and its animations
	run(1.0, function() v:set_thrusterlevel(th, 1); v:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 1) end)
	local g = v:get_thrustergimbal(th)
	local d = v:get_thrusterdir(th)
	log(string.format("pitch up: deflection %.3f deg, pitch %.3f yaw %.3f, dir (%.4f %.4f %.4f), anims %.4f %.4f",
		math.deg(g.deflection), math.deg(g.pitch), math.deg(g.yaw), d.x, d.y, d.z, v:get_animation(0), v:get_animation(1)))
	check("pitch", near(math.abs(g.pitch), RANGE, 1e-6) and near(g.yaw, 0, 1e-9), "a pitch-up command: full pitch deflection, no yaw")
	check("pitch", near(math.sin(g.pitch), d.y, 1e-6), "pitch > 0 turns the thrust toward +y")
	check("anim", near(v:get_animation(0), 0.5 + 0.5 * g.pitch / RANGE, 1e-9) and near(v:get_animation(1), 0.5, 1e-9),
		string.format("the pitch animation follows (%.4f), the yaw one stays (%.4f)", v:get_animation(0), v:get_animation(1)))
	check("pitch", v:get_angvel().x > 0.01, "the vessel pitches up: " .. tostring(v:get_angvel().x))
	run(1.0, function() v:set_thrusterlevel(th, 1); v:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0); v:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 0.5) end)
	g = v:get_thrustergimbal(th)
	d = v:get_thrusterdir(th)
	check("yaw", near(math.abs(g.yaw), RANGE * 0.5, 1e-6) and near(g.pitch, 0, 1e-9), string.format("a half yaw-left command: half yaw deflection (%.3f deg)", math.deg(g.yaw)))
	check("yaw", near(math.sin(g.yaw), d.x, 1e-6), "yaw > 0 turns the thrust toward +x")
	check("anim", near(v:get_animation(1), 0.5 + 0.5 * g.yaw / RANGE, 1e-9) and near(v:get_animation(0), 0.5, 1e-9),
		string.format("the yaw animation follows (%.4f)", v:get_animation(1)))
	run(0.5, function() v:set_thrusterlevel(th, 0); v:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 0) end)
	g = v:get_thrustergimbal(th)
	check("anim", near(g.deflection, 0, 1e-9) and near(v:get_animation(0), 0.5) and near(v:get_animation(1), 0.5), "back to nominal")

	-- ---- the kill-rotation autopilot through the gimbal alone
	v:set_angvel({x = 0.08, y = -0.05, z = 0})
	proc.wait_frames(1)
	local w0 = v:get_angvel()
	v:set_navmode(NAVMODE.KILLROT)
	local maxdefl = 0
	run(15.0, function()
		v:set_thrusterlevel(th, 1)
		local gg = v:get_thrustergimbal(th)
		maxdefl = math.max(maxdefl, gg.deflection)
	end)
	local w1 = v:get_angvel()
	log(string.format("killrot: angvel (%.4f %.4f %.4f) -> (%.5f %.5f %.5f), largest deflection %.2f deg, navmode %s",
		w0.x, w0.y, w0.z, w1.x, w1.y, w1.z, math.deg(maxdefl), tostring(v:get_navmode(NAVMODE.KILLROT))))
	check("killrot", maxdefl > math.rad(1), "the autopilot turns the gimbal")
	check("killrot", math.abs(w1.x) < 0.1 * math.abs(w0.x) and math.abs(w1.y) < 0.1 * math.abs(w0.y), "and the rotation is stopped")
	check("killrot", not v:get_navmode(NAVMODE.KILLROT), "and the mode has ended (the roll it cannot stop left alone)")
	v:set_navmode(NAVMODE.KILLROT, false)

	-- ---- prograde: the nose turned to the velocity and held there
	v:set_navmode(NAVMODE.PROGRADE)
	run(40.0, function() v:set_thrusterlevel(th, 1) end)
	local rv = v:get_relativevel(v:get_gravityref())
	local zg = vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:local2global({x = 0, y = 0, z = 0}))
	local c = vec.dotp(vec.unit(rv), zg)
	local w2 = v:get_angvel()
	log(string.format("prograde: nose to velocity %.3f deg, angvel (%.5f %.5f %.5f)", math.deg(math.acos(math.min(1, c))), w2.x, w2.y, w2.z))
	check("prograde", c > math.cos(math.rad(2)), "the nose turned to prograde (within 2 deg)")
	check("prograde", math.abs(w2.x) < 0.01 and math.abs(w2.y) < 0.01, "and held there")
	v:set_navmode(NAVMODE.PROGRADE, false)
	v:set_thrusterlevel(th, 0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
