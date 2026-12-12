-- [basebuilder] M6 launching (Src/Orbiter/LaunchSpawn.h): a ship put on a free
-- pad (landed there, in focus, named after its class), refused on a pad taken
-- by a ship (registered or only standing there) and when too big; at a
-- runway's start; on an orbit (its equatorial elements as asked, prograde);
-- refused under the surface; a staged ship with its stack.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("LaunchTest")

local function dist(a, b) return math.sqrt((a.x-b.x)^2 + (a.y-b.y)^2 + (a.z-b.z)^2) end
local function settle(n) proc.wait_frames(n or 5) end
-- a landed ship's height above the ground where it stands (the planet's elevation, not its own sample)
local function above(v)
	local ep = v:get_equpos()
	return v:get_altitude() - oapi.surface_elevation(B.moon(), ep.lng, ep.lat)
end
-- the equatorial (non-rotating) elements of a ship about the Moon: a, e, i, LAN
local function equ_elements(h)
	local M = B.moon()
	local p, v = oapi.get_relativepos(h, M), oapi.get_relativevel(h, M)
	local R = oapi.get_planetobliquitymatrix(M)
	local function tm(x) return { x = R.m11*x.x + R.m21*x.y + R.m31*x.z, y = R.m12*x.x + R.m22*x.y + R.m32*x.z, z = R.m13*x.x + R.m23*x.y + R.m33*x.z } end
	p, v = tm(p), tm(v)
	local function cross(a, b) return { x = a.y*b.z - b.y*a.z, y = a.z*b.x - b.z*a.x, z = a.x*b.y - b.x*a.y } end
	local function len(a) return math.sqrt(a.x^2 + a.y^2 + a.z^2) end
	local mu = 6.67259e-11 * oapi.get_mass(M)
	local r, s = len(p), len(v)
	local a = 1 / (2 / r - s^2 / mu)
	local h3 = cross(v, p)
	local hl = len(h3)
	local e = math.sqrt(math.max(0, 1 - hl^2 / (mu * a)))
	local n = cross(h3, { x = 0, y = 1, z = 0 })
	return a, e, math.deg(math.acos(h3.y / hl)), math.deg(math.atan2(n.z, n.x))
end

T.run(function()
	settle(10)
	local M = B.moon()
	local hb = B.base("Brighton Beach")
	local R = oapi.get_size(M)

	-- on a free pad: landed there, the focus, named after its class
	local h, err = oapi.launch_pad(M, "Brighton Beach", 2, "DeltaGlider")
	T.check("pad", h ~= nil, err)
	if not h then return end
	settle(30)
	local v = vessel.get_interface(h)
	local st = v:get_status(1)
	local lng, lat = oapi.get_basepadequpos(hb, 1) -- (pads from 0 here)
	local ep = v:get_equpos(); local plng, plat = ep.lng, ep.lat
	local d = math.sqrt(((plng - lng) * math.cos(lat))^2 + (plat - lat)^2) * R
	T.check("pad", st.status == 1 and st.base == hb and d < 5 and vessel.get_focushandle() == h and v:get_name() == "DeltaGlider-1",
		string.format("status %d, %.1f m from pad 2, focus %s, name %s", st.status, d, tostring(vessel.get_focushandle() == h), v:get_name()))
	T.check("pad_height", above(v) > 0 and above(v) < 5, string.format("%.2f m above the pad", above(v)))

	-- the same pad again: taken
	local h2, e2 = oapi.launch_pad(M, "Brighton Beach", 2, "DeltaGlider")
	T.check("pad_taken", h2 == nil and e2 == "pad 2 is taken by DeltaGlider-1", e2)

	-- a ship standing on pad 3 the base does not know of: taken
	local g = vessel.get_interface("GL-01")
	local l3, t3 = oapi.get_basepadequpos(hb, 2)
	local ol, ot = B.offset(l3, t3, 15, 0)
	B.land_at(g, ol, ot)
	local h3, e3 = oapi.launch_pad(M, "Brighton Beach", 3, "DeltaGlider")
	T.check("occupied_by_ship", h3 == nil and e3 == "pad 3 is taken by GL-01", e3)

	-- too big for a pad
	local h4, e4 = oapi.launch_pad(M, "Brighton Beach", 4, "ISS")
	T.check("too_big", h4 == nil and e4 ~= nil and string.find(e4, "ISS is too big for pad 4", 1, true) == 1, e4)

	-- at a runway's start: a base with a runway made for it
	local bl, bt = B.offset(lng, lat, -3000, 0)
	oapi.base_create(M, "Runway Base", bl, bt)
	B.settle()
	local ok, ber = oapi.base_set_objects(M, "Runway Base", "RUNWAY\n\tEND1 0 0 -1000\n\tEND2 0 0 1000\n\tWIDTH 60\nEND\n")
	B.settle()
	settle(5)
	local h5, e5 = oapi.launch_runway(M, "Runway Base", 1, 1, "DeltaGlider")
	T.check("runway", h5 ~= nil, e5)
	if h5 then
		settle(30)
		local v5 = vessel.get_interface(h5)
		local s5 = v5:get_status(2)
		local hbr = B.base("Runway Base")
		local rlng, rlat = oapi.get_baseequpos(hbr)
		local e1lng, e1lat = B.offset(rlng, rlat, 0, -1000)
		local ep5 = v5:get_equpos(); local x5, y5 = ep5.lng, ep5.lat
		local dd = math.sqrt(((x5 - e1lng) * math.cos(e1lat))^2 + (y5 - e1lat)^2) * R
		local want = 60 + v5:get_size()
		local hdg = math.deg(s5.surf_hdg)
		T.check("runway", s5.status == 1 and math.abs(dd - want) < 5 and math.abs(hdg - 90) < 1,
			string.format("status %d, %.1f m from end 1 (want %.1f), heading %.2f", s5.status, dd, want, hdg))
		T.check("runway_height", above(v5) > 0 and above(v5) < 5, string.format("%.2f m above the runway", above(v5)))
	end

	-- on an orbit
	local h6, e6 = oapi.launch_orbit(M, { ap = 500, pe = 100, inc = 51.6, lan = 40 }, "DeltaGlider")
	T.check("orbit", h6 ~= nil, e6)
	if h6 then
		proc.wait_frames(1) -- (a ship made in free flight has its global place from the next frame)
		local a, e, i, lan = equ_elements(h6)
		local a0, e0 = R + 300e3, 400e3 / (2 * R + 600e3)
		T.check("orbit", math.abs(a - a0) < 100 and math.abs(e - e0) < 1e-4 and math.abs(i - 51.6) < 0.01 and math.abs(lan - 40) < 0.01,
			string.format("a %.0f (want %.0f), e %.5f (want %.5f), i %.3f, LAN %.3f", a, a0, e, e0, i, lan))
		local v6 = vessel.get_interface(h6)
		local lng0 = v6:get_equpos().lng
		local t0 = oapi.get_simtime()
		while oapi.get_simtime() - t0 < 10 do proc.wait_frames(1) end
		local lng1 = v6:get_equpos().lng
		local dl = lng1 - lng0
		if dl < -math.pi then dl = dl + 2 * math.pi end
		T.check("prograde", dl > 0, string.format("longitude %.5f -> %.5f", lng0, lng1))
	end

	-- under the surface: refused
	local h7, e7 = oapi.launch_orbit(M, { ap = 100, pe = -50 }, "DeltaGlider")
	T.check("orbit_refused", h7 == nil and e7 == "periapsis under the surface", e7)

	-- a staged ship with its stack, on pad 5; no stray vessels
	local n0 = vessel.get_count()
	local h8, e8 = oapi.launch_pad(M, "Brighton Beach", 5, "StackRocket")
	T.check("stack_pad", h8 ~= nil, e8)
	if h8 then
		settle(60)
		local v8 = vessel.get_interface(h8)
		local s1 = oapi.get_objhandle(v8:get_name() .. "-s1")
		local low = 1e9
		for k = 0, vessel.get_count() - 1 do
			local vv = vessel.get_interface(k)
			if string.find(vv:get_name(), v8:get_name(), 1, true) == 1 then low = math.min(low, vv:get_altitude(ALTMODE.GROUND)) end
		end
		local n1 = vessel.get_count()
		T.check("stack_pad", s1 ~= nil and low > -0.5 and n1 > n0 + 1, string.format("s1 %s, lowest altitude %.2f, vessels %d -> %d", tostring(s1), low, n0, n1))
	end

	-- names a save could not read back: a space, a colon
	local h9, e9 = oapi.launch_pad(M, "Brighton Beach", 6, "DeltaGlider", "My Rocket")
	local h10, e10 = oapi.launch_orbit(M, { alt = 200 }, "DeltaGlider", "a:b")
	T.check("bad_name", h9 == nil and h10 == nil and e9 ~= nil and e9:find("spaces or colons") ~= nil and e10 ~= nil and e10:find("spaces or colons") ~= nil,
		string.format("%s / %s", tostring(e9), tostring(e10)))

	-- a ship over a pad not (yet) landed: GL-01 in free flight 3 m above pad 4 (free: the ISS was refused there)
	-- (put there directly, never landed on it: the pad's own record stays free; its
	-- velocity the ground's where it stands now, a few hundred metres away)
	local g = vessel.get_interface("GL-01")
	local l6, t6 = oapi.get_basepadequpos(hb, 3)
	local st = g:get_status(2)
	local p6 = oapi.equ_to_global(M, { lng = l6, lat = t6, rad = R + oapi.surface_elevation(M, l6, t6) + 3 })
	local pm = oapi.get_globalpos(M)
	st.status = 0
	st.rbody = M
	st.rpos = { x = p6.x - pm.x, y = p6.y - pm.y, z = p6.z - pm.z }
	g:defset_status(st)
	proc.wait_frames(2)
	local h11, e11 = oapi.launch_pad(M, "Brighton Beach", 4, "DeltaGlider")
	T.check("hovering", h11 == nil and e11 ~= nil and e11:find("taken by GL%-01") ~= nil,
		string.format("status %d, %.1f m up: %s", g:get_flightstatus(), g:get_altitude(ALTMODE.GROUND), tostring(e11)))
end)
