-- [basebuilder] M7: helpers of the floating base tests (FloatingBaseTest, FloatingSaveTest).
local M = {}
function M.wait_s(t) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < t do proc.wait_frames(1) end end
-- base frame offsets (x south, z east) [m] to lng, lat about a point on body P
function M.offset(P, lng, lat, x, z)
	local R = oapi.get_size(P)
	return lng + z / (R * math.cos(lat)), lat - x / R
end
-- a ship landed on a pad put in free flight up m higher and dx, dz [m] (base
-- frame) away, its velocity the ground's where it stood: dropped
function M.lift(v, P, up, dx, dz)
	local st = v:get_status(2)
	local pp = oapi.get_globalpos(P)
	local here = oapi.global_to_equ(P, { x = pp.x + st.rpos.x, y = pp.y + st.rpos.y, z = pp.z + st.rpos.z })
	local lng, lat = M.offset(P, here.lng, here.lat, dx or 0, dz or 0)
	local p = oapi.equ_to_global(P, { lng = lng, lat = lat, rad = here.rad + up })
	st.status = 0
	st.rbody = P
	st.rpos = { x = p.x - pp.x, y = p.y - pp.y, z = p.z - pp.z }
	v:defset_status(st)
	proc.wait_frames(1)
end
-- its distance from P's centre less P's radius [m]
function M.meanalt(v, P)
	local p, pp = v:get_globalpos(), oapi.get_globalpos(P)
	return math.sqrt((p.x - pp.x)^2 + (p.y - pp.y)^2 + (p.z - pp.z)^2) - oapi.get_size(P)
end
return M
