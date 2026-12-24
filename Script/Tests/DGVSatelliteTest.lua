-- DeltaGlider V M5 task 11 (Scenarios/Tests/DGVSatelliteTest.scn): the satellite's own systems. Aboard, the ship feeds it
-- and runs them; released, it folds its wings out after a minute, they turn to the sun, its wheels turn it, and it lives
-- through two orbits at time warp. OUT: a saved one, read back.
local failed = false
local function log(s) oapi.write_log("DGVSatelliteTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function wait(cond, s) local t0 = oapi.get_simtime(); while not cond() and oapi.get_simtime() - t0 < s do proc.wait_frames(1) end; return oapi.get_simtime() - t0 end

local function main()
	proc.wait_frames(5)
	local A, O, S = vessel.get_interface("SA"), vessel.get_interface("OUT"), vessel.get_interface("SA-satellite")
	local function c(v, n) return v:get_channel(n) end
	check("read back", c(O, "sat:wings") == 1 and math.abs(c(O, "sys:bat:bat") - 0.5) < 0.01 and c(O, "sys:ctrl:wings") == 1 and c(O, "sys:ctrl:wings_out") == 1 and c(O, "sys:ctrl:camera") == 0,
		string.format("wings %.2f, battery %.3f", c(O, "sat:wings"), c(O, "sys:bat:bat")))
	check("fed", c(A, "sys:load:sat_feed1") == 1 and c(A, "sys:load:sat_feed2") == 0 and c(S, "sys:ctrl:ext_power") == 1 and c(S, "sys:load:computer") == 1 and c(S, "sys:rxout:ship") > 0,
		string.format("%.0f W from the ship", c(S, "sys:rxout:ship")))
	S:set_channel("sys:ctrl:wings", 1)
	proc.wait_simdt(3)
	check("held", c(S, "sat:wings") == 0 and c(S, "sys:ctrl:wings") == 0, "no wings in the bay")

	A:set_channel("sys:ctrl:bay_power", 1)
	proc.wait_simdt(1)
	check("release", A:do_action("arm:2") and A:do_action("release:2"), "out of the bay")
	proc.wait_frames(3)
	check("plug", c(S, "sys:ctrl:ext_power") == 0 and c(A, "sys:ctrl:sat_feed1") == 0, "the plug is out")
	proc.wait_simdt(50)
	check("waits", c(S, "sat:wings") == 0, "wings folded for the first minute")
	oapi.set_focusobject(S:get_handle())
	proc.wait_frames(3)
	check("flown", vessel.get_focusinterface():get_name() == S:get_name(), "it can be flown")
	local t = wait(function() return c(S, "sat:wings") >= 1 end, 90)
	check("wings", c(S, "sat:wings") >= 1 and c(S, "sys:ctrl:radio") == 1, string.format("out after another %.0f s", t))

	-- the drives look for the sun: the cells' normal is (0, cos, sin) in its frame
	proc.wait_simdt(65)
	local function off()
		local s = vec.unit(S:global2local(oapi.get_globalpos(oapi.get_gbody(0))))
		local a = c(S, "sat:turn")
		return s, (s.y * math.cos(a) + s.z * math.sin(a)) / math.sqrt(s.y * s.y + s.z * s.z)
	end
	local s, aim = off()
	local power = c(S, "sys:rxout:wing_r") + c(S, "sys:rxout:wing_l")
	check("sun", aim > 0.999, string.format("aim %.4f, sun %.2f %.2f %.2f, %.0f W", aim, s.x, s.y, s.z, power))
	local bus = c(S, "sys:load:camera")
	check("loads", bus == 1 and power > 200, "all on, the wings carry them")

	S:set_thrustergrouplevel(THGROUP.ATT_YAWRIGHT, 1)
	proc.wait_simdt(3)
	S:set_thrustergrouplevel(THGROUP.ATT_YAWRIGHT, 0)
	proc.wait_frames(2)
	local w = vec.length(S:get_angvel())
	check("wheels", w > 0.01 and w < 0.2, string.format("%.3f rad/s", w))
	S:set_channel("sys:ctrl:wheels", 0)
	proc.wait_simdt(0.5)
	S:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 1)
	proc.wait_simdt(2)
	S:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 0)
	check("wheels off", math.abs(vec.length(S:get_angvel()) - w) < 1e-3, "no turn without them")
	S:set_channel("sys:ctrl:wheels", 1)
	proc.wait_simdt(0.5)
	S:set_navmode(NAVMODE.KILLROT)
	wait(function() return vec.length(S:get_angvel()) < 1e-3 end, 60)
	check("at rest", vec.length(S:get_angvel()) < 2e-3, string.format("%.5f rad/s", vec.length(S:get_angvel())))

	oapi.set_tacc(100)
	local low, dark, t0 = 1, false, oapi.get_simtime()
	while oapi.get_simtime() - t0 < 11000 do
		low = math.min(low, c(S, "sys:bat:bat"))
		if c(S, "sys:rxout:bat") > 100 then dark = true end
		proc.wait_frames(1)
	end
	oapi.set_tacc(1)
	check("two orbits", low > 0.6 and dark and c(S, "sys:load:computer") == 1 and c(S, "sys:alerts") == 0,
		string.format("battery at least %.2f, %.1f C, %d alerts", low, c(S, "sys:node:battery") - 273.15, c(S, "sys:alerts")))
	S:set_channel("sys:ctrl:wings", 0)
	t = wait(function() return c(S, "sat:wings") <= 0 end, 200)
	check("folds", c(S, "sat:wings") == 0 and c(S, "sat:turn") == 0 and c(S, "sys:ctrl:wings_out") == 0, string.format("in %.0f s", t))
	local soc = c(O, "sys:bat:bat")
	check("not flown", math.abs(soc - 0.5) < 0.01, "the other one's systems have waited")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
