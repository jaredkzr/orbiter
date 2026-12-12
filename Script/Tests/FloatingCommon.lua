-- [basebuilder] M7: helpers of the floating base tests (FloatingBaseTest, FloatingSaveTest).
local M = {}
function M.wait_s(t) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < t do proc.wait_frames(1) end end
-- base frame offsets (x south, z east) [m] to lng, lat about a point on body P
function M.offset(P, lng, lat, x, z)
	local R = oapi.get_size(P)
	return lng + z / (R * math.cos(lat)), lat - x / R
end
-- a ship landed on a pad put in free flight up m higher and dx, dz [m] (base
-- frame) away, its velocity the ground's where it stood (and vdown [m/s]
-- downwards): dropped
function M.lift(v, P, up, dx, dz, vdown)
	local st = v:get_status(2)
	local pp = oapi.get_globalpos(P)
	local here = oapi.global_to_equ(P, { x = pp.x + st.rpos.x, y = pp.y + st.rpos.y, z = pp.z + st.rpos.z })
	local lng, lat = M.offset(P, here.lng, here.lat, dx or 0, dz or 0)
	local p = oapi.equ_to_global(P, { lng = lng, lat = lat, rad = here.rad + up })
	st.status = 0
	st.rbody = P
	st.rpos = { x = p.x - pp.x, y = p.y - pp.y, z = p.z - pp.z }
	if vdown then
		local r = math.sqrt(st.rpos.x^2 + st.rpos.y^2 + st.rpos.z^2)
		st.rvel = { x = st.rvel.x - vdown * st.rpos.x / r, y = st.rvel.y - vdown * st.rpos.y / r, z = st.rvel.z - vdown * st.rpos.z / r }
	end
	v:defset_status(st)
	proc.wait_frames(1)
end
-- its distance from P's centre less P's radius [m]
function M.meanalt(v, P)
	local p, pp = v:get_globalpos(), oapi.get_globalpos(P)
	return math.sqrt((p.x - pp.x)^2 + (p.y - pp.y)^2 + (p.z - pp.z)^2) - oapi.get_size(P)
end
-- a ship set landed at lng, lat on P by its status, at base hb (a base
-- handle; nil keeps the status's base: Lua's defset_status starts from it)
function M.set_landed(v, P, lng, lat, hb)
	local st = v:get_status(2)
	st.status = 1
	st.rbody = P
	if hb then st.base = hb end
	st.port = 0
	st.surf_lng, st.surf_lat, st.surf_hdg = lng, lat, 0.0
	v:defset_status(st)
	M.wait_s(1)
end
-- at most t [s] of simulated time with time acceleration k
function M.warp(k, t)
	oapi.set_tacc(k)
	M.wait_s(t)
	oapi.set_tacc(1)
end
return M
