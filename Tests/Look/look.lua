-- Helpers of the look survey (Tests/Look/look.py), run in the remote
-- control's interpreter: time of day, cameras, ships.
LOOK = {}
local L = LOOK

local function H (name) return oapi.get_objhandle (name) end
local function basis (a, b)
	local x = vec.unit (a)
	local y = vec.unit (vec.sub (b, vec.mul (x, vec.dotp (b, x))))
	return x, y, vec.crossp (x, y)
end

-- longitude and latitude under the Sun [deg]
function L.subsolar (body)
	local e = oapi.global_to_equ (H (body), oapi.get_globalpos (H ("Sun")))
	return string.format ("%.6f %.6f", math.deg (e.lng), math.deg (e.lat))
end

-- jump in time (landed ships stay where they are)
function L.jump (days) oapi.set_simmjd (oapi.get_simmjd () + days, 1) end

-- the ground camera: az from north to east, pitch up [deg], fov: the whole angle
function L.ground (body, lng, lat, alt, az, pitch, fov, msl)
	oapi.set_cameramode ({mode = "ground", ref = body, lng = lng, lat = lat, alt = alt,
		alt_above_ground = msl and 0 or 1, phi = math.rad (90 - az), tht = math.rad (pitch)})
	oapi.set_cameraaperture (math.rad (fov) / 2)
end

-- a camera about a ship: direction from the ship in its frame, distance in its sizes
function L.about (name, dx, dy, dz, dist, fov)
	local u = vec.unit ({x = dx, y = dy, z = dz})
	oapi.set_cameratarget (H (name), 0)
	oapi.set_cameramode ({mode = "track", trackmode = "relative", reldist = dist,
		phi = math.atan2 (u.x, -u.z), tht = math.asin (-u.y)})
	oapi.set_cameraaperture (math.rad (fov) / 2)
end

local function matrix (g1, g2, g3, l1, l2, l3) -- (ship to global: the ship's l1.. on the global g1..)
	local G, S, c = {g1, g2, g3}, {l1, l2, l3}, {"x", "y", "z"}
	local r = {}
	for i = 1, 3 do for j = 1, 3 do
		local s = 0
		for k = 1, 3 do s = s + G[k][c[i]] * S[k][c[j]] end
		r["m" .. i .. j] = s
	end end
	return r
end

-- a ship's state set (made first if there is none of that name)
local function put (name, class, hb, f)
	if not H (name) then
		oapi.create_vessel (name, class, {rbody = hb, status = 0, rpos = {x = oapi.get_size (hb) * 3, y = 0, z = 0}, rvel = {x = 0, y = 0, z = 100}})
	end
	local v = vessel.get_interface (name)
	local st = v:get_status (2)
	st.rbody = hb
	for k, x in pairs (f) do st[k] = x end
	v:defset_status (st)
end

-- a ship over a body, the Sun sunel degrees over the horizon under it, the
-- Sun in the ship's direction (sx,sy,sz), the zenith as near its up as goes
function L.orbit (name, class, body, alt, sunel, sx, sy, sz)
	local hb = H (body)
	local bp = oapi.get_globalpos (hb)
	local s, n, t = basis (vec.sub (oapi.get_globalpos (H ("Sun")), bp), {x = 0, y = 1, z = 0})
	local e = math.rad (sunel)
	local d = vec.add (vec.mul (s, math.sin (e)), vec.mul (t, math.cos (e)))
	local R = oapi.get_size (hb) + alt
	local v0 = math.sqrt (6.6743e-11 * oapi.get_mass (hb) / R)
	put (name, class, hb, {status = 0, rpos = vec.mul (d, R), rvel = vec.mul (n, v0), vrot = {x = 0, y = 0, z = 0}})
end
function L.turn (name, body, sx, sy, sz)
	local v = vessel.get_interface (name)
	local gp = v:get_globalpos ()
	local g1, g2, g3 = basis (vec.sub (oapi.get_globalpos (H ("Sun")), gp), vec.sub (gp, oapi.get_globalpos (H (body))))
	local l1, l2, l3 = basis ({x = sx, y = sy, z = sz}, {x = 0, y = 1, z = 0})
	v:set_rotationmatrix (matrix (g1, g2, g3, l1, l2, l3))
	v:set_angvel ({x = 0, y = 0, z = 0})
end

-- a ship at rest on the ground
function L.land (name, class, body, lng, lat, hdg)
	put (name, class, H (body), {status = 1, surf_lng = math.rad (lng), surf_lat = math.rad (lat), surf_hdg = math.rad (hdg),
		vrot = {x = 0, y = 0, z = 0}, arot = {x = 10, y = 0, z = 0}})
end

-- a ship in flight: over a place, alt [m] over the mean radius, heading, climb
-- angle, pitch over the path, bank [deg], airspeed [m/s] (the ground's rotation added)
function L.fly (name, class, body, lng, lat, alt, hdg, gam, aoa, bank, speed)
	local hb = H (body)
	local R = oapi.get_size (hb) + alt
	local function P (lo, la, r) return oapi.equ_to_global (hb, {lng = math.rad (lo), lat = math.rad (la), rad = r}) end
	local c, p = oapi.get_globalpos (hb), P (lng, lat, R)
	local up = vec.unit (vec.sub (p, c))
	local east = vec.unit (vec.sub (P (lng + 0.01, lat, R), p))
	east = vec.unit (vec.sub (east, vec.mul (up, vec.dotp (east, up))))
	local north = vec.unit (vec.sub (P (lng, lat + 0.01, R), p))
	north = vec.unit (vec.sub (north, vec.mul (up, vec.dotp (north, up))))
	local h, g, a, b = math.rad (hdg), math.rad (gam), math.rad (aoa), math.rad (bank)
	local fwd = vec.add (vec.mul (north, math.cos (h)), vec.mul (east, math.sin (h)))
	local right = vec.sub (vec.mul (east, math.cos (h)), vec.mul (north, math.sin (h)))
	local vel = vec.mul (vec.add (vec.mul (fwd, math.cos (g)), vec.mul (up, math.sin (g))), speed)
	vel = vec.add (vel, vec.mul (east, 2 * math.pi / oapi.get_planetperiod (hb) * R * math.cos (math.rad (lat))))
	local z = vec.add (vec.mul (fwd, math.cos (g + a)), vec.mul (up, math.sin (g + a)))
	local y0 = vec.sub (vec.mul (up, math.cos (g + a)), vec.mul (fwd, math.sin (g + a)))
	local y = vec.add (vec.mul (y0, math.cos (b)), vec.mul (right, math.sin (b)))
	local x = vec.sub (vec.mul (right, math.cos (b)), vec.mul (y0, math.sin (b)))
	put (name, class, hb, {status = 0, rpos = vec.sub (p, c), rvel = vel, vrot = {x = 0, y = 0, z = 0}})
	LOOK.att = {name, matrix (x, y, z, {x = 1, y = 0, z = 0}, {x = 0, y = 1, z = 0}, {x = 0, y = 0, z = 1})}
end
function L.setatt () -- (after a frame: a new ship's status takes its attitude from arot)
	local v = vessel.get_interface (LOOK.att[1])
	v:set_rotationmatrix (LOOK.att[2]); v:set_angvel ({x = 0, y = 0, z = 0})
end

-- engines
function L.thrust (name, group, level) vessel.get_interface (name):set_thrustergrouplevel (THGROUP[group], level) end
function L.fuel (name, level)
	local v = vessel.get_interface (name)
	for i = 0, v:get_propellantcount () - 1 do
		local p = v:get_propellanthandle (i)
		v:set_propellantmass (p, v:get_propellantmaxmass (p) * level)
	end
end
function L.del () -- (every ship but OBS: stages and boosters are ships too)
	for i = vessel.get_count () - 1, 0, -1 do
		local h = vessel.get_handle (i)
		if h ~= H ("OBS") then oapi.del_vessel (h) end
	end
end
function L.focus (name) oapi.set_focusobject (H (name)) end
function L.agl (name) return vessel.get_interface (name):get_altitude (1) end

-- the camera away from a ship about to be deleted
function L.away () oapi.set_cameratarget (H ("OBS"), 0) end

-- a planet or moon seen from r of its radii, phase degrees from the side the Sun lights
function L.space (body, r, phase, fov)
	oapi.set_cameratarget (H (body), 0)
	local s = vec.unit (vec.sub (oapi.get_globalpos (H ("Sun")), oapi.get_globalpos (H (body))))
	-- (turned about the ecliptic's normal, then 10 degrees over its plane)
	local a, e = math.atan2 (s.z, s.x) + math.rad (phase), math.rad (10)
	local u = {x = math.cos (a) * math.cos (e), y = math.sin (e), z = math.sin (a) * math.cos (e)}
	oapi.set_cameramode ({mode = "track", trackmode = "global", reldist = r, phi = math.atan2 (u.x, -u.z), tht = math.asin (-u.y)})
	oapi.set_cameraaperture (math.rad (fov) / 2)
end
function L.phase (body) -- (the angle Sun - body - camera [deg]: a check)
	local b = oapi.get_globalpos (H (body))
	return math.deg (math.acos (vec.dotp (vec.unit (vec.sub (oapi.get_globalpos (H ("Sun")), b)), vec.unit (vec.sub (oapi.get_cameraglobalpos (), b)))))
end

-- the seat of the focus ship
function L.seat (mode, pos, fov)
	oapi.set_cameramode ({mode = "cockpit", cockpitmode = mode, pos = pos})
	oapi.set_cameraaperture (math.rad (fov) / 2)
end

-- things done every frame (look.py calls LOOK.step before each) until L.free
local each, touched
function L.free () each = nil end
function L.step () if each then each () end end

-- engines on
function L.hold (name, group, level) vessel.get_interface (name):set_thrustergrouplevel (THGROUP[group], level) end

-- a flown ship's attitude kept
function L.keep () each = L.setatt end

-- hovering h over a place, level, the thrust held by the vertical speed
function L.hover (name, body, lng, lat, h)
	local v, hb = vessel.get_interface (name), H (body)
	local g0 = L.agl (name)
	L.fly (name, "", body, lng, lat, v:get_altitude () - g0 + h + 2, 90, 0, 0, 0, 0)
	L.fuel (name, 0.3)
	local hov, last = 0, oapi.get_simtime ()
	each = function ()
		local dt = oapi.get_simtime () - last; last = oapi.get_simtime ()
		local vs = v:get_horizonairspeedvector ().y
		local err = math.max (-2, math.min (2, (h - L.agl (name)) * 0.5)) - vs
		hov = math.max (0, math.min (1, hov + 0.3 * err * dt))
		v:set_thrustergrouplevel (THGROUP.HOVER, math.max (0, math.min (1, hov + 0.15 * err)))
		L.setatt ()
	end
end

-- a ship into the ground (or the sea) at a place: from alt up, dive degrees down, heading north
function L.crash (name, class, body, lng, lat, alt, dive, speed, hold, aoa)
	local R = oapi.get_size (H (body))
	local back = alt / math.tan (math.rad (dive))
	local ground = oapi.surface_elevation (H (body), math.rad (lng), math.rad (lat))
	if body == "Earth" then ground = math.max (0, ground) end -- (the sea, not its bed)
	L.fly (name, class, body, lng, lat - math.deg (back / R), ground + alt, 0, -dive, aoa or 4, 0, speed)
	L.fuel (name, 0.6)
	-- (hold: kept on its path till it touches, where its lift would carry it over the place)
	local v, vz = vessel.get_interface (name), -speed * math.sin (math.rad (dive))
	each = function ()
		if L.broken () then return end
		if hold and v:get_groundcontact () then each = nil return end
		if hold then
			local st = v:get_status (2)
			local up = vec.unit (st.rpos)
			local vs = vec.dotp (st.rvel, up)
			if vs - vz > 5 then hold = false
			else st.rvel = vec.add (st.rvel, vec.mul (up, vz - vs)); v:defset_status (st) end
		end
		L.setatt ()
	end
end
-- a ship touching the ground at a place: from h over it (its own height at rest
-- added), sinking at sink [m/s], attitude held until it touches
function L.touch (name, body, lng, lat, hdg, h, sink, speed, pitch, bank)
	local v, hb = vessel.get_interface (name), H (body)
	local R = oapi.get_size (hb)
	-- (with no air to carry it, it falls besides)
	local g = body == "Earth" and 0 or 6.6743e-11 * oapi.get_mass (hb) / (R * R)
	local back = (g > 0 and (math.sqrt (sink * sink + 2 * g * h) - sink) / g or h / sink) * speed / R
	local lo, la = math.rad (lng) - back * math.sin (math.rad (hdg)) / math.cos (math.rad (lat)), math.rad (lat) - back * math.cos (math.rad (hdg))
	local ground = oapi.surface_elevation (hb, math.rad (lng), math.rad (lat))
	local gam = -math.deg (math.atan2 (sink, speed))
	L.fly (name, "", body, math.deg (lo), math.deg (la), ground + h, hdg, gam, pitch - gam, bank, math.sqrt (sink * sink + speed * speed))
	L.fuel (name, 0.3)
	touched = false
	-- (in air the wings' lift would change its sink rate: held until it touches.
	-- A light touch is over within a step: seen by the jump of its vertical speed)
	local vs0, k = nil, 0
	each = function ()
		local st = v:get_status (2)
		local up = vec.unit (st.rpos)
		local vs = vec.dotp (st.rvel, up)
		k = k + 1
		if v:get_groundcontact () or (k > 3 and vs - vs0 > 0.3 * sink + 0.1) then
			touched = string.format ("%.2f m up, %.2f to %.2f m/s, frame %d%s", L.agl (name), vs0 or 0, vs, k, v:get_groundcontact () and ", contact" or ""); each = nil
			return
		end
		vs0 = vs
		if g == 0 then
			st.rvel = vec.add (st.rvel, vec.mul (up, -sink - vs)); v:defset_status (st)
			vs0 = -sink
		end
		L.setatt ()
	end
end
function L.touched () return touched end
function L.broken () return oapi.get_debriscount () >= 3 end

-- a crash without the ground: two ships at each other, closing at speed [m/s] (they meet after t [s])
function L.collide (class, body, alt, sunel, speed, t)
	L.orbit ("S", class, body, alt, sunel, 0.3, 0.8, 0.4)
	L.orbit ("SB", class, body, alt, sunel, 0.3, 0.8, 0.4)
	L.turn ("S", body, 0.3, 0.8, 0.4); L.turn ("SB", body, -0.5, 0.6, -0.5)
	L.fuel ("S", 0.6); L.fuel ("SB", 0.1)
	local v = vessel.get_interface ("SB")
	local st = v:get_status (2)
	local d = vec.unit (vec.crossp (st.rpos, st.rvel))
	st.rpos = vec.add (st.rpos, vec.mul (d, -speed * t)); st.rvel = vec.add (st.rvel, vec.mul (d, speed))
	v:defset_status (st)
end
-- a ship torn apart in the air: thrown across its path every frame until it breaks
function L.tear (name, class, body, lng, lat, alt, speed)
	L.fly (name, class, body, lng, lat, alt, 0, 0, 65, 0, speed)
	L.fuel (name, 0.6)
	each = function () if not L.broken () then L.setatt () end end
end
