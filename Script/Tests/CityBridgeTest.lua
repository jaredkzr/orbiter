-- Real cities: bridges carry ships (Scenarios/Tests/CityBridgeTest.scn).
-- The decks drawn are the ones that ships meet: GL (delta-glider) is let go
-- 2 m over a deck and must come to rest on it.

local failed = false

local function check(name, cond, msg)
	oapi.write_log("CityBridgeTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end

local DECK = 6

-- the widest deck piece near, at least so high over the ground
local function find(h, lng, lat, dist, high)
	local best
	for _, b in ipairs(oapi.city_buildings(h, lng, lat, dist)) do
		if b.kind == DECK and b.width > 12 then
			local top = b.elev + b.height
			local over = top - oapi.surface_elevation(h, b.lng, b.lat)
			if over > high and (not best or b.depth > best.b.depth) then best = {b = b, top = top, over = over} end
		end
	end
	return best
end

local stand -- [m] the ship's centre over the ground it stands on

local function rest(name, h, lng, lat, dist, high)
	local t = find(h, lng, lat, dist, high)
	check(name, t ~= nil, "has a bridge")
	if not t then return end
	local b, R = t.b, oapi.get_size(h)
	local ves = vessel.get_interface("GL")
	local st = ves:get_status(2)
	st.status = 1
	st.rbody = h
	st.surf_lng, st.surf_lat, st.surf_hdg = b.lng, b.lat, b.hdg % (2 * math.pi)
	st.arot = {x = 10, y = 0, z = 0}
	ves:defset_status(st)
	proc.wait_frames(2)
	-- (as it stands on the ground, lifted over the deck, moving with the ground)
	st = ves:get_status(2)
	local r0 = vec.length(st.rpos)
	local r1 = R + t.top + stand + 2.0
	st.status = 0
	st.rvel = vec.mul(st.rvel, r1 / r0)
	st.rpos = vec.mul(st.rpos, r1 / r0)
	ves:defset_status(st)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 15.0 do proc.wait_frames(1) end
	st = ves:get_status(2)
	local over = vec.length(st.rpos) - R - t.top - stand
	oapi.write_log(string.format("CityBridgeTest: %s: deck %.0f x %.1f m, %.1f m over the ground at %.5f %.5f; GL rests %.2f m over it", name, b.width, b.depth, t.over, math.deg(b.lng), math.deg(b.lat), over))
	check(name, math.abs(over) < 0.6, "carries the ship")
	check(name, ves:get_groundspeed() < 0.5, "it stands still")
end

local function main()
	proc.wait_frames(2)
	local h = oapi.get_objhandle("Earth")
	local st = vessel.get_interface("GL"):get_status(2) -- (landed, on dry ground)
	stand = vec.length(st.rpos) - oapi.get_size(h) - oapi.surface_elevation(h, st.surf_lng, st.surf_lat)
	oapi.write_log(string.format("CityBridgeTest: GL stands %.2f m high", stand))
	rest("Seine", h, math.rad(2.3435), math.rad(48.8565), 700, 3.0)
	rest("Freeway", h, math.rad(-95.3725), math.rad(29.7685), 900, 4.0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then
	oapi.write_log("CityBridgeTest: ERROR " .. tostring(err))
	failed = true
end
oapi.exit(failed and 1 or 0)
