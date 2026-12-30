-- DeltaGlider V far out and cold (Scenarios/Tests/DGVColdSoakTest.scn): the windscreen of a heated cabin stays clear with the
-- hull at 190 K, that of a cold cabin ices over and says so; the trim and the attitude program come back with the scenario;
-- the airbrake opens in fast air only as far as its rams hold, and shuts; Palmdale's runway ends without a step.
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
local function log(s) oapi.write_log("DGVColdSoakTest: " .. s) end
local function check(ok, s) log((ok and "PASS " or "FAIL ") .. s); failed = failed or not ok end
local function main()
	proc.wait_frames(3); local a, b = vessel.get_interface("A1"), vessel.get_interface("A2")
	check(math.abs(a:get_adclevel(AIRCTRL.ELEVATORTRIM) - 0.4) < 0.01 and a:get_navmode(NAVMODE.PROGRADE), "the trim and prograde are back")
	a:set_navmode(NAVMODE.PROGRADE, false); a:set_adclevel(AIRCTRL.ELEVATORTRIM, 0); proc.wait_simdt(1)
	oapi.set_tacc(20); proc.wait_simdt(120)
	check(b:get_channel("dgv:frost") > 0.1 and b:get_channel("sys:ctrl:ws_ice") == 1, string.format("a cold cabin: ice %.2f, and the caution", b:get_channel("dgv:frost")))
	proc.wait_simdt(480); oapi.set_tacc(1)
	check(a:get_channel("dgv:frost") == 0 and a:get_channel("sys:ctrl:ws_ice") == 0, string.format("a heated cabin: ice %.2f, the pane at %.0f K, the hull at %.0f K", a:get_channel("dgv:frost"), a:get_channel("dgv:pane"), a:get_channel("sys:node:hull_up")))
	put(a, 0, 0, 21e3, 90, 1350, 0, 2, 0); proc.wait_simdt(0.1); a:send_bufferedkey(OAPI_KEY.B); local most, q = 0, 0
	local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < 5 do proc.wait_frames(1); most = math.max(most, a:get_channel("dgv:brake")*6*a:get_dynpressure()); q = math.max(q, a:get_dynpressure()) end
	check(most > 100e3 and most < 170e3 and q > 45e3, string.format("the airbrake at %.0f kPa: %.0f kN at most", q/1e3, most/1e3))
	a:send_bufferedkey(OAPI_KEY.B, {ctrl=true}); proc.wait_simdt(5); check(a:get_channel("dgv:brake") == 0, "the airbrake is in again")
	-- the runway 26's west end: 750, 1250 its middle (x south, z east), 3000 m long, bearing 260; steps of 5 m along it
	local br, step, last = 260*k, 0, nil
	for s = 1300, 1640, 5 do
		local x, z = 750 - math.cos(br)*s, 1250 + math.sin(br)*s
		local h = oapi.surface_elevation(earth, -118.084444*k + z/(R*math.cos(34.629444*k)), 34.629444*k - x/R)
		if last then step = math.max(step, math.abs(h - last)) end; last = h
	end
	check(step < 0.3, string.format("Palmdale's runway end: steps of %.2f m", step))
	log(failed and "FAILED" or "PASSED")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("FAIL " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
