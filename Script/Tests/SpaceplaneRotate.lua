-- [r19] design 19 acceptance fix group C (M1, M2): Creator spaceplanes on the runway (Scenarios/Tests/SpaceplaneRotate.scn).
-- AccDGHome (the acceptance tester's DG lookalike, Tests/Kit/AccDGHome) and CalibDG (Tests/Kit/CalibDG), both Future tech,
-- and KitPlane (Legacy, kit parts):
-- - M1: the spaceplanes start with their control surfaces connected to the stick (get_adcmode 7, as the stock DG's
--   scenarios start it), the Legacy plane as Orbiter starts any ship (0), a spaceplane whose scenario says AFCMODE 0 off;
--   a spaceplane switched off and saved: its block says AFCMODE 0, one left on AFCMODE 7 - and the saved scenario, written
--   to Scenarios/SpaceplaneRotateLoad.scn, loads the one saved off as off (Scenario.SpaceplaneRotateLoad);
-- - M2: each spaceplane, from the SLF 33 start (the hangar's "Runway"), tanks full, full main thrust, the stick held fully
--   back from brake release, the nose wheel on the runway heading by the rudder: the nose comes up (pitching up faster
--   than 1 deg/s, still on its wheels) within 10 percent of the Creator's VR read-out (VR below; Creator.Calib "[r19]
--   accfix C" holds the read-out at these values). AccDGHome's VR is its elevators' (its main wheels far ahead of its
--   lift), CalibDG's its wing's.

local failed = false
local function log(s) oapi.write_log("SpaceplaneRotate: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function wrap(d) return (d + 180) % 360 - 180 end

-- [m/s] the Creator's VR read-out (Figures::vTakeoff: the higher of the wing's speed and the elevators' - the speed at
-- which the elevators, fully up, raise the nose about the main wheels), tanks full
local SHIPS = {
	{ name = "ADG", VR = 128.3 },
	{ name = "CDG", VR = 86.3 },
}
local RWY_LNG, RWY_LAT, RWY = -80.6825040, 28.5968040, 330.01 -- SLF 33, the hangar's Runway start
local NOSE_RATE = 1.0 -- [deg/s] pitching up faster than this on its wheels: the nose comes up (the struts' own give is slower)

local earth, R

local function place(v, lng, lat, hdg)
	local st = v:get_status(2)
	st.status = 1
	st.rbody = earth
	st.surf_lng, st.surf_lat, st.surf_hdg = math.rad(lng), math.rad(lat), math.rad(hdg) % (2 * math.pi)
	st.arot = {x = 10, y = 0, z = 0}
	v:defset_status(st)
end

-- the take-off roll, the stick held fully back from brake release: the speed at which the nose comes up (nil: not before
-- 1.6 x VR or the runway's end)
local function roll(v, vr)
	place(v, RWY_LNG, RWY_LAT, RWY)
	v:set_adclevel(AIRCTRL.ELEVATOR, 0); v:set_adclevel(AIRCTRL.ELEVATORTRIM, 0); v:set_adclevel(AIRCTRL.RUDDER, 0); v:set_adclevel(AIRCTRL.AILERON, 0)
	proc.wait_simdt(3)
	local p0 = math.deg(v:get_pitch())
	local e0 = oapi.global_to_equ(earth, v:get_globalpos())
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	v:set_adclevel(AIRCTRL.ELEVATOR, 1)
	local t0, vnose, dist, pnose = oapi.get_simtime(), nil, 0, p0
	while oapi.get_simtime() - t0 < 120 do
		proc.wait_frames(1)
		local spd = v:get_airspeed()
		local e = oapi.global_to_equ(earth, v:get_globalpos())
		dist = math.sqrt(((e.lat - e0.lat) * R) ^ 2 + ((e.lng - e0.lng) * R * math.cos(e0.lat)) ^ 2)
		local w = v:get_angvel()
		if v:get_groundcontact() then
			v:set_adclevel(AIRCTRL.RUDDER, clamp(-1.5 * math.rad(wrap(math.deg(v:get_yaw()) - RWY)) + 0.6 * w.y, -1, 1))
			if oapi.get_simtime() - t0 > 2 and math.deg(w.x) > NOSE_RATE then vnose = spd; pnose = math.deg(v:get_pitch()); break end
		end
		if spd > 1.6 * vr or dist > 4300 then break end
	end
	v:set_thrustergrouplevel(THGROUP.MAIN, 0)
	v:set_adclevel(AIRCTRL.ELEVATOR, 0); v:set_adclevel(AIRCTRL.RUDDER, 0)
	log(string.format("%s (%.0f kg), the stick fully back from release: the nose (stand %.2f deg) comes up at %s m/s, %.0f m down the runway (pitch %.2f deg)",
		v:get_name(), v:get_mass(), p0, vnose and string.format("%.1f", vnose) or "never", dist, pnose))
	return vnose
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local ADG, CDG, KP = vessel.get_interface("ADG"), vessel.get_interface("CDG"), vessel.get_interface("KP")
	proc.wait_frames(2)

	-- ---- M1: the control surfaces at the start
	check("surfaces", ADG:get_adcmode() == 7 and CDG:get_adcmode() == 7,
		string.format("the spaceplanes' control surfaces on at the start: AccDGHome %d, CalibDG %d (7: all three)", ADG:get_adcmode(), CDG:get_adcmode()))
	check("legacy", KP:get_adcmode() == 0, string.format("the Legacy plane's off, as Orbiter starts any ship: %d", KP:get_adcmode()))
	local ADG0 = vessel.get_interface("ADG0")
	check("scenario", ADG0:get_adcmode() == 0, string.format("a spaceplane whose scenario says AFCMODE 0 starts off: %d", ADG0:get_adcmode()))
	ADG:set_adcmode(0)
	oapi.save_scenario("SpaceplaneRotateSaved", "accfix C: AFCMODE kept")
	local f = io.open("Scenarios/SpaceplaneRotateSaved.scn", "r")
	local text = f and f:read("*a") or ""
	if f then f:close() end
	os.remove("Scenarios/SpaceplaneRotateSaved.scn")
	-- (the saved scenario, its script Scenario.SpaceplaneRotateLoad's: it loads the ship saved off and checks it is off)
	local load = text:gsub("\n%s*Script [^\n]*", "")
	load = load:gsub("BEGIN_ENVIRONMENT\n", "BEGIN_ENVIRONMENT\n  Script Tests/SpaceplaneRotateLoad\n", 1)
	local g = io.open("Scenarios/SpaceplaneRotateLoad.scn", "w")
	if g then g:write(load); g:close() end
	check("written", g ~= nil and load:find("Tests/SpaceplaneRotateLoad", 1, true) ~= nil, "the saved scenario written for Scenario.SpaceplaneRotateLoad")
	local function block(name) return text:match("\n" .. name .. ":[^\n]*\n(.-)\nEND\n") or "" end
	local function afc(name) return block(name):match("AFCMODE%s+(%d+)") end
	check("saved", afc("ADG") == "0" and afc("CDG") == "7" and afc("KP") == nil,
		string.format("saved: AccDGHome switched off says AFCMODE %s (0), CalibDG %s (7), KitPlane %s (none)", tostring(afc("ADG")), tostring(afc("CDG")), tostring(afc("KP"))))
	ADG:set_adcmode(7)

	-- ---- M2: rotation at VR
	local park = { ADG = { -80.0900, 28.0000, 90 }, CDG = { -80.0300, 28.0000, 90 } }
	for _, s in ipairs(SHIPS) do
		for n, p in pairs(park) do place(vessel.get_interface(n), p[1], p[2], p[3]) end
		local v = vessel.get_interface(s.name)
		local vn = roll(v, s.VR)
		check("rotate", vn ~= nil and math.abs(vn / s.VR - 1) <= 0.1, string.format("%s: the nose comes up at %s m/s, VR %.1f m/s the read-out (within 10 percent: %.1f .. %.1f)",
			s.name, vn and string.format("%.1f", vn) or "never", s.VR, 0.9 * s.VR, 1.1 * s.VR))
		place(v, park[s.name][1], park[s.name][2], park[s.name][3])
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
