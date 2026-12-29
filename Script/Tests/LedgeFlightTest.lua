-- Low flight over a ledge (Scenarios/Tests/LedgeFlightTest.scn): the ground levelled for Palmdale's runway ends in a step of
-- 2 to 3 m some 60 m off its west end. A DG-V passes 25 to 60 m over it: the ledge's steep plane is not a wall up there
-- (GroundFoot, GroundCull.h).
local earth = oapi.get_objhandle("Earth"); local R = oapi.get_size(earth); local k = math.pi/180
local function put(v, E, N, agl, hdg, speed)
	local lat, lng = (34.629444 + N/111194)*k, (-118.084444 + E/91508)*k
	local g = oapi.surface_elevation(earth, lng, lat); local alt = g + agl
	local c = oapi.get_globalpos(earth)
	local function at(la, ln) return vec.sub(oapi.equ_to_global(earth, {lng=ln, lat=la, rad=R + alt}), c) end
	local p0 = at(lat, lng); local up = vec.unit(p0)
	local ea = vec.unit(vec.sub(at(lat, lng + 1e-6), p0)); local no = vec.unit(vec.sub(at(lat + 1e-6, lng), p0))
	local z = vec.unit(vec.add(vec.mul(ea, math.sin(hdg*k)), vec.mul(no, math.cos(hdg*k)))); local y = up; local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2); st.status = 0; st.vrot = {x=0,y=0,z=0}; st.rpos = p0
	st.rvel = vec.add(vec.mul(ea, 2*math.pi/86164.1*(R+alt)*math.cos(lat)), vec.mul(z, speed))
	st.arot = {x=math.atan2(z.y, z.z), y=-math.asin(z.x), z=math.atan2(y.x, x.x)}
	v:defset_status(st)
end
local failed = false
local function log(s) oapi.write_log("LedgeFlightTest: " .. s) end
local function main()
	proc.wait_frames(3); local v = vessel.get_interface("A1"); v:set_adcmode(7); proc.wait_simdt(3)
	v:set_channel("dgv:gear", 0)
	for _, p in ipairs({{40, 70}, {40, 40}, {50, 40}, {50, 70}, {70, 40}, {70, 0}}) do
		put(v, 0, -1010 + p[2], p[1], 260, 110); v:set_thrustergrouplevel(THGROUP.MAIN, 0.6)
		local t0, last, jolt, low = oapi.get_simtime(), 110, 0, 1e9
		while oapi.get_simtime() - t0 < 3.2 do
			proc.wait_frames(1); local s = v:get_airspeed()
			if oapi.get_simtime() - t0 > 0.2 then jolt = math.max(jolt, math.abs(s - last)); low = math.min(low, v:get_altitude(ALTMODE.GROUND)) end
			last = s
		end
		local lost = 0
		for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
		local ok = jolt < 1 and lost == 0 and low > 5
		log(string.format("%s %d m up, %d m aside: speed changed by %.2f m/s in a step at most, %d parts lost, lowest %.0f m", ok and "PASS" or "FAIL", p[1], p[2], jolt, lost, low))
		if not ok then failed = true; if lost > 0 then return end end
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
