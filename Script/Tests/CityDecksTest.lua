-- Every bridge over water in the cities' maps (Scenarios/Tests/CityDecksTest.scn): the deck
-- drawn and met, and the street its cars and lamps stand on, are over the water, at one height.
local failed = false
local function log(s) oapi.write_log("CityDecksTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local RAD = math.pi / 180
local DECK, CLEAR = 6, 0.6 -- (the kind; [m] a deck's top over the water, at least)
local MAPS = { -- (name, middle, half its height and width [deg]: the .ocm files' headers)
	{ "Paris", 2.3522, 48.8566, 0.1799, 0.2734 },
	{ "Tokyo", 139.74, 35.68, 0.1979, 0.2436 },
	{ "New York", -73.96, 40.73, 0.1979, 0.2611 },
	{ "Orlando", -81.4, 28.5, 0.1979, 0.2251 },
	{ "Titusville", -80.72, 28.47, 0.2248, 0.2558 },
	{ "Houston", -95.45, 29.76, 0.2158, 0.2486 },
	{ "London", -0.088, 51.489, 0.2064, 0.4268 },
}
local STEP = 1000.0

local function main()
	proc.wait_frames(3)
	local earth = oapi.get_objhandle("Earth")
	local R = oapi.get_size(earth)
	for _, m in ipairs(MAPS) do
		local name, lng0, lat0 = m[1], m[2] * RAD, m[3] * RAD
		local dla, dlo = STEP / R, STEP / (R * math.cos(lat0))
		local nj, ni = math.floor(m[4] * RAD / dla), math.floor(m[5] * RAD / dlo)
		local streets, wetStreets, decks, wetDecks = 0, 0, 0, 0
		local sunkS, sunkD, off, far, low, where = 0, 0, 0, 0, 1e9, ""
		local worst = {}
		for j = -nj, nj do
			for i = -ni, ni do
				local la, lo = lat0 + j * dla, lng0 + i * dlo
				local here = {}
				for _, s in ipairs(oapi.city_streets(earth, lo, la, 0.75 * STEP)) do
					if s.raised and math.abs(s.lat - la) <= 0.5 * dla and math.abs(s.lng - lo) <= 0.5 * dlo then
						local w, level = oapi.is_water(earth, s.lng, s.lat)
						streets = streets + 1
						if w then
							wetStreets = wetStreets + 1
							here[#here+1] = s
							if s.elev - level < CLEAR then sunkS = sunkS + 1 end
						end
					end
				end
				if #here > 0 then
					local d = {}
					for _, b in ipairs(oapi.city_buildings(earth, lo, la, 0.75 * STEP, 11.9)) do
						if b.kind == DECK and math.abs(b.lat - la) <= 0.55 * dla and math.abs(b.lng - lo) <= 0.55 * dlo then
							d[#d+1] = b
							if math.abs(b.lat - la) <= 0.5 * dla and math.abs(b.lng - lo) <= 0.5 * dlo then
								local w, level, bed = oapi.is_water(earth, b.lng, b.lat)
								decks = decks + 1
								if w then
									wetDecks = wetDecks + 1
									local over = b.elev + b.height - level
									if over < CLEAR then
										sunkD = sunkD + 1
										worst[#worst+1] = { over, string.format("deck %.2f m over the water at %.5f %.5f: top %.2f, water %.2f, bed %.2f, ground %.2f, %.0f x %.0f m", over, b.lng / RAD, b.lat / RAD, b.elev + b.height, level, bed or 0, oapi.surface_elevation(earth, b.lng, b.lat), b.width, b.depth) }
									end
									if over < low then low, where = over, string.format("%.5f %.5f", b.lng / RAD, b.lat / RAD) end
								end
							end
						end
					end
					-- each street's deck: the one under its middle
					for _, s in ipairs(here) do
						local best, dh = 1e9, 1e9
						for _, b in ipairs(d) do
							local dx, dy = (b.lng - s.lng) * R * math.cos(la), (b.lat - s.lat) * R
							local a = dx * math.sin(b.hdg) + dy * math.cos(b.hdg)
							local c = dx * math.cos(b.hdg) - dy * math.sin(b.hdg)
							if math.abs(a) <= 0.5 * b.width + 0.5 and math.abs(c) < 0.5 * b.depth then
								dh = math.min(dh, math.max(0.0, math.abs(b.elev + b.height - s.elev) - 0.12 * math.abs(a))) -- (heights are of the middles: a ramp's slope)
							end
						end
						if dh > 1e8 then far = far + 1 elseif dh > 0.8 then
							off = off + 1
							if off <= 6 then log(string.format("  street %.2f m off its deck at %.5f %.5f, %.2f m over the water", dh, s.lng / RAD, s.lat / RAD, s.elev - select(2, oapi.is_water(earth, s.lng, s.lat)))) end
						end
					end
				end
			end
			proc.wait_frames(1)
		end
		table.sort(worst, function(a, b) return a[1] < b[1] end)
		log(string.format("%s: %d raised pieces of streets, %d over water, %d of them lower than %.1f m over it; %d pieces of decks, %d over water, %d too low, the lowest %.2f m at %s; streets not on their deck: %d by height, %d without one",
			name, streets, wetStreets, sunkS, CLEAR, decks, wetDecks, sunkD, low, where, off, far))
		for i = 1, math.min(6, #worst) do log("  " .. worst[i][2]) end
		check(name, wetDecks > 0, "has bridges over water")
		-- (a few foot bridges stand on what the map has as land and the height data as sea)
		check(name, sunkD <= wetDecks * 0.005 and sunkS <= wetStreets * 0.005, "no deck, no street of a bridge in the water")
		check(name, off <= wetStreets * 0.01, "streets on their decks")
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
