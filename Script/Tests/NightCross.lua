-- Vulkan.NightCross (Tests/Vulkan/NightCross.py): from Shackleton southwards into the night.
-- The ship is carried along a great circle over the lunar south pole, away from the Sun,
-- the camera behind it: frame n is always at the same place.
local SHIP = "GL-1"
NC = {}
local function H (n) return oapi.get_objhandle (n) end

-- e: the Sun's height over the level horizon there [deg]; h: over the mean radius [m]; rate: degrees a frame
function NC.at (e, h, rate)
	local v, hb = vessel.get_interface (SHIP), H ("Moon")
	local s = vec.unit (vec.sub (oapi.get_globalpos (H ("Sun")), oapi.get_globalpos (hb)))
	local n = {x = 0, y = -1, z = 0}
	local t = vec.unit (vec.sub (n, vec.mul (s, vec.dotp (n, s))))
	local a = math.rad (e)
	local u = vec.add (vec.mul (s, math.sin (a)), vec.mul (t, math.cos (a)))
	local f = vec.sub (vec.mul (t, math.sin (a)), vec.mul (s, math.cos (a)))
	local r = oapi.get_size (hb) + h
	local st = v:get_status (2)
	st.rbody, st.status = hb, 0
	st.rpos, st.rvel, st.vrot = vec.mul (u, r), vec.mul (f, rate * math.pi / 180 / 0.1 * r), {x = 0, y = 0, z = 0}
	v:defset_status (st)
	local x = vec.crossp (u, f)
	v:set_rotationmatrix ({m11 = x.x, m12 = u.x, m13 = f.x, m21 = x.y, m22 = u.y, m23 = f.y, m31 = x.z, m32 = u.z, m33 = f.z})
	v:set_angvel ({x = 0, y = 0, z = 0})
end

-- one frame further on
function NC.go (e, h, rate) NC.e, NC.h, NC.rate = e, h, rate end
function NC.step () NC.at (NC.e, NC.h, NC.rate); NC.e = NC.e - NC.rate end

-- the camera behind the ship and above it, dist radii off
function NC.cam (dist)
	oapi.set_focusobject (H (SHIP)); oapi.set_cameratarget (H (SHIP), 0)
	oapi.set_cameramode ({mode = "track", trackmode = "relative", reldist = dist, phi = math.atan2 (0, 1), tht = math.asin (-0.243)})
	oapi.set_cameraaperture (math.rad (25))
end
