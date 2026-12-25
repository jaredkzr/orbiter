-- benchmark: DeltaGlider Vs crashing one after another in one session (Tests/Bench/CrashLoop.scn),
-- for what the video memory does: CRASH_N (default 8) of them into the ground at the Cape at
-- 90 m/s, 25 deg down, a new one every 12 s, the last one's wreck deleted (its pieces stay as the
-- game keeps them). Needs the damage model (ORBITER_DAMAGE=1).
proc.wait_frames(2)
local earth = oapi.get_objhandle("Earth")
local speed, dive, pitch = 90, math.rad(25), math.rad(-12)
local alt = 4 + speed * math.sin(dive) * 2
local function lin(a, ka, b, kb) return vec.add(vec.mul(a, ka), vec.mul(b, kb)) end
local rest = vessel.get_interface("DV"):get_status(2)
local function crash(A)
	local g = A:get_globalpos()
	local up = vec.unit(vec.sub(g, oapi.get_globalpos(earth)))
	local x = vec.sub(A:local2global({x=1, y=0, z=0}), g)
	local z = vec.sub(A:local2global({x=0, y=0, z=1}), g)
	local yv = vec.crossp(z, x)
	if vec.dotp(yv, up) < 0 then yv = vec.mul(yv, -1) end
	local path = lin(z, math.cos(dive), yv, -math.sin(dive))
	local zA, yA = lin(z, math.cos(pitch), yv, math.sin(pitch)), lin(yv, math.cos(pitch), z, -math.sin(pitch))
	local R = {m11=x.x, m12=yA.x, m13=zA.x, m21=x.y, m22=yA.y, m23=zA.y, m31=x.z, m32=yA.z, m33=zA.z}
	local st = A:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = vec.add(st.rpos, vec.mul(up, alt))
	st.rvel = vec.add(st.rvel, vec.mul(path, speed))
	st.arot = {x=math.atan2(R.m23, R.m33), y=-math.asin(R.m13), z=math.atan2(R.m12, R.m11)}
	A:defset_status(st)
	oapi.set_cameramode({mode='track', trackmode='free', reldist=3.5, phi=math.rad(215), tht=math.rad(14)})
end
oapi.write_log(string.format("bench: measure at %.3f", oapi.get_simtime()))
local name = "DV"
for i = 1, tonumber(os.getenv("CRASH_N") or "8") do
	crash(vessel.get_interface(name))
	proc.wait_simdt(12)
	oapi.write_log(string.format("bench: crash %d at %.1f, %d pieces", i, oapi.get_simtime(), oapi.get_debriscount()))
	local next = "DV" .. i
	local h = oapi.create_vessel(next, "DeltaGliderV", rest)
	if not h then oapi.write_log("bench: no new ship"); break end
	oapi.set_focusobject(h)
	oapi.del_vessel(name)
	name = next
	proc.wait_frames(3)
end
oapi.write_log("bench: played")
oapi.exit(0)
