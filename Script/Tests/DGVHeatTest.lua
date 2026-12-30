-- DeltaGlider V, the heat of a re-entry (Scenarios/Tests/DGVHeatTest.scn): whole, she stands it, what is behind the heat shield
-- stays cool; without a nose petal the docking port is in the flow, burns through, then the nose behind it, and she is lost;
-- slow and low the open nose holds; the alerts come before anything fails.
local earth = oapi.get_objhandle("Earth"); local R = oapi.get_size(earth); local k = math.pi/180
local function put(v, alt, speed, dive, aoa)
	local lat, lng = 34.6*k, -118.0*k
	local c = oapi.get_globalpos(earth)
	local function at(la, ln) return vec.sub(oapi.equ_to_global(earth, {lng=ln, lat=la, rad=R + alt}), c) end
	local p0 = at(lat, lng); local up = vec.unit(p0); local ea = vec.unit(vec.sub(at(lat, lng + 1e-6), p0))
	local path = vec.add(vec.mul(ea, math.cos(dive*k)), vec.mul(up, -math.sin(dive*k))); local lift = vec.add(vec.mul(up, math.cos(dive*k)), vec.mul(ea, math.sin(dive*k)))
	local z = vec.unit(vec.add(vec.mul(path, math.cos(aoa*k)), vec.mul(lift, math.sin(aoa*k)))); local y = vec.unit(vec.add(vec.mul(lift, math.cos(aoa*k)), vec.mul(path, -math.sin(aoa*k))))
	local x = vec.crossp(y, z); if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2); st.status = 0; st.vrot = {x=0,y=0,z=0}; st.rpos = p0
	st.rvel = vec.add(vec.mul(ea, 2*math.pi/86164.1*(R+alt)*math.cos(lat)), vec.mul(path, speed))
	st.arot = {x=math.atan2(z.y, z.z), y=-math.asin(z.x), z=math.atan2(y.x, x.x)}
	v:defset_status(st)
end
local failed = false
local function check(ok, s) oapi.write_log("DGVHeatTest: " .. (ok and "PASS " or "FAIL ") .. s); if not ok then failed = true end end
local function lost(v, name) for i = 0, v:get_partcount() - 1 do local p = v:get_partinfo(i); if p.name == name then return p.flags % 2 == 1, i end end end
local function fly(v, alt, speed, dive, aoa, trim, secs)
	put(v, alt, speed, dive, aoa); v:set_adclevel(AIRCTRL.ELEVATORTRIM, trim)
	local t0, hot, next_log = oapi.get_simtime(), {}, 0
	while oapi.get_simtime() - t0 < secs do
		proc.wait_frames(1); local t = oapi.get_simtime() - t0
		if lost(v, "nose section") then hot.nose_t = hot.nose_t or t end
		if lost(v, "centre body") then return hot, t end
		for n, p in pairs(v:get_heatpoints()) do hot[n] = math.max(hot[n] or 0, p.temp) end
		hot.alert = math.max(hot.alert or 0, v:get_channel("sys:ctrl:hull_hot") or 0); hot.over = math.max(hot.over or 0, v:get_channel("sys:ctrl:hull_over") or 0)
		if v:get_heatpoints()["docking port"].flags % 4 >= 2 and not hot.port_t then hot.port_t = t end
		if hot.over > 0 and not hot.over_t then hot.over_t = t end
		if t > next_log then next_log = t + 30; local h = v:get_heatpoints()
			oapi.write_log(string.format("DGVHeatTest:   t %3.0f  %.1f km  %.0f m/s  angle of attack %.0f: caps %.0f, port %.0f, belly %.0f, windscreen %.0f, wing edge %.0f, fin edge %.0f, top %.0f K", t, v:get_altitude()/1e3, v:get_airspeed(), v:get_aoa()/k,
				h["left nose cap"].temp, h["docking port"].temp, h["forward belly"].temp, h["windscreen"].temp, h["left wing edge"].temp, h["left fin edge"].temp, h["upper body"].temp)) end
	end
	return hot
end
local function main()
	proc.wait_frames(3); local v = vessel.get_interface("A1"); v:set_adcmode(7); v:set_rcsmode(1)
	put(v, 9000, 200, 0, 5); proc.wait_simdt(0.2); v:set_channel("dgv:gear", 0); proc.wait_simdt(9)
	v:set_propellantmass(v:get_propellanthandle(0), v:get_propellantmaxmass(v:get_propellanthandle(0))*0.2)
	oapi.write_log("DGVHeatTest: systems " .. tostring(v:get_channel("sys:active")) .. " " .. tostring(v:get_channel("sys:ctrl:hull_over")) .. " " .. tostring(v:get_channel("sys:ctrl:ws_ice")))
	local h, t = fly(v, 95e3, 7600, 1.2, 35, 1, 240)
	check(not t and not lost(v, "left nose petal") and not lost(v, "left fin"), "a whole ship stands the entry")
	check(h["left nose cap"] > 1500 and h["docking port"] < 400 and h.over == 0, string.format("the nose caps to %.0f K, the docking port behind them %.0f K, no overheat warning", h["left nose cap"], h["docking port"]))
	h, t = fly(v, 78e3, 9300, 1.8, 30, 0.8, 200)
	check(not t and not lost(v, "left nose petal") and not lost(v, "left fin") and h.port_t == nil, string.format("and one from a high orbit: the caps to %.0f K, the belly %.0f K", h["left nose cap"], h["forward belly"]))
	local _, i = lost(v, "right nose petal"); v:break_part(i, 1); proc.wait_simdt(1)
	h, t = fly(v, 30e3, 900, 5, 5, 0, 40)
	check(not t and not h.port_t, string.format("a petal lost at Mach 3: the port to %.0f K, it holds", h["docking port"]))
	h, t = fly(v, 80e3, 7600, 2, 20, 0.45, 400)
	if not (v:get_damagemodel() ~= 0) then check(not t and not h.port_t, "the damage model off: hot, but whole"); return end
	check(t ~= nil and h.nose_t ~= nil and h.port_t ~= nil and h.over_t ~= nil and h.over_t < h.port_t, string.format("at entry speed: warning at %.0f s, the port burnt through at %.0f s, the nose lost at %.0f s, the ship at %.0f s", h.over_t or -1, h.port_t or -1, h.nose_t or -1, t or -1))
end
local ok, err = xpcall(main, debug.traceback)
if not ok then check(false, tostring(err)) end
oapi.exit(failed and 1 or 0)
