-- DeltaGlider V M2 task 4 (Scenarios/Tests/DGVFlightTest.scn): the DG-V flies on the stock DG's numbers.
-- GV1 on the Cape's SLF 33, quick-started by the scenario (no SYS lines): full main, the nose wheel on the
-- runway heading, rotate at 90 m/s: off the ground within 2 500 m; G raises the gear (dgv:gear to 0).
-- GV2 (focus moved to it): full hover lifts it 5 m within 10 s; K opens the nose cone (dgv:nose to 1); Alt+R the retro covers.

local failed = false
local function log(s) oapi.write_log("DGVFlightTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function wrap(d) return (d + 180) % 360 - 180 end

local RWY = 330.01
local VR = 90

local function main()
	proc.wait_frames(2)
	local A = vessel.get_interface("GV1")
	local B = vessel.get_interface("GV2")
	local earth = oapi.get_objhandle("Earth")
	proc.wait_simdt(2)
	check("systems", A:get_channel("sys:active") == 1 and A:get_channel("sys:rx:rx1") == 2 and A:get_channel("sys:rx:rx2") == 2,
		string.format("systems loaded %s, reactors %s/%s (2 = on: a scenario without SYS lines starts running)",
			tostring(A:get_channel("sys:active")), tostring(A:get_channel("sys:rx:rx1")), tostring(A:get_channel("sys:rx:rx2"))))
	check("stand", A:get_groundcontact() and A:get_channel("dgv:gear") == 1, string.format("on its wheels, gear %s, %.0f kg",
		tostring(A:get_channel("dgv:gear")), A:get_mass()))

	-- ---- take-off roll
	local e0 = oapi.global_to_equ(earth, A:get_globalpos())
	local function along()
		local e = oapi.global_to_equ(earth, A:get_globalpos())
		local dn, de = (e.lat - e0.lat) * e.rad, (e.lng - e0.lng) * e.rad * math.cos(e0.lat)
		return dn * math.cos(math.rad(RWY)) + de * math.sin(math.rad(RWY))
	end
	local h0 = A:get_altitude(ALTMODE.GROUND)
	A:set_thrustergrouplevel(THGROUP.MAIN, 1)
	local t0 = oapi.get_simtime()
	local off, dlo, vlo
	while oapi.get_simtime() - t0 < 90 do
		proc.wait_frames(1)
		local w = A:get_angvel()
		local v = A:get_airspeed()
		if A:get_groundcontact() and not off then
			A:set_adclevel(AIRCTRL.RUDDER, clamp(-1.5 * math.rad(wrap(math.deg(A:get_yaw()) - RWY)) + 0.6 * w.y, -1, 1))
			if v >= VR then A:set_adclevel(AIRCTRL.ELEVATOR, clamp(20 * (math.rad(9) - A:get_pitch()) - 4 * w.x, -1, 1)) end
		else
			if not off then off = oapi.get_simtime() - t0; dlo = along(); vlo = v; A:set_adclevel(AIRCTRL.RUDDER, 0) end
			A:set_adclevel(AIRCTRL.ELEVATOR, clamp(3 * (math.rad(12) - A:get_pitch()) - 3 * w.x, -1, 1))
			A:set_adclevel(AIRCTRL.AILERON, clamp(0.6 * A:get_bank() - 0.5 * w.z, -1, 1))
			if A:get_altitude(ALTMODE.GROUND) - h0 > 30 then break end
		end
	end
	log(string.format("after the roll: %.0f m along, %.1f m/s, fuel %.0f kg, mass %.0f, main level %.2f, rx thrust %.2f/%.2f, valves %s",
		along(), A:get_airspeed(), A:get_totalpropellantmass(), A:get_mass(), A:get_thrustergrouplevel(THGROUP.MAIN),
		A:get_channel("sys:thrust:rx1"), A:get_channel("sys:thrust:rx2"), tostring(A:get_channel("sys:load:main_valves"))))
	check("lift-off", off ~= nil and dlo < 2500, string.format("off the ground %.1f s after brake release at %.1f m/s, %.0f m down the runway (within 2 500)",
		off or -1, vlo or -1, dlo or -1))
	if not off then return end
	-- ---- gear up
	A:send_bufferedkey(OAPI_KEY.G)
	proc.wait_simdt(0.5)
	local g1 = A:get_channel("dgv:gear")
	proc.wait_simdt(7.5)
	check("gear", g1 < 1 and g1 > 0 and A:get_channel("dgv:gear") == 0, string.format("gear moving %.2f after 0.5 s, up (%.2f) after 8 s",
		g1, A:get_channel("dgv:gear")))
	-- ---- the radiator will not deploy above 5 kPa dynamic pressure
	local q = A:get_dynpressure()
	A:send_bufferedkey(OAPI_KEY.D)
	A:set_channel("sys:ctrl:rad_switch", 1)
	proc.wait_simdt(2)
	check("radiator refused", q > 5000 and A:get_channel("sys:ctrl:rad_switch") == 0 and A:get_channel("dgv:radiator") == 0,
		string.format("at %.1f kPa: switch %s, radiator %.2f (key D and the channel both refused)", q / 1e3, tostring(A:get_channel("sys:ctrl:rad_switch")), A:get_channel("dgv:radiator")))
	A:set_thrustergrouplevel(THGROUP.MAIN, 0)

	-- ---- hover lift-off (GV2, in focus so its systems step)
	oapi.set_focusobject(B:get_handle())
	proc.wait_simdt(1)
	local hb = B:get_altitude(ALTMODE.GROUND)
	B:set_thrustergrouplevel(THGROUP.HOVER, 1)
	local t1 = oapi.get_simtime()
	local up = nil
	while oapi.get_simtime() - t1 < 10 do
		proc.wait_frames(1)
		if not up and B:get_altitude(ALTMODE.GROUND) - hb > 5 then up = oapi.get_simtime() - t1 end
	end
	check("hover", up ~= nil, string.format("hover lifted it 5 m in %.1f s (%.1f m after 10 s)", up or -1, B:get_altitude(ALTMODE.GROUND) - hb))
	B:set_thrustergrouplevel(THGROUP.HOVER, 0.5)
	-- ---- nose cone
	B:send_bufferedkey(OAPI_KEY.K)
	proc.wait_simdt(21)
	check("nose", B:get_channel("dgv:nose") == 1, string.format("nose cone open (%.2f) after 21 s", B:get_channel("dgv:nose")))
	B:set_thrustergrouplevel(THGROUP.HOVER, 0)
	-- ---- retro covers (Alt+R; 3.3 s)
	B:send_bufferedkey(OAPI_KEY.R, {alt = true})
	proc.wait_simdt(4)
	check("retro covers", B:get_channel("dgv:rcover") == 1, string.format("retro covers open (%.2f) 4 s after Alt+R", B:get_channel("dgv:rcover")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
