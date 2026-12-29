-- benchmark: DeltaGlider Vs crashing one after another in one session (Tests/Bench/CrashLoop.scn),
-- for what the video memory does: CRASH_N (default 8) of them into the ground at the Cape at
-- 120 m/s, 50 deg down, a new one every 12 s, the last one's wreck deleted (its pieces stay as the
-- game keeps them). CRASH_STEP [deg]: each that much farther south (default 0: the same place).
-- CRASH_LEAVE [s]: then a ship 110 km south, looked at for that long, and back. "bench: at" lines:
-- the wreckage. Needs the damage model (ORBITER_DAMAGE=1).
proc.wait_frames(2)
local earth = oapi.get_objhandle("Earth")
local speed, dive, pitch = 120, math.rad(50), math.rad(-50) -- (nose first: with the gear down a flatter one is a hard landing)
local alt = 4 + speed * math.sin(dive) * 2
local function lin(a, ka, b, kb) return vec.add(vec.mul(a, ka), vec.mul(b, kb)) end
local rest = vessel.get_interface("DV"):get_rawstatus(2) -- (raw: a table is read as the old status, without the place)
local lat = rest:get().surf_lat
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
local step, leave = math.rad(tonumber(os.getenv("CRASH_STEP") or "0")), tonumber(os.getenv("CRASH_LEAVE") or "0")
local function say(what)
	local far = 0
	for i = 0, oapi.get_debriscount() - 1 do if oapi.get_debrisinfo(oapi.get_debris(i)).far then far = far + 1 end end
	oapi.write_log(string.format("bench: at %.1f %s: %d pieces, %d far", oapi.get_simtime(), what, oapi.get_debriscount(), far))
end
for i = 1, tonumber(os.getenv("CRASH_N") or "8") do
	crash(vessel.get_interface(name))
	proc.wait_simdt(12)
	oapi.write_log(string.format("bench: crash %d at %.1f, %d pieces", i, oapi.get_simtime(), oapi.get_debriscount()))
	local next = "DV" .. i
	lat = lat - step
	rest:set({surf_lat = lat})
	local h = oapi.create_vessel(next, "DeltaGliderV", rest)
	if not h then oapi.write_log("bench: no new ship"); break end
	oapi.set_focusobject(h)
	oapi.del_vessel(name)
	name = next
	proc.wait_frames(3)
end
say("after the crashes")
if leave > 0 then
	rest:set({surf_lat = lat - math.rad(1)})
	local h = oapi.create_vessel("AWAY", "DeltaGlider", rest)
	oapi.set_focusobject(h)
	oapi.set_cameramode({mode='track', trackmode='free', reldist=3.5, phi=math.rad(215), tht=math.rad(14)})
	proc.wait_simdt(8); say("just away")
	proc.wait_simdt(20); say("away for 28 s")
	proc.wait_simdt(leave - 28); say("away longer")
	oapi.set_focusobject(oapi.get_objhandle(name))
	proc.wait_simdt(12); say("back")
end
oapi.write_log("bench: played")
oapi.exit(0)
