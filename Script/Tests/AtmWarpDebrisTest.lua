-- [impl13] The atmosphere's time-acceleration limit and far debris (Scenarios/Tests/
-- AtmWarpDebrisTest.scn). The acceptance playtest's rocket was held at 10x "while flying in the
-- atmosphere" 200 km up in orbit: the limit counted every piece of debris in the air, and its
-- dropped boosters were falling through it far behind. KitBoosters drops its boosters at 25 km:
-- the limit holds (it and its debris fly in the air). Set in orbit, 300 km up and far from them,
-- 100x is allowed.

local failed = false
local function log(s) oapi.write_log("AtmWarpDebrisTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
-- set going east from above where it stands at height alt [m], speed [m/s] along a path climbing
-- [deg], its nose along it; no rotation
local function place(v, alt, speed, climb)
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
	st.rvel = vec.mul(z, speed)
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth")
	R = oapi.get_size(earth)
	local B = vessel.get_interface(oapi.get_objhandle("B"))
	place(B, 25000, 1100, 20)
	proc.wait_frames(5)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(2)
	proc.wait_simdt(2)
	check("dropped", B:get_channel("stage:step") == 1, string.format("the boosters dropped (step %d), q %.1f kPa", B:get_channel("stage:step"), B:get_dynpressure() / 1000))
	oapi.set_tacc(100)
	proc.wait_frames(3)
	check("in the air", oapi.get_tacc() <= 10.0001, string.format("100x asked for in the air: %gx", oapi.get_tacc()))
	oapi.set_tacc(1)
	proc.wait_frames(2)
	-- in orbit, the debris (still in the air) hundreds of km away
	place(B, 300000, 7726, 0)
	proc.wait_frames(5)
	oapi.set_tacc(100)
	proc.wait_frames(10)
	check("in orbit", math.abs(oapi.get_tacc() - 100) < 1e-3, string.format("100x asked for in orbit, the debris far behind: %gx, %.0f km up", oapi.get_tacc(), B:get_altitude() / 1000))
	oapi.set_tacc(1)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
