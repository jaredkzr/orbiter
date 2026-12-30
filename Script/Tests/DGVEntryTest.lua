-- DeltaGlider V, re-entry (Scenarios/Tests/DGVEntryTest.scn): above Mach 6 the airframe turns away from the flow, and the
-- flight computer holds it with the rudders and the jets. With 13 % of its fuel, the stick (and pedals) held for ten seconds
-- and let go: no more than a few degrees of slip, no spin, at rest after; and it comes round by itself from flying
-- backwards or sideways high up. And how much the jets may do.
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
local function log(s) oapi.write_log("DGVEntryTest: " .. s) end
local function main()
	proc.wait_frames(3); local v = vessel.get_interface("A1"); v:set_adcmode(7); v:set_rcsmode(1); proc.wait_simdt(1)
	put(v, 0, 0, 9000, 90, 200, 0, 5, 0); proc.wait_simdt(0.2); v:set_channel("dgv:gear", 0); proc.wait_simdt(9) -- (in the air: on the ground it stays down)
	if v:get_channel("dgv:gear") ~= 0 then log("FAIL the gear is not up"); failed = true end
	local main, jets = v:get_propellanthandle(0), v:get_propellanthandle(1)
	-- name, height, speed, dive, angle of attack, slip, stick back, right, pedal, most slip allowed while held
	for _, q in ipairs({
		{"Mach 30, roll", 70e3, 8800, 2, 10, 0, 0, 1, 0, 3}, {"Mach 30, pedal", 70e3, 8800, 2, 10, 0, 0, 0, 1, 3}, {"Mach 30, back and roll", 70e3, 8800, 2, 10, 0, 1, 1, 0, 3},
		{"Mach 22, all", 60e3, 7000, 2, 10, 0, 1, -1, 1, 3}, {"Mach 22, push", 60e3, 7000, 2, 10, 0, -1, 0, 0, 3}, {"Mach 15, roll", 50e3, 5000, 4, 10, 0, 0, 1, 0, 3},
		{"Mach 8, all", 40e3, 2500, 4, 5, 0, 1, 1, 1, 3}, {"Mach 5, all", 33e3, 1600, 6, 5, 0, 1, -1, 1, 3}, {"Mach 3.5, all", 28e3, 1050, 8, 5, 0, 1, 1, 1, 8},
		{"backwards", 85e3, 8800, 2, 0, 175, 0, 0, 0}, {"sideways", 80e3, 8800, 2, 0, 90, 0, 0, 0}}) do
		v:set_propellantmass(main, v:get_propellantmaxmass(main)*0.135); v:set_propellantmass(jets, v:get_propellantmaxmass(jets)*0.69)
		put(v, 0, 0, q[2], 90, q[3], q[4], q[5], q[6])
		local t0, slip, rate, after, turning, aoa = oapi.get_simtime(), 0, 0, 0, 0, 0
		while oapi.get_simtime() - t0 < 32 do
			local t = oapi.get_simtime() - t0; local on = t > 3 and t < 13 and 1 or 0
			v:set_adclevel(AIRCTRL.ELEVATOR, q[7]*on); v:set_adclevel(AIRCTRL.AILERON, q[8]*on); v:set_adclevel(AIRCTRL.RUDDER, q[9]*on)
			proc.wait_frames(1)
			local s, w = math.abs(math.deg(v:get_slipangle())), math.deg(vec.length(v:get_angvel()))
			slip, rate = math.max(slip, s), math.max(rate, w)
			if t > 28 then after, turning, aoa = math.max(after, s), math.max(turning, w), math.max(aoa, math.abs(math.deg(v:get_aoa()))) end
		end
		local ok = after < 2 and turning < 4 and aoa < 20 and (not q[10] or (slip < q[10] and rate < 60))
		log(string.format("%s %s: slip to %.1f, turning to %.0f deg/s; at the end slip %.1f, angle of attack %.1f, turning %.1f deg/s", ok and "PASS" or "FAIL", q[1], slip, rate, after, aoa, turning))
		if not ok then failed = true end
	end
	-- the jets: none with their switch off, however the stick is moved; none by a hands-off computer; little for an attitude
	-- program left on (it goes off in the thick air); the nose kept to the flow from the first air on, stick moving
	-- name, height, dive, angle of attack, trim, jets' switch, stick, program, seconds, most slip, most propellant [kg]
	local group = {THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, THGROUP.ATT_YAWLEFT, THGROUP.ATT_YAWRIGHT, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT}
	for _, q in ipairs({
		{"jets off, stick", 57e3, 10, 8, 0, 0, true, nil, 60, 3, 0}, {"jets off, hands off, nose high", 57e3, 10, 20, 0.5, 0, false, nil, 40, 3, 0}, {"jets on, hands off", 57e3, 10, 8, 0, 1, false, nil, 40, 1, 0.3},
		{"jets off, first air, nose high", 107e3, 2.5, 34, 1, 0, false, nil, 150, 5, 1}, {"first air, stick, nose high", 100e3, 2.5, 35, 1, 1, true, nil, 90, 20, 3}, {"prograde left on", 84e3, 2.5, 8, 0, 1, false, NAVMODE.PROGRADE, 60, 3, 1}}) do
		v:set_propellantmass(main, v:get_propellantmaxmass(main)*0.31); v:set_propellantmass(jets, v:get_propellantmaxmass(jets)*0.69); v:set_rcsmode(q[6])
		put(v, 0, 0, q[2], 90, q[2] > 80e3 and 7600 or 4900, q[3], q[4], 0); v:set_adclevel(AIRCTRL.ELEVATORTRIM, q[5]); if q[8] then v:set_navmode(q[8], true) end
		local t0, slip, m0 = oapi.get_simtime(), 0, v:get_propellantmass(jets)
		while oapi.get_simtime() - t0 < q[9] do
			local t = oapi.get_simtime() - t0; local p, e, a, r = t % 12, 0, 0, 0
			if q[7] and t > 5 then a = p < 2 and 1 or p > 5 and p < 7 and -1 or 0; e = p > 3 and p < 8 and 1 or 0; r = p > 9 and p < 10.5 and 1 or 0 end
			v:set_adclevel(AIRCTRL.ELEVATOR, e); v:set_adclevel(AIRCTRL.AILERON, a); v:set_adclevel(AIRCTRL.RUDDER, r)
			proc.wait_frames(1); slip = math.max(slip, math.abs(math.deg(v:get_slipangle())))
		end
		local used = m0 - v:get_propellantmass(jets); local ok = slip <= q[10] and used <= q[11] and not (q[8] and v:get_navmode(q[8]))
		log(string.format("%s %s: slip to %.1f, the jets used %.2f kg", ok and "PASS" or "FAIL", q[1], slip, used)); if not ok then failed = true end
		if q[8] then v:set_navmode(q[8], false) end; v:set_adclevel(AIRCTRL.ELEVATORTRIM, 0)
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
