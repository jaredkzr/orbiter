-- [impl13] The prograde hold on a long ship (Scenarios/Tests/KitHoldTest.scn). The acceptance
-- playtest's rocket (Tests/Kit/KitBoosters), its boosters dropped, in orbit: three tanks and an
-- engine under the pod, turned only by the pod's four RCS blocks. The hold asked for a turn rate
-- of up to 5 deg/s whatever the ship could stop: it overshot by tens of degrees each way, swung
-- +-60 deg for minutes and spent the RCS propellant. Set with its nose straight up (90 deg off
-- prograde), the hold turns it to prograde and keeps it there.

local failed = false
local function log(s) oapi.write_log("KitHoldTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- set going east from above where it stands at height alt [m] and speed [m/s] (level), its nose
-- pitched [deg] above the horizon; no rotation
local function place(v, alt, speed, pitch)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local a = math.rad(pitch)
	local z = vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a)))
	local y = vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a)))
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
-- the angle [deg] between the nose (+z) and the velocity relative to the Earth
local function off(v)
	local vel = vec.sub(v:get_globalvel(), oapi.get_globalvel(earth))
	local nose = vec.unit(vec.sub(v:local2global({x = 0, y = 0, z = 1}), v:get_globalpos()))
	return math.deg(math.acos(math.max(-1, math.min(1, vec.dotp(nose, vec.unit(vel))))))
end
local function tank(v, id)
	for i = 0, v:get_propellantcount() - 1 do
		local h = v:get_propellanthandle(i)
		if v:get_propellantmaxmass(h) > 0 and i == id then return h end
	end
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local B = vessel.get_interface(oapi.get_objhandle("B"))
	-- the boosters dropped, high up; the core a fifth full (as the playtest's after its climb)
	place(B, 300000, 7726, 90)
	proc.wait_frames(5)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2)
	proc.wait_simdt(2)
	place(B, 300000, 7726, 90)
	local hrcs, hmain
	for i = 0, B:get_propellantcount() - 1 do
		local h = B:get_propellanthandle(i)
		local m = B:get_propellantmaxmass(h)
		if m > 300 and m < 500 then hrcs = h elseif m > 20000 then hmain = h end
	end
	if hmain then B:set_propellantmass(hmain, 0.2 * B:get_propellantmaxmass(hmain)) end
	check("set up", hrcs ~= nil and B:get_channel("stage:step") == 1, string.format("boosters dropped (step %d), RCS tank found %s; %.0f kg, %.0f deg off prograde", B:get_channel("stage:step"), tostring(hrcs ~= nil), B:get_mass(), off(B)))
	local rcs0 = hrcs and B:get_propellantmass(hrcs) or 0
	B:set_navmode(NAVMODE.PROGRADE, true)
	local t0 = oapi.get_simtime()
	local reached, worstAfter, last, rcsAt = nil, 0, 0, 0
	local trace = {}
	while oapi.get_simtime() - t0 < 600 do
		proc.wait_frames(5)
		local a, t = off(B), oapi.get_simtime() - t0
		if t - last >= 10 then trace[#trace + 1] = string.format("%.0f", a); last = t end
		if not reached and a < 5 then reached = t; rcsAt = hrcs and B:get_propellantmass(hrcs) or 0 end
		if reached then worstAfter = math.max(worstAfter, a) end
	end
	local used = rcs0 - (hrcs and B:get_propellantmass(hrcs) or 0)
	log("the angle off prograde every 10 s: " .. table.concat(trace, " "))
	check("turned", reached ~= nil, string.format("within 5 deg of prograde %s s after the hold was set", reached and string.format("%.0f", reached) or "never"))
	check("held", reached and worstAfter < 10, string.format("at most %.1f deg off after that (it swung +-60 deg)", worstAfter))
	check("still there", off(B) < 3, string.format("%.1f deg off at the end", off(B)))
	local holding = rcsAt - (hrcs and B:get_propellantmass(hrcs) or 0)
	check("propellant", used < 0.75 * rcs0 and holding < 0.05 * rcs0,
		string.format("the RCS used %.0f of %.0f kg in 10 minutes, %.0f kg of it holding (it ran dry in 3 minutes)", used, rcs0, holding))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
