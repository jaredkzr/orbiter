-- [impl16] The parachute opens without tearing the RCS blocks off (Scenarios/Tests/KitChuteTest.scn;
-- damage on). The second acceptance playtest's pod lost its RCS blocks as the chute opened (8.6 g):
-- the canopy took its full drag area linearly over 8 s from 180 m/s. Reefed now (a small area to
-- half the deploy time, then the rest). Also: the Retrograde hold goes off as the chute opens.

local failed = false
local function log(s) oapi.write_log("KitChuteTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- set going east from above where it stands: height alt [m], airspeed along a path climbing
-- [deg] above the horizon (negative: diving), its nose along the path; no rotation
local function launch(v, alt, speed, climb, retro)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local a = math.rad(climb)
	local z = vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a)))
	local y = vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a)))
	local vel = z
	if retro then z = vec.mul(z, -1); y = vec.mul(y, -1) end -- (base first: its nose against the path)
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(vel, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end
local function destroyed(v) return v:get_partinfo(0).flags % 2 == 1 end

local function lostCount(v) local n = 0; for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end; return n end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local B = vessel.get_interface(oapi.get_objhandle("B"))
	check("damage", B:get_damagemodel() ~= 0, "the damage model is on")
	-- the boosters, then the core, dropped high up: the pod with its RCS blocks, bottle and chute
	launch(B, 60000, 2000, 10)
	proc.wait_frames(5)
	space(); proc.wait_simdt(1)
	space(); proc.wait_simdt(1)
	local n0 = lostCount(B)
	check("pod", B:get_channel("stage:step") == 2 and B:get_partcount() - n0 == 7, string.format("step %d, %d parts left", B:get_channel("stage:step"), B:get_partcount() - n0))
	-- falling base first through 7 km at 250 m/s, 60 deg down; the Retrograde hold on, the chute armed
	launch(B, 7000, 250, -60, true)
	proc.wait_frames(3)
	B:set_navmode(NAVMODE.RETROGRADE, true)
	oapi.simulatebufferedkey(OAPI_KEY.P)
	proc.wait_frames(3)
	check("retrograde on", B:get_navmode(NAVMODE.RETROGRADE), "the Retrograde hold on, the chute armed")
	-- until it opens (by itself: below 180 m/s and 5 km), then 25 s under it
	local t0, opened = oapi.get_simtime(), nil
	while oapi.get_simtime() - t0 < 120 and not opened do
		proc.wait_frames(1)
		if B:get_channel("anim:deploy") > 0 then opened = { t = oapi.get_simtime(), v = B:get_airspeed(), alt = B:get_altitude() } end
	end
	check("opened", opened ~= nil, opened and string.format("at %.0f m/s, %.0f m", opened.v, opened.alt) or "never")
	if not opened then return end
	local peak = 0
	while oapi.get_simtime() - opened.t < 25 do
		proc.wait_frames(1)
		peak = math.max(peak, math.sqrt(B:get_channel("load") ^ 2 + B:get_channel("loadz") ^ 2))
	end
	log(string.format("peak load %.2f g, %.1f m/s now", peak, B:get_airspeed()))
	check("autopilot off", not B:get_navmode(NAVMODE.RETROGRADE), "the Retrograde hold went off as the chute opened")
	check("whole", lostCount(B) == n0, string.format("%d more parts lost under the chute", lostCount(B) - n0))
	check("gentle", peak < 6.0, string.format("peak load %.2f g (under 6 g)", peak))
	check("slow", B:get_airspeed() < 25, string.format("%.1f m/s under the canopy", B:get_airspeed()))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
