-- One ship to Proxima b and home (Scenarios/Tests/RelRoundTripTest.scn, and from
-- its save Scenario.RelRoundTripBackTest): the targets picked as the pilot does
-- ("suited": the arrival by the target), a star first; saved in mid-cruise
-- (Scenarios/Tests/RelRoundTrip.scn, build tree). The second run: loaded in
-- mid-cruise, the arrival in orbit about Proxima b, Earth picked there with no
-- ship to aim at, saved edits kept, the arrival in orbit about the Earth.

local failed = false
local function log(s) oapi.write_log("RelRoundTripTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C, G0, YEAR = 299792458.0, 9.80665, 365.25 * 86400
local SAVE, SHIPWARP, EDITED = "Tests/RelRoundTrip", 1e6, 654e3

local function until_(cond, limit)
	local t0 = oapi.get_systime()
	repeat proc.wait_frames(1) until cond() or oapi.get_systime() - t0 > limit
end

local v, hv
local function info() return oapi.reltrip_info(hv) end
local function orbit(name) -- (the orbit it is in, above the body it goes about)
	local b = v:get_gravityref()
	local el, R = v:get_elements(), oapi.get_size(b)
	return oapi.get_objname(b) == name, (el.a * (1 - el.e) - R) / 1e3, (el.a * (1 + el.e) - R) / 1e3
end

local function fly(name) -- on to the arrival
	local ri
	until_(function()
		ri = info()
		if oapi.get_shipwarp() == 0 and (ri.phase == "Accelerating" or ri.phase == "Coasting") and ri.time > 1e6 then oapi.set_shipwarp(SHIPWARP) end
		return ri.phase == "Arrived" or ri.phase == "No trip" or ri.phase == "Idle"
	end, 120)
	local alt = ri.alt / 1e3
	local right, pe, ap = orbit(name)
	check("arrived " .. name, ri.phase == "Arrived" and right and math.abs(pe - alt) < 0.05 * alt and math.abs(ap - alt) < 0.05 * alt,
		string.format("%s: orbit %.1f x %.1f km, %.0f km asked for", ri.phase, pe, ap, alt))
	check("warp off " .. name, oapi.get_tacc() == 1 and oapi.get_shipwarp() == 0, "real time")
end

local function out()
	local b = oapi.get_objhandle("Proxima b")
	-- (a star first: its distance is not the planet's altitude)
	oapi.reltrip_set(hv, {star = "Proxima Centauri", arrival = "suited"})
	local s = info()
	check("star", s.arrival == "rest" and s.alt > 1e9, string.format("%s, %.3g km", s.arrival, s.alt / 1e3))
	oapi.reltrip_set(hv, {target = b, arrival = "suited"})
	s = info()
	check("planet", s.target == b and s.arrival == "orbit" and s.alt >= 200e3 and s.alt <= 1000e3, string.format("%s, %.0f km", s.arrival, s.alt / 1e3))
	-- what the pilot sets stays when the same target is picked again; another one has its own
	oapi.reltrip_set(hv, {target = b, arrival = "flyby", alt = 777e3})
	oapi.reltrip_set(hv, {target = b, arrival = "suited"})
	s = info()
	check("edits stay", s.arrival == "flyby" and math.abs(s.alt - 777e3) < 1, string.format("%s, %.0f km", s.arrival, s.alt / 1e3))
	for _, t in ipairs({{"Moon", "orbit"}, {"Jupiter", "orbit"}, {"Phobos", "rest"}, {"Sun", "rest"}, {"TRAPPIST-1 b", "orbit"}}) do
		oapi.reltrip_set(hv, {target = t[1], arrival = "suited"})
		s = info()
		check("suited " .. t[1], s.arrival == t[2], string.format("%s, %.0f km", s.arrival, s.alt / 1e3))
	end
	oapi.reltrip_set(hv, {target = b, arrival = "suited"})
	check("edit", oapi.reltrip_set(hv, {target = b, arrival = "orbit", alt = EDITED}) and math.abs(info().alt - EDITED) < 1, string.format("%.0f km", info().alt / 1e3)) -- (the pilot's own altitude, saved with the trip)
	check("one ship", vessel.get_count() == 1, "no other ship")
	check("engage", oapi.reltrip_engage(hv, true), info().message)
	until_(function() return info().phase == "Accelerating" end, 30)
	until_(function()
		if oapi.get_shipwarp() == 0 and info().phase == "Accelerating" then oapi.set_shipwarp(SHIPWARP) end
		return oapi.get_relstate(hv).clockofs < -0.5 * YEAR
	end, 60)
	s = info()
	check("cruise", s.phase == "Accelerating" or s.phase == "Coasting" or s.phase == "Decelerating", string.format("%s, %.3f ly to go", s.phase, s.distance / (C * YEAR)))
	check("save", oapi.savescenario(SAVE, "Saved by RelRoundTripTest"), "saved on the way")
end

local function back()
	local b, earth = oapi.get_objhandle("Proxima b"), oapi.get_objhandle("Earth")
	local s = info()
	check("loaded", s.target == b and s.arrival == "orbit" and s.distance > 0.1 * C * YEAR and s.phase ~= "Idle",
		string.format("%s, %.3f ly to go", s.phase, s.distance / (C * YEAR)))
	check("loaded clock", oapi.get_relstate(hv).clockofs < -0.5 * YEAR, string.format("%.3f years", oapi.get_relstate(hv).clockofs / YEAR))
	oapi.reltrip_set(hv, {target = b, arrival = "suited"}) -- (picked again: the edit stays)
	check("saved edit", math.abs(info().alt - EDITED) < 1, string.format("%.0f km", info().alt / 1e3))
	fly("Proxima b")
	oapi.reltrip_set(hv, {target = earth, arrival = "suited"})
	s = info()
	check("home", s.target == earth and s.arrival == "orbit" and s.alt >= 200e3 and s.alt <= 1000e3 and s.ok and s.time > 4 * YEAR,
		string.format("%s, %.0f km, %.3f years", s.arrival, s.alt / 1e3, s.time / YEAR))
	check("no aid", vessel.get_count() == 1, "no other ship")
	check("engage home", oapi.reltrip_engage(hv, true), info().message)
	fly("Earth")
	local ofs = oapi.get_relstate(hv).clockofs / YEAR
	check("clocks", ofs < -8 and ofs > -9, string.format("%.3f years younger", -ofs))
end

local function main()
	proc.wait_frames(5)
	v = vessel.get_interface("DV-01"); hv = v:get_handle()
	if info().target == nil then out() else back() end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
