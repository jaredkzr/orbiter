-- [basebuilder] A player's base in a city with a map (Src/Orbiter/GroundClearing.h,
-- Scenarios/Tests/CityBaseTest.scn): where it is built the streets end, houses, trees,
-- cars, lamps, paved ground and raised roads are gone; also between two pieces that
-- stand close together; all is back when they are removed.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local C = dofile("Script/Tests/BaseClearCommon.lua")
local T = B.new("CityBaseTest")

local CLEARED, STREET = 254, 4.0 -- (oapiCityLandMap; GroundClearing CLEAR_STREET)
local DECK = { [5]=true, [6]=true } -- (kinds of buildings: bridges, raised roads)
local FLAT = { [3]=true, [4]=true, [6]=true, [7]=true, [8]=true, [9]=true, [10]=true, [11]=true } -- (drives, paths, paved ground)

local function go(h, lng, lat)
	local v = vessel.get_focusinterface()
	local st = v:get_status(2)
	st.status, st.rbody = 1, h
	st.surf_lng, st.surf_lat, st.surf_hdg = lng, lat, 0
	v:defset_status(st)
	proc.wait_frames(5)
end

-- all about a place as numbers: how many of each, and a sum over their places
local function about(h, lng, lat, r0, r1)
	local t = {}
	for name, l in pairs{ houses = oapi.city_buildings(h, lng, lat, r1), streets = oapi.city_streets(h, lng, lat, r1), props = oapi.city_props(h, lng, lat, r1), scatter = oapi.scatter_objects(h, lng, lat, r1) } do
		local n, sum = 0, 0
		for _, o in ipairs(l) do
			if o.dist >= r0 and not (name == "houses" and DECK[o.kind]) then n, sum = n + 1, (sum + math.floor(o.lng * 1e10) % 1000003 + 3 * (math.floor(o.lat * 1e10) % 1000003)) % 2147483647 end
		end
		t[name] = { n, sum }
	end
	t.decks = { 0, 0 } -- (counted: their tilt follows the ground, which a base levels far about)
	for _, o in ipairs(oapi.city_buildings(h, lng, lat, r1)) do if o.dist >= r0 and DECK[o.kind] then t.decks[1] = t.decks[1] + 1 end end
	return t
end
local function same(a, b)
	local s = ""
	for k, v in pairs(a) do if v[1] ~= b[k][1] or v[2] ~= b[k][2] then s = s .. string.format(" %s %d, now %d;", k, v[1], b[k][1]) end end
	return s == "", s
end

-- what stands on the ground the footprints clear
local function left(h, lng, lat, rects)
	local R = oapi.get_size(h)
	local function dist(o, dl)
		local x, z = C.xz(R, lng, lat, o.lng, o.lat)
		if dl then x, z = x - math.cos(o.hdg) * dl, z + math.sin(o.hdg) * dl end
		local d = 1e9
		for _, r in ipairs(rects) do d = math.min(d, C.dist(r, x, z)) end
		return d
	end
	local ns, np, nh, nt = 0, 0, 0, 0
	for _, s in ipairs(oapi.city_streets(h, lng, lat, 250)) do
		local n = s.raised and 0 or 4 -- (a raised one's pieces are there or not, by their middle)
		for i = -n, n do if dist(s, i / 8 * s.length) < STREET - 0.3 + 0.5 * s.width + s.walk then ns = ns + 1; break end end
	end
	for _, p in ipairs(oapi.city_props(h, lng, lat, 250)) do if not FLAT[p.kind] and dist(p) < C.MARGIN then np = np + 1 end end
	for _, b in ipairs(oapi.city_buildings(h, lng, lat, 250)) do if dist(b) < STREET then nh = nh + 1 end end
	for _, o in ipairs(oapi.scatter_objects(h, lng, lat, 250)) do if dist(o) < 7.9 then nt = nt + 1 end end
	return ns, np, nh, nt
end

-- the nearest piece of a street to a place that f likes
local function street(h, lng, lat, radius, f)
	local best
	for _, s in ipairs(oapi.city_streets(h, lng, lat, radius)) do if f(s) and (not best or s.dist < best.dist) then best = s end end
	return best
end

local function site(name, h, lng, lat, f)
	go(h, lng + 0.0004, lat)
	local R = oapi.get_size(h)
	local s = street(h, lng, lat, 900, f)
	T.check(name, s ~= nil, "a street")
	if not s then return end
	lng, lat = s.lng, s.lat
	local base = "City " .. name
	local ok, err = oapi.base_create(h, base, lng, lat)
	B.settle()
	local at0, far0 = about(h, lng, lat, 0, 130), about(h, lng, lat, 250, 500)
	T.log(string.format("%s: within 130 m %d houses, %d streets, %d props, %d trees, %d parts of raised roads", name, at0.houses[1], at0.streets[1], at0.props[1], at0.scatter[1], at0.decks[1]))
	local r1 = C.office_rect(0, 0, 0)
	local ns, np = left(h, lng, lat, { r1 })
	T.check(name, ok and ns > 0 and oapi.city_ground(h, lng, lat) ~= CLEARED, string.format("a street where the office will stand (%d): %s", ns, tostring(err)))

	oapi.base_add_mesh(h, base, "BaseKit\\office", 0, 0, 0)
	B.settle()
	local n1, n2, n3, n4 = left(h, lng, lat, { r1 })
	T.check(name, n1 == 0 and n2 == 0 and n3 == 0 and n4 == 0, string.format("cleared: left %d streets, %d props, %d houses, %d trees", n1, n2, n3, n4))
	T.check(name, oapi.city_ground(h, lng, lat) == CLEARED, "the ground is plain")
	local ok1, why = same(far0, about(h, lng, lat, 250, 500))
	T.check(name, ok1, "250 to 500 m away all as it was" .. why)

	-- a second one, 32 m of open ground between them
	local gap = 32.0
	local z2 = 2.0 * r1.hz + gap
	local function mid() return oapi.city_ground(h, lng + (r1.z + r1.hz + 0.5 * gap) / (R * math.cos(lat)), lat - r1.x / R) end
	local before = mid()
	oapi.base_add_mesh(h, base, "BaseKit\\office", 0, z2, 0)
	B.settle()
	T.check(name, before ~= CLEARED and mid() == CLEARED, string.format("between the two: ground %s, now %s", tostring(before), tostring(mid())))
	n1, n2, n3, n4 = left(h, lng, lat, { r1, C.office_rect(0, z2, 0), { x = r1.x, z = r1.z + 0.5 * z2, hx = r1.hx - 10, hz = 0.5 * gap, rot = 0 } })
	T.check(name, n1 == 0 and n2 == 0 and n3 == 0 and n4 == 0, string.format("both and between them: left %d streets, %d props, %d houses, %d trees", n1, n2, n3, n4))

	oapi.base_remove_object(h, base, 1)
	oapi.base_remove_object(h, base, 0)
	B.settle()
	ok1, why = same(at0, about(h, lng, lat, 0, 130))
	T.check(name, ok1 and oapi.city_ground(h, lng, lat) ~= CLEARED, "removed: all is back" .. why)
end

T.run(function()
	proc.wait_frames(2)
	local h = oapi.get_objhandle("Earth")
	local function ground(s) return not s.raised and s.class >= 2 and s.class <= 5 and s.length > 15 end
	site("Manhattan", h, math.rad(-73.9870), math.rad(40.7480), ground)
	site("Orlando", h, math.rad(-81.3450), math.rad(28.5700), ground)
	site("Paris", h, math.rad(2.3600), math.rad(48.8690), ground)
	site("Raised", h, math.rad(-81.3850), math.rad(28.5450), function(s) return s.raised and s.class <= 1 end)
end)
