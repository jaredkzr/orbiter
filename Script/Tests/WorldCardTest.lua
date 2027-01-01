-- The world card (Src/Orbiter/WorldCard.h; Scenarios/Tests/WorldCardTest.scn):
-- measured values unmarked, the others Estimated or Assumed; a ship's hover
-- margin from its weight and its engines in the air there.

local failed = false
local function log(s) oapi.write_log("WorldCardTest: " .. s:gsub("%%", "%%%%")) end
local function check(name, cond, msg)
	log((cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end

local function main()
	proc.wait_frames(5)
	local function card(name, v) return oapi.get_worldcard(oapi.get_objhandle(name), v and v:get_handle()) end
	local function text(c)
		local t = {}
		for _, k in ipairs({"Star", "Type", "Mass", "Radius", "Gravity", "Temperature", "Luminosity", "Air", "Surface", "Rotation", "Hover margin"}) do
			if c[k] then t[#t + 1] = k .. ": " .. c[k].value .. (c[k].source ~= "" and " (" .. c[k].source .. ")" or "") end
		end
		return table.concat(t, "; ")
	end
	for _, n in ipairs({"Sun", "Mercury", "Venus", "Earth", "Moon", "Mars", "Phobos", "Jupiter", "Io", "Titan", "Triton", "Vesta", "Proxima", "Proxima b", "Proxima d", "TRAPPIST-1 b", "TRAPPIST-1 e", "TRAPPIST-1 f", "Epsilon Eridani b", "Nyx", "Crab"}) do
		local h = oapi.get_objhandle(n)
		if h then log(n .. " - " .. text(oapi.get_worldcard(h))) end
	end
	-- what is known of them
	local e = card("Earth")
	local clean = true
	for _, r in pairs(e) do clean = clean and r.source == "" end
	check("earth", clean and e.Gravity.value == "1.00 g" and e.Air.value:match("^Nitrogen and oxygen, 101 kPa") and e.Rotation.value == "23.9 h", text(e))
	check("moon", card("Moon").Rotation.value == "Tidally locked" and card("Moon").Air.value == "None", text(card("Moon")))
	check("mars", card("Mars").Air.value:match("^Carbon dioxide, %d+ Pa") ~= nil, card("Mars").Air.value)
	check("jupiter", card("Jupiter").Surface.value == "None" and card("Jupiter").Air.value:match("^Hydrogen and helium") ~= nil, text(card("Jupiter")))
	local b = card("Proxima b")
	check("proxima b", b.Gravity.source == "Estimated" and b.Radius.source == "Estimated" and b.Air.source == "Assumed" and b.Surface.source == "Assumed"
		and b.Rotation.source == "Assumed" and b.Star.value:match("^Proxima Centauri, M5"), text(b))
	local t = card("TRAPPIST-1 b") -- (a transiting planet: mass and size measured; JWST saw no air)
	check("trappist b", t.Gravity.source == "" and t.Radius.source == "" and t.Air.source == "" and t.Air.value == "None" and t.Temperature.source == "Estimated", text(t))
	-- the hover margin: lift in that air over the weight
	local G = 6.67259e-11
	for _, n in ipairs({"Full", "Light"}) do
		local v = vessel.get_interface(n)
		for _, w in ipairs({"Earth", "Moon", "TRAPPIST-1 e", "Proxima b"}) do
			local h = oapi.get_objhandle(w)
			local g = G * oapi.get_mass(h) / oapi.get_size(h) ^ 2
			local m = card(w, v)["Hover margin"].value
			log(string.format("%s, %.1f t, on %s (%.2f m/s2): %s", n, v:get_mass() / 1e3, w, g, m))
			-- (146 kN at sea level, 182 in space; none of it is there while the doors are shut)
			local atm = w ~= "Moon"
			local per = tonumber(m:match("^%+(%d+)%%")) or -(tonumber(m:match("^\226\136\146(%d+)%%")) or 999)
			local lift = (1 + per / 100) * v:get_mass() * g
			check(n .. " on " .. w, lift > (atm and 142e3 or 170e3) and lift < (atm and 150e3 or 190e3), string.format("%s: lifts %.0f kN", m, lift / 1e3))
		end
	end
	check("full on TRAPPIST-1 e", card("TRAPPIST-1 e", vessel.get_interface("Full"))["Hover margin"].value:match("t too heavy$") ~= nil, card("TRAPPIST-1 e", vessel.get_interface("Full"))["Hover margin"].value)
	local vv = card("Venus", vessel.get_interface("Light"))["Hover margin"] -- (its air chokes the engines: still said)
	check("none left on Venus", vv ~= nil and vv.value == "\226\136\146100%", vv and vv.value or "no row")
	check("no ship", oapi.get_worldcard(oapi.get_objhandle("Earth"), oapi.get_objhandle("Moon"))["Hover margin"] == nil, "a moon in a ship's place: no margin")
	check("none on Jupiter", card("Jupiter", vessel.get_interface("Full"))["Hover margin"] == nil, "no surface")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
