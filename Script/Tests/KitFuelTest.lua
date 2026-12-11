-- [impl13] One propellant store per tank (Scenarios/Tests/KitFuelTest.scn). The acceptance
-- playtest's rocket fed its three core tanks from one store "main": dropped, they left 4.6 t of
-- propellant on the pod. KitBoosters (Tests/Kit/KitBoosters): each tank its own store, the core
-- engine fed from them in turn (the top one first); in orbit: the main engines burn the top tank
-- only; with it empty the next; the boosters, dropped with propellant in them, take it with them;
-- the core dropped, the pod keeps only its RCS store.

local failed = false
local function log(s) oapi.write_log("KitFuelTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
local function place(v, alt, speed)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local z, y = east, up
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	st.rvel = vec.mul(east, speed)
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local B = vessel.get_interface(oapi.get_objhandle("B"))
	place(B, 300000, 7726)
	proc.wait_frames(3)
	-- the stores, as the definition lists them: rcs, main (the top tank), tank2, the four solids, tank3
	local n = B:get_propellantcount()
	local H = {}
	for i = 0, n - 1 do H[i] = B:get_propellanthandle(i) end
	local function m(i) return B:get_propellantmass(H[i]) end
	check("stores", n == 8 and math.abs(B:get_propellantmaxmass(H[1]) - 7760) < 1 and math.abs(B:get_propellantmaxmass(H[0]) - 380) < 1,
		string.format("%d stores: the pod's RCS %.0f kg, each core tank %.0f kg", n, B:get_propellantmaxmass(H[0]), B:get_propellantmaxmass(H[1])))
	-- the main engines for 5 s: the core draws the top tank only
	local t2, t3 = m(2), m(7)
	B:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(5)
	B:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_frames(2)
	check("top tank first", m(1) < 7760 - 100 and m(2) == t2 and m(7) == t3,
		string.format("the top tank %.0f kg, the next two %.0f and %.0f kg (full: 7760)", m(1), m(2), m(7)))
	-- the top tank empty: the next one feeds the engine
	B:set_propellantmass(H[1], 0)
	B:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(3)
	B:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_frames(2)
	check("next tank", m(2) < t2 - 50 and m(7) == t3, string.format("then the middle tank: %.0f kg, the bottom one %.0f kg", m(2), m(7)))
	-- the boosters dropped with propellant left: it goes with them
	local solids = m(3) + m(4) + m(5) + m(6)
	local mass0 = B:get_mass()
	space(); proc.wait_simdt(1)
	local gone = mass0 - B:get_mass()
	check("boosters", solids > 1000 and m(3) + m(4) + m(5) + m(6) == 0 and gone > solids,
		string.format("%.0f kg of solid propellant left in the boosters went with them: the ship %.0f kg lighter", solids, gone))
	-- the core dropped: the pod keeps its own store only
	local rcs = m(0)
	space(); proc.wait_simdt(1)
	local left = 0
	for i = 0, n - 1 do left = left + m(i) end
	check("pod", math.abs(left - rcs) < 1e-6 and B:get_mass() < 4000,
		string.format("the pod: %.0f kg of propellant (its RCS store %.0f), %.0f kg in all", left, rcs, B:get_mass()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
