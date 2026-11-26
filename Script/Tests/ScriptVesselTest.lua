-- A vessel defined by a script (Scenarios/Tests/ScriptVesselTest.scn): the
-- Lua ShuttlePB (Config/Vessels/ScriptPB.cfg, the ScriptVessel module) is
-- made as its script defines it and flies: hover, main engine, attitude.

local failed = false
local function log(s) oapi.write_log("ScriptVesselTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("SPB")
	-- made by its script (clbk_setclasscaps): 500 kg + 750 kg of propellant
	check("class", v:get_classname() == "ScriptPB", "class " .. tostring(v:get_classname()))
	check("mass", math.abs(v:get_mass() - 1250) < 1, string.format("%.1f kg", v:get_mass()))
	check("size", math.abs(v:get_size() - 3.5) < 1e-6, string.format("%.2f m", v:get_size()))
	check("thrusters", v:get_thrustercount() == 16, string.format("%d thrusters", v:get_thrustercount()))
	check("landed", v:get_flightstatus() % 2 == 1, "on the ground")
	local alt0 = v:get_altitude()
	-- hover: 15 kN against 12.3 kN of weight
	v:set_thrustergrouplevel(THGROUP.HOVER, 1.0)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 8 do proc.wait_frames(1) end
	local alt1 = v:get_altitude()
	check("hover", v:get_flightstatus() % 2 == 0 and alt1 - alt0 > 5, string.format("lifted off: %.1f m up", alt1 - alt0))
	-- main engine: forward
	local gs0 = v:get_groundspeed()
	v:set_thrustergrouplevel(THGROUP.MAIN, 1.0)
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 4 do proc.wait_frames(1) end
	v:set_thrustergrouplevel(THGROUP.MAIN, 0.0)
	local gs1 = v:get_groundspeed()
	check("main", gs1 - gs0 > 20, string.format("%.1f -> %.1f m/s", gs0, gs1))
	-- attitude: yaw left
	local w0 = v:get_angvel()
	v:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 1.0)
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 1 do proc.wait_frames(1) end
	v:set_thrustergrouplevel(THGROUP.ATT_YAWLEFT, 0.0)
	local w1 = v:get_angvel()
	check("rcs", math.abs(w1.y - w0.y) > 0.02, string.format("yaw rate %.3f -> %.3f rad/s", w0.y, w1.y))
	check("fuel", v:get_propellantmass(v:get_propellanthandle(0)) < 750, string.format("%.1f kg of propellant left", v:get_propellantmass(v:get_propellanthandle(0))))
	v:set_thrustergrouplevel(THGROUP.HOVER, 0.0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
