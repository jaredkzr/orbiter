-- benchmark: a DeltaGlider V crashing (Tests/Bench/DGVCrash.scn at the Cape, DGVCrashSea.scn
-- in the Atlantic), the ship in focus as a player's is. CRASH_KIND:
--   hard    into the ground at 90 m/s, 25 deg down (default)
--   glance  80 m/s, 5 deg down, 25 deg of bank, gear up: a wing tip first, then sliding
--   sea     70 m/s, 10 deg down, nose 4 deg up (DGVCrashSea.scn)
--   air     torn apart in the air: 1200 m up, 650 m/s, thrown 50 deg across the flow after 2 s
--   parts   one part broken off every 1.5 s, in orbit-free level flight (no destruction)
-- CRASH_VIEW: ext (default, a free camera behind and aside, following it as a player's) or
-- cockpit (ext: CRASH_PHI [deg] about it, CRASH_DIST [radii] away). Fixed or real steps; the run goes on to BENCH_AFTER [s] (default 14) after the first
-- part lost. Log lines: "bench: measure at", "bench: break at" (each step with new debris),
-- "bench: crash at" (three pieces or more), and the pieces' states 1, 4 and 10 s after the
-- first break ("state:": the same before and after a change that is not to change the physics).
-- Needs the damage model (ORBITER_DAMAGE=1).
proc.wait_frames(2)
local kind, view = os.getenv("CRASH_KIND") or "hard", os.getenv("CRASH_VIEW") or "ext"
local after = tonumber(os.getenv("BENCH_AFTER") or "14")
local lead = tonumber(os.getenv("CRASH_LEAD") or "3") -- [s] of flight before it meets the ground
local earth = oapi.get_objhandle("Earth")
local A = vessel.get_interface("DV")
local K = ({ hard = {90, 25, -12, 0}, glance = {80, 5, 2, 25}, sea = {70, 10, 4, 0}, air = {650, 0, 2, 0}, parts = {150, 0, 4, 0} })[kind]
local speed, dive, pitch, bank = K[1], math.rad(K[2]), math.rad(K[3]), math.rad(K[4])
local alt = (kind == "air" and 1200) or (kind == "parts" and 3000) or (4 + speed * math.sin(dive) * lead + 4.9 * lead * lead * 0.0)
local g = A:get_globalpos()
local up = vec.unit(vec.sub(g, oapi.get_globalpos(earth)))
local x = vec.sub(A:local2global({x=1, y=0, z=0}), g)
local z = vec.sub(A:local2global({x=0, y=0, z=1}), g)
local yv = vec.crossp(z, x)
if vec.dotp(yv, up) < 0 then yv = vec.mul(yv, -1) end
local function lin(a, ka, b, kb) return vec.add(vec.mul(a, ka), vec.mul(b, kb)) end
local path = lin(z, math.cos(dive), yv, -math.sin(dive))
local function attitude(pitch)
	local zA, yA = lin(z, math.cos(pitch), yv, math.sin(pitch)), lin(yv, math.cos(pitch), z, -math.sin(pitch))
	local xA, yB = lin(x, math.cos(bank), yA, -math.sin(bank)), lin(yA, math.cos(bank), x, math.sin(bank))
	return {m11=xA.x, m12=yB.x, m13=zA.x, m21=xA.y, m22=yB.y, m23=zA.y, m31=xA.z, m32=yB.z, m33=zA.z}
end
local R = attitude(pitch)
local st = A:get_status(2)
st.status = 0; st.vrot = {x=0, y=0, z=0}
st.rpos = vec.add(st.rpos, vec.mul(up, alt))
st.rvel = vec.add(st.rvel, vec.mul(path, speed))
st.arot = {x=math.atan2(R.m23, R.m33), y=-math.asin(R.m13), z=math.atan2(R.m12, R.m11)}
A:defset_status(st)
proc.wait_frames(1)
A:set_rotationmatrix(R)
if view == "cockpit" then oapi.set_cameramode({mode='cockpit'})
else
	oapi.set_cameramode({mode='track', trackmode='free', reldist=tonumber(os.getenv("CRASH_DIST") or "3.5"), phi=math.rad(tonumber(os.getenv("CRASH_PHI") or "215")), tht=math.rad(14)})
	oapi.set_cameraaperture(math.rad(50) / 2)
end
local t0 = oapi.get_simtime()
oapi.write_log(string.format("bench: measure at %.3f", t0))
local function states(tag)
	local e = oapi.get_globalpos(earth)
	for i = 0, oapi.get_debriscount() - 1 do
		local h = oapi.get_debris(i)
		local inf, p, v = oapi.get_debrisinfo(h), oapi.get_globalpos(h), oapi.get_globalvel(h)
		oapi.write_log(string.format("state: %s %s %.6f %.5f %.5f %.5f %.6f %.6f %.6f", tag, inf.name, inf.mass, p.x - e.x, p.y - e.y, p.z - e.z, v.x, v.y, v.z))
	end
end
local crashT, firstT, nd = nil, nil, 0
local marks, mi = {1, 4, 10}, 1
local nextPart, part = t0 + 2, 0
while true do
	proc.wait_frames(1)
	local t = oapi.get_simtime()
	local n = oapi.get_debriscount()
	if kind == "air" and R and t >= t0 + 2 then A:set_rotationmatrix(attitude(math.rad(50))); R = nil end
	-- (held as it comes in, until it touches)
	if n == 0 and R and not A:get_groundcontact() and not A:get_waterstate().wet then A:set_rotationmatrix(R); A:set_angvel({x=0, y=0, z=0}) end
	if kind == "parts" and t >= nextPart and part < 12 then
		nextPart = t + 1.5
		repeat part = part + 1 until part >= A:get_partcount() or A:break_part(A:get_partcount() - part, 0.5) > 0
	end
	if n > nd then
		oapi.write_log(string.format("bench: break at %.3f", t))
		nd = n
		if not firstT then firstT = t end
	end
	if not crashT and n >= 3 then crashT = t; oapi.write_log(string.format("bench: crash at %.3f", t)) end
	if firstT and mi <= #marks and t - firstT >= marks[mi] then states(tostring(marks[mi])); mi = mi + 1 end
	if firstT and t - firstT > after then break end
	if t - t0 > 60 then oapi.write_log("bench: no crash within 60 s"); break end
end
oapi.write_log(string.format("bench: played %.1f s, %d pieces, first break at %.3f", oapi.get_simtime() - t0, nd, firstT or -1))
oapi.exit(0)
