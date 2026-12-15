-- [thruster] The Hall-effect thruster in flight (Scenarios/Tests/KitHallTest.scn). KitHallFuture (200 N at 3000 s) and
-- KitHall (1 N at 1800 s), each fired for 60 s in a 300 km orbit beside an unfired twin 20 m to its side (across the
-- track: the gravity gradient there is under 0.5 % of the smaller delta-v). Their velocities' difference is the burn's
-- delta-v: it and the krypton used match the rocket equation within 2 %. On the Cape's pad (1 atm) some thrust, finite,
-- less than in vacuum; the bottles emptied, none, and the ship carries on. (Its bottles and panels in pairs across the
-- drum: the centre of mass on the thrust's line, or the thrust would spin it.)

local failed = false
local function log(s) oapi.write_log("KitHallTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- in a circular orbit at alt, facing east (its +z), north [m] across the track from (lng, lat)
local function place(v, lng, lat, alt, north)
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=lng, lat=lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=lng + 1e-6, lat=lat, rad=R + alt}), c), p0))
	local nth = vec.crossp(east, up)
	if vec.dotp(nth, vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=lng, lat=lat + 1e-6, rad=R + alt}), c), p0))) < 0 then nth = vec.mul(nth, -1) end
	local speed = math.sqrt(oapi.get_mass(earth) * 6.67430e-11 / (R + alt))
	local z, y = east, up
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = vec.add(p0, vec.mul(nth, north))
	st.rvel = vec.mul(east, speed)
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end

-- all its stores' propellant (its two bottles)
local function prop(V)
	local s = 0
	for i = 0, V:get_propellantcount() - 1 do s = s + V:get_propellantmass(V:get_propellanthandle(i)) end
	return s
end

local function burn(name, V, G, thrust, isp)
	local m0, p0 = V:get_mass(), prop(V)
	local va0, vb0 = V:get_globalvel(), G:get_globalvel()
	local d0 = vec.sub(va0, vb0)
	V:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(60)
	V:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_frames(2)
	local used = p0 - prop(V)
	local dv = vec.length(vec.sub(vec.sub(V:get_globalvel(), G:get_globalvel()), d0))
	local m1 = m0 - used
	local dvWant = isp * math.log(m0 / m1)
	local usedWant = thrust * 60 / isp
	check(name .. " delta-v", math.abs(dv / dvWant - 1) < 0.02, string.format("%.4f m/s (the rocket equation: %.4f; %.0f kg ship)", dv, dvWant, m0))
	check(name .. " krypton", math.abs(used / usedWant - 1) < 0.02, string.format("%.5f kg used in 60 s (thrust x t / Isp: %.5f)", used, usedWant))
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local V = function(n) return vessel.get_interface(oapi.get_objhandle(n)) end
	local F, FG, Rl, RG, L = V("F"), V("FG"), V("R"), V("RG"), V("L")
	-- 1 atm first, on the pad
	proc.wait_frames(3)
	check("1 atm pressure", L:get_atmpressure() > 9e4, string.format("%.0f Pa at the pad", L:get_atmpressure()))
	L:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_frames(5)
	local t = vec.length(L:get_thrustvector())
	L:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check("1 atm thrust", t > 0 and t < 200 and t == t, string.format("%.2f N (200 N in vacuum)", t))
	-- the pairs in orbit (the Future pair 2 deg east of the Real one)
	place(F, math.rad(-80), 0, 300000, 0); place(FG, math.rad(-80), 0, 300000, 20)
	place(Rl, math.rad(-78), 0, 300000, 0); place(RG, math.rad(-78), 0, 300000, 20)
	proc.wait_frames(3)
	burn("Future", F, FG, 200, 3000 * 9.80665)
	burn("Real", Rl, RG, 1, 1800 * 9.80665)
	-- the bottles empty: no thrust, and the ship goes on
	for i = 0, F:get_propellantcount() - 1 do F:set_propellantmass(F:get_propellanthandle(i), 0) end
	F:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(2)
	local te = vec.length(F:get_thrustvector())
	F:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_simdt(1)
	check("empty bottles", te == 0 and F:get_mass() > 100, string.format("%.3f N with the bottles empty; the ship %.0f kg", te, F:get_mass()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
