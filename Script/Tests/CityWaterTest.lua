-- The rivers and lakes of the cities' maps as water (Src/Orbiter/CityWater.inl,
-- Scenarios/Tests/CityWaterTest.scn): level, under their banks, a bed under them, the
-- ground drawn at the level the physics have; ships float there. Run with ORBITER_SEA_WIND=5.
local failed = false
local function log(s) oapi.write_log("CityWaterTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local earth, R
local RAD = math.pi / 180
local PLACES = { -- (name, lng, lat, half the side looked at [m], a water of the map there)
	{ "Paris", 2.3375, 48.8583, 3000, 2.3375, 48.8583 },
	{ "Orlando", -81.3730, 28.5437, 3000, -81.3730, 28.5437 },
	{ "Tokyo", 139.7600, 35.6800, 2500 },
	{ "New York", -73.9700, 40.7750, 2500, -73.9632, 40.7857 },
	{ "Houston", -95.3700, 29.7600, 2500 },
	{ "London", -0.1000, 51.5050, 3000, -0.1235, 51.5010 },
	{ "London docks", -0.0100, 51.4980, 3000, -0.0190, 51.5020 },
}
local STEP = 25.0

local function survey(p)
	local name, lng, lat, half = p[1], p[2] * RAD, p[3] * RAD, p[4]
	local n = math.floor(half / STEP)
	local dla, dlo = STEP / R, STEP / (R * math.cos(lat))
	local rows, wet, off, steps, high, shallow, deep = {}, 0, 0, 0, 0, 1e9, 0
	local worst, lo, hi, bank, nb, sea = 0, 1e9, -1e9, 1e9, 0, 0
	for j = -n, n do
		local row = {}
		for i = -n, n do
			local la, lo_ = lat + j * dla, lng + i * dlo
			local w, d, bed = oapi.is_water(earth, lo_, la)
			local e = oapi.surface_elevation(earth, lo_, la)
			if w and d == 0 then w = false; sea = sea + 1; e = nil end
			row[i] = { w and d or nil, e }
			if w then
				wet = wet + 1
				if math.abs(e - d) > 0.05 then off = off + 1; worst = math.max(worst, math.abs(e - d)) end
				lo, hi = math.min(lo, d), math.max(hi, d)
				shallow, deep = math.min(shallow, d - bed), math.max(deep, d - bed)
			end
		end
		rows[j] = row
	end
	local big, where, low = 0, "", ""
	for j = -n, n - 1 do for i = -n, n - 1 do
		local a = rows[j][i]
		for _, b in ipairs{ rows[j][i + 1], rows[j + 1][i] } do
			if a[1] and b[1] then
				-- (of one water: wet all the way between them)
				local s, one = math.abs(a[1] - b[1]), true
				if s > 0.25 then
					local dj, di = b == rows[j + 1][i] and 1 or 0, b == rows[j][i + 1] and 1 or 0
					for k = 1, 9 do one = one and (oapi.is_water(earth, lng + (i + di * k / 10) * dlo, lat + (j + dj * k / 10) * dla)) end
				end
				if one then
					if s > big then big, where = s, string.format("%.5f %.5f", (lng + i * dlo) / RAD, (lat + j * dla) / RAD) end
					if s > 0.6 then steps = steps + 1 end -- (a canal down a hill, whose locks are not there)
				end
			elseif a[2] and b[2] and (a[1] or b[1]) then
				local h = a[1] and b[2] - a[1] or a[2] - b[1]
				nb = nb + 1
				if h < bank then bank, low = h, string.format("%.6f %.6f, water %.2f, ground %.2f", (lng + i * dlo) / RAD, (lat + j * dla) / RAD, a[1] or b[1], a[1] and b[2] or a[2]) end
				-- (lowlands at the sea's level: the water is held 0.5 m over it)
				if h < -0.1 and (a[1] or b[1]) > 0.51 then
					high = high + 1
					if high <= 3 then log(string.format("  bank %.2f m under water at %.2f m: %.5f %.5f", -h, a[1] or b[1], (lng + i * dlo) / RAD, (lat + j * dla) / RAD)) end
				end
			end
		end
	end end
	log(string.format("%s: %d points of %g m wet (%d the sea's); levels %.1f to %.1f m; %d not at the ground's level (by %.2f m at most)", name, wet, STEP, sea, lo, hi, off, worst))
	log(string.format("%s: steps over 60 cm: %d (largest %.2f m: %s); depth %.1f to %.1f m; banks: %d looked at, %d lower than the water (lowest %.2f m: %s)", name, steps, big, where, shallow, deep, nb, high, bank, low))
	check(name, wet > 0, "has waters")
	check(name, off <= wet * 0.002, "the ground drawn is at the water's level")
	check(name, steps <= wet * 0.002, "no steps in a water")
	check(name, shallow > 0.3 and deep < 10.1, "beds at a plausible depth")
	check(name, high <= nb * 0.02, "stands under its banks")
	if p[5] then check(name, (oapi.is_water(earth, p[5] * RAD, p[6] * RAD)), "water where it is known") end
end

-- the sea at a city's shore: no pits in it that are dry (the height data go below it there), the ground at its level
local SHORES = { { "Battery", -74.0175, 40.7035 }, { "Hudson", -74.0105, 40.7440 }, { "Tokyo Bay", 139.7720, 35.6480 }, { "Cocoa", -80.7230, 28.3550 } }
local function shore(p)
	local lng, lat, wet, off, dry = p[2] * RAD, p[3] * RAD, 0, 0, 0
	for j = -60, 60 do for i = -60, 60 do
		local la, lo = lat + j * 6.0 / R, lng + i * 6.0 / (R * math.cos(lat))
		local w, d = oapi.is_water(earth, lo, la)
		local e = oapi.surface_elevation(earth, lo, la)
		if w then
			wet = wet + 1
			if d > 0 and math.abs(e - d) > 0.05 then off = off + 1 end
		elseif e < -0.3 then dry = dry + 1 end
	end end
	log(string.format("%s: %d points of 6 m wet, %d not at the ground's level, %d dry and under the sea's level", p[1], wet, off, dry))
	check(p[1], wet > 2000 and off <= wet * 0.002 and dry <= wet * 0.002, "the sea at its shore")
end

local function height(h) return oapi.global_to_equ(earth, oapi.get_globalpos(h)).rad - R end
local function place(v, lng, lat, h) -- (level, still, h over the datum)
	local st = v:get_status(2)
	st.status, st.rbody = 1, earth
	st.surf_lng, st.surf_lat, st.surf_hdg = lng * RAD, lat * RAD, 0
	v:defset_status(st)
	proc.wait_frames(2)
	st = v:get_status(2)
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(earth)))
	st.status = 0
	st.rpos = vec.add(st.rpos, vec.mul(up, h - height(v:get_handle())))
	st.vrot = { x = 0, y = 0, z = 0 }
	v:defset_status(st)
end

local function main()
	proc.wait_frames(3)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	for _, p in ipairs(PLACES) do survey(p); proc.wait_frames(1) end
	for _, p in ipairs(SHORES) do shore(p); proc.wait_frames(1) end
	local ships = { { "PB", 2.3375, 48.8583 }, { "DG", -81.3730, 28.5437 } }
	for _, s in ipairs(ships) do
		s.v = vessel.get_interface(s[1])
		s.w, s.level, s.bed = oapi.is_water(earth, s[2] * RAD, s[3] * RAD)
		check(s[1], s.w, string.format("is over water at %.2f m, %.1f m deep", s.level or 0, (s.level or 0) - (s.bed or 0)))
		if not s.w then return end
		place(s.v, s[2], s[3], s.level + 4)
		s.low = 1e9
	end
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 60 do
		proc.wait_frames(1)
		for _, s in ipairs(ships) do s.low = math.min(s.low, height(s.v:get_handle()) - s.level) end
	end
	for _, s in ipairs(ships) do
		local v, q = s.v, s.v:get_equpos()
		local h, gv = height(v:get_handle()) - s.level, v:get_groundspeedvector(REFFRAME.HORIZON)
		local moved = R * math.sqrt((q.lat - s[3] * RAD)^2 + ((q.lng - s[2] * RAD) * math.cos(q.lat))^2)
		log(string.format("%s: %.2f m over the level (lowest %.2f), pitch %.1f bank %.1f deg, %.3f m/s, moved %.1f m, status %d", s[1], h, s.low, math.deg(v:get_pitch()), math.deg(v:get_bank()), vec.length(gv), moved, v:get_flightstatus()))
		check(s[1], math.abs(h) < 2.5, "floats at the surface")
		check(s[1], math.abs(v:get_bank()) < math.rad(6) and math.abs(v:get_pitch()) < math.rad(15), "upright")
		check(s[1], vec.length(gv) < 0.2, "and lies still")
	end
	-- a wreck lies on the bed: the ship dropped from 1500 m
	local s = ships[1]
	place(s.v, s[2], s[3], s.level + 1500)
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 60 do proc.wait_frames(1) end
	local n, on, under = oapi.get_debriscount(), 0, 0
	for i = 0, n - 1 do
		local g = oapi.global_to_equ(earth, oapi.get_globalpos(oapi.get_debris(i)))
		local w, d, bed = oapi.is_water(earth, g.lng, g.lat)
		if w then
			if g.rad - R < d - 1 then on = on + 1 end
			if g.rad - R < bed - 3 then under = under + 1 end
		end
	end
	log(string.format("PB dropped: %d pieces, %d under water, %d under the bed", n, on, under))
	check("PB", n >= 2 and on >= n / 2, "its wreck sank")
	check("PB", under == 0, "and lies on the bed")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
