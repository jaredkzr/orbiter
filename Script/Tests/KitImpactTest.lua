-- [impl13] A fast ground impact destroys the pod (Scenarios/Tests/KitImpactTest.scn; damage on).
-- The acceptance playtest's pod met the ground at 5.5 km/s and bounced on (+99 m/s up, then on at
-- 3.1 km/s 400 m over the ground) with nothing logged; another impact's message blamed the pod's
-- parachute ("broke up at 3165 g (parachute overloaded 3.6x)"). KitBoosters (Tests/Kit/KitBoosters)
-- drops its boosters and its core, its RCS blocks are broken off; the pod alone is set diving into the ground inland at 300 m/s: it is destroyed, and the message says
-- it hit the ground.

local failed = false
local function log(s) oapi.write_log("KitImpactTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- set going east from above where it stands: height alt [m], airspeed along a path climbing
-- [deg] above the horizon (negative: diving), its nose along the path; no rotation
local function launch(v, alt, speed, climb)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local a = math.rad(climb)
	local z = vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a)))
	local y = vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a)))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(z, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end
local function space() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2) end
local function destroyed(v) return v:get_partinfo(0).flags % 2 == 1 end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local B = vessel.get_interface(oapi.get_objhandle("B"))
	check("damage", B:get_damagemodel() ~= 0, "the damage model is on")
	-- the boosters, then the core, dropped high up (their debris left behind)
	launch(B, 60000, 2000, 10)
	proc.wait_frames(5)
	space(); proc.wait_simdt(1)
	space(); proc.wait_simdt(1)
	-- (its RCS blocks off too: the pod alone, as the playtest's in flight 3 - no joint at its core left)
	for i = B:get_partcount() - 1, 1, -1 do if B:get_partinfo(i).flags % 2 == 0 then B:break_part(i, 1) end end
	proc.wait_frames(3)
	local left = 0
	for i = 0, B:get_partcount() - 1 do if B:get_partinfo(i).flags % 2 == 0 then left = left + 1 end end
	check("pod alone", B:get_channel("stage:step") == 2 and left == 1, string.format("step %d, %d part(s) left", B:get_channel("stage:step"), left))
	-- the pod diving into the ground at 300 m/s, 60 deg below the horizon (faster, low in the air,
	-- its drag alone breaks it up now: the playtest's 5.5 km/s came of a pod without drag)
	launch(B, 150, 300, -60)
	local t0, top = oapi.get_simtime(), 0
	local hit = false
	while oapi.get_simtime() - t0 < 6 do
		proc.wait_frames(1)
		if destroyed(B) then hit = true; break end
	end
	-- (if not destroyed: where it is now - the playtest's pod flew on, bounced off the ground)
	local alt, spd = B:get_altitude(), B:get_airspeed()
	check("destroyed", hit, string.format("destroyed %s; %.0f m up at %.0f m/s %.1f s after", tostring(hit), alt, spd, oapi.get_simtime() - t0))
	proc.wait_frames(3)
	local f = io.open(os.getenv("ORBITER_LOG") or "Orbiter.log", "r")
	local msg = ""
	if f then
		for l in f:lines() do local m = l:match("B was destroyed: (.*)$"); if m then msg = m end end
		f:close()
	end
	local v = tonumber(msg:match("hit the ground at (%d+) m/s") or "0")
	check("named", v > 200 and msg:find("parachute") == nil, "the message: " .. msg)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
