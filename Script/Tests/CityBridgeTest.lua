-- Real cities: bridges carry ships (Scenarios/Tests/CityBridgeTest.scn).
-- The decks drawn are the ones that ships meet: GL (delta-glider) is let go
-- 2 m over a deck and must come to rest on it.

local failed = false

local function check(name, cond, msg)
	oapi.write_log("CityBridgeTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end

local DECK = 6

-- the widest deck piece near, at least so high over the ground, no tree or wall by it
local function find(h, lng, lat, dist, high)
	local best
	for _, b in ipairs(oapi.city_buildings(h, lng, lat, dist)) do
		if b.kind == DECK and b.width > 12 then
			local top = b.elev + b.height
			local over = top - oapi.surface_elevation(h, b.lng, b.lat)
			if over > high and (not best or b.depth > best.b.depth) then
				local free = #oapi.scatter_objects(h, b.lng, b.lat, 25, true) == 0
				for _, o in ipairs(oapi.city_buildings(h, b.lng, b.lat, 20)) do
					if o.kind ~= DECK and o.elev + o.height > top + 0.2 then free = false end
				end
				if free then best = {b = b, top = top, over = over} end
			end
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
	-- (as it stands on the ground, lifted over the deck, moving with the
	-- ground; the attitude set again a frame later: a status does not hold it)
	local gp = ves:get_globalpos()
	local x = vec.sub(ves:local2global({x = 1, y = 0, z = 0}), gp)
	local y = vec.sub(ves:local2global({x = 0, y = 1, z = 0}), gp)
	local z = vec.sub(ves:local2global({x = 0, y = 0, z = 1}), gp)
	local A = {m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z}
	st = ves:get_status(2)
	local r0 = vec.length(st.rpos)
	local r1 = R + t.top + stand + 2.0
	st.status = 0
	st.rvel = vec.mul(st.rvel, r1 / r0)
	st.rpos = vec.mul(st.rpos, r1 / r0)
	st.arot = {x = math.atan2(A.m23, A.m33), y = -math.asin(A.m13), z = math.atan2(A.m12, A.m11)}
	st.vrot = {x = 0, y = 0, z = 0}
	ves:defset_status(st)
	proc.wait_frames(1)
	ves:set_rotationmatrix(A)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 15.0 do proc.wait_frames(1) end
	st = ves:get_status(2)
	local over = vec.length(st.rpos) - R - t.top - stand
	oapi.write_log(string.format("CityBridgeTest: %s: deck %.0f x %.1f m, %.1f m over the ground at %.5f %.5f; GL rests %.2f m over it", name, b.width, b.depth, t.over, math.deg(b.lng), math.deg(b.lat), over))
	if math.abs(over) >= 0.6 then
		local q, u = ves:get_equpos(), ves:get_status(2)
		oapi.write_log(string.format("CityBridgeTest:   GL at %.1f E %.1f N, pitch %.1f bank %.1f, status %d", (q.lng - b.lng) * R * math.cos(b.lat), (q.lat - b.lat) * R,
			math.deg(ves:get_pitch()), math.deg(ves:get_bank()), u.status))
	end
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
	rest("Thames", h, math.rad(-0.1219), math.rad(51.5009), 500, 3.0)
	rest("Freeway", h, math.rad(-95.3725), math.rad(29.7685), 900, 4.0)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then
	oapi.write_log("CityBridgeTest: ERROR " .. tostring(err))
	failed = true
end
oapi.exit(failed and 1 or 0)
