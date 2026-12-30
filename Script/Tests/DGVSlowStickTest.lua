-- DeltaGlider V, slow and rough (Scenarios/Tests/DGVSlowStickTest.scn): eight seconds of full stick and pedals, every way
-- they go together, at 60 to 160 m/s, then let go. The nose stays within what the wing flies at, and the ship is quiet
-- again within a few seconds; also where the pull took it to a standstill in the air.
local earth = oapi.get_objhandle("Earth"); local R = oapi.get_size(earth); local k = math.pi/180
local function put(v, E, N, agl, hdg, speed, dive, aoa, slip, fuel)
	local lat, lng = (34.629444 + N/111194)*k, (-118.084444 + E/91508)*k
	local g = oapi.surface_elevation(earth, lng, lat); local alt = g + agl
	local c = oapi.get_globalpos(earth)
	local function at(la, ln) return vec.sub(oapi.equ_to_global(earth, {lng=ln, lat=la, rad=R + alt}), c) end
	local p0 = at(lat, lng); local up = vec.unit(p0)
	local ea = vec.unit(vec.sub(at(lat, lng + 1e-6), p0)); local no = vec.unit(vec.sub(at(lat + 1e-6, lng), p0))
	local hz = vec.unit(vec.add(vec.mul(ea, math.sin(hdg*k)), vec.mul(no, math.cos(hdg*k))))
	local path = vec.add(vec.mul(hz, math.cos(dive*k)), vec.mul(up, -math.sin(dive*k))); local lift = vec.add(vec.mul(up, math.cos(dive*k)), vec.mul(hz, math.sin(dive*k)))
	local side = vec.crossp(lift, path)
	local z0 = vec.add(vec.mul(path, math.cos(aoa*k)), vec.mul(lift, math.sin(aoa*k))); local y = vec.unit(vec.add(vec.mul(lift, math.cos(aoa*k)), vec.mul(path, -math.sin(aoa*k))))
	local z = vec.unit(vec.add(vec.mul(z0, math.cos(slip*k)), vec.mul(side, math.sin(slip*k)))); local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2); st.status = 0; st.vrot = {x=0,y=0,z=0}; st.rpos = p0
	st.rvel = vec.add(vec.mul(ea, 2*math.pi/86164.1*(R+alt)*math.cos(lat)), vec.mul(path, speed))
	st.arot = {x=math.atan2(z.y, z.z), y=-math.asin(z.x), z=math.atan2(y.x, x.x)}
	v:defset_status(st)
end

local failed = false
local function log(s) oapi.write_log("DGVSlowStickTest: " .. s) end
local function main()
	proc.wait_frames(3); local v = vessel.get_interface("A1"); v:set_adcmode(7); v:set_rcsmode(1); proc.wait_simdt(1)
	put(v, 0, 0, 9000, 90, 200, 0, 5, 0); proc.wait_simdt(0.2); v:set_channel("dgv:gear", 0); proc.wait_simdt(9)
	if v:get_channel("dgv:gear") ~= 0 then log("FAIL the gear is not up"); failed = true end
	local main, jets = v:get_propellanthandle(0), v:get_propellanthandle(1)
	for _, V in ipairs({60, 100, 160}) do for _, T in ipairs({0, 0.5}) do
	for _, c in ipairs({{"back and roll", 1, 1, 0}, {"back and pedal", 1, 0, 1}, {"all", 1, 1, 1}, {"crossed", 1, -1, 1}, {"push and roll", -1, 1, 0}, {"to and fro", 0, 0, 0}}) do
		v:set_propellantmass(main, 0.31*v:get_propellantmaxmass(main)); v:set_propellantmass(jets, 0.7*v:get_propellantmaxmass(jets))
		put(v, 0, 0, 4000, 90, V, 0, 8, 0); v:set_thrustergrouplevel(THGROUP.MAIN, T)
		local t0, aoa, rate, calm = oapi.get_simtime(), 0, 0, 0
		while oapi.get_simtime() - t0 < 22 do
			local t = oapi.get_simtime() - t0; local on = t > 2 and t < 10 and 1 or 0; local e, a = c[2]*on, c[3]*on
			if c[1] == "to and fro" then e = (math.floor(t) % 2 == 0 and 1 or -1)*on; a = (math.floor(t/2) % 2 == 0 and 1 or -1)*on end
			v:set_adclevel(AIRCTRL.ELEVATOR, e); v:set_adclevel(AIRCTRL.AILERON, a); v:set_adclevel(AIRCTRL.RUDDER, c[4]*on); proc.wait_frames(1)
			local w, s = math.deg(vec.length(v:get_angvel())), math.abs(math.deg(v:get_slipangle())); rate = math.max(rate, w)
			if t < 10 then aoa = math.max(aoa, math.abs(math.deg(v:get_aoa()))) end
			if t > 10 and (w > 10 or s > 10) then calm = t - 10 end
		end
		local ok = aoa < 35 and rate < 80 and calm < 9
		log(string.format("%s %d m/s, thrust %.1f, %s: angle of attack to %.0f, turning to %.0f deg/s, calm %.1f s after", ok and "PASS" or "FAIL", V, T, c[1], aoa, rate, calm))
		if not ok then failed = true end
	end end end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
