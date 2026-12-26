-- Real cities: the map keeps clear of the bases, and is given up when the
-- ship has left (Scenarios/Tests/CityMapTest.scn; ORBITER_CITYMAP_KEEP: how
-- long it is kept [s]).

local failed = false

local function check(name, cond, msg)
	oapi.write_log("CityMapTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end

local function near(h, lng, lat, dist)
	return #oapi.city_buildings(h, math.rad(lng), math.rad(lat), dist), #oapi.city_streets(h, math.rad(lng), math.rad(lat), dist)
end

-- a town as a number: every building's place, size and looks
local function print_of(h, lng, lat, dist)
	local n, sum = 0, 0
	for _, b in ipairs(oapi.city_buildings(h, math.rad(lng), math.rad(lat), dist)) do
		n = n + 1
		sum = (sum + math.floor(b.lng * 1e9) + 3 * math.floor(b.lat * 1e9) + 7 * math.floor(b.height * 1000) + 11 * math.floor(b.width * 1000) + b.seed) % 2147483647
	end
	return n, sum
end

local function go(h, lng, lat)
	local ves = vessel.get_interface("GL")
	local st = ves:get_status(2)
	st.status, st.rbody = 1, h
	st.surf_lng, st.surf_lat, st.surf_hdg = math.rad(lng), math.rad(lat), 0
	ves:defset_status(st)
	proc.wait_frames(5)
end

-- waits until so many maps are left, at most most s of real time
local function maps(h, want, most)
	local t0 = oapi.get_systime()
	while oapi.city_maps(h) ~= want and oapi.get_systime() - t0 < most do proc.wait_frames(5) end
	return oapi.city_maps(h), oapi.get_systime() - t0
end

local function main()
	proc.wait_frames(2)
	local h = oapi.get_objhandle("Earth")

	-- Cape Canaveral, in the middle of the map of Titusville
	local b, s = near(h, -80.8080, 28.6120, 800)
	check("Titusville", b > 100 and s > 100, string.format("has %d buildings, %d pieces of streets", b, s))
	for _, p in ipairs{ {"VAB", -80.6508, 28.5860, 900}, {"Launch pad 39A", -80.6041, 28.6083, 350}, {"Runway, middle", -80.6945, 28.6150, 600}, {"Runway, north", -80.7065, 28.6325, 600}, {"Runway, south", -80.6825, 28.5975, 600} } do
		b, s = near(h, p[2], p[3], p[4])
		check(p[1], b == 0 and s == 0, string.format("is clear within %d m: %d buildings, %d pieces of streets", p[4], b, s))
	end
	local n0, f0 = print_of(h, -80.8080, 28.6120, 1500)
	check("maps", oapi.city_maps(h) == 1, string.format("in memory at the Cape: %d", oapi.city_maps(h)))

	-- away to Paris: its map comes, the first one goes
	go(h, 2.3400, 48.8900)
	b, s = near(h, 2.3400, 48.8600, 800)
	check("Paris", b > 100 and s > 100, string.format("has %d buildings, %d pieces of streets", b, s))
	local n, t = maps(h, 1, 40)
	check("maps", n == 1, string.format("in memory at Paris: %d after %.0f s", n, t))
	local k = near(h, 2.3400, 48.8600, 800)
	check("Paris", k == b, "is still there")

	-- far from both, then back: the same town again
	go(h, -140.0, 60.0)
	n, t = maps(h, 0, 40)
	check("maps", n == 0, string.format("in memory in the wilds: %d after %.0f s", n, t))
	go(h, -80.6758, 28.5227)
	local n1, f1 = print_of(h, -80.8080, 28.6120, 1500)
	check("Titusville", n0 == n1 and f0 == f1, string.format("is the same as before: %d and %d buildings", n0, n1))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then
	oapi.write_log("CityMapTest: ERROR " .. tostring(err))
	failed = true
end
oapi.exit(failed and 1 or 0)
