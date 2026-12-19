-- Camera exposure reference scene 03: the focus ship's nose 30 deg (EXP_SUN_DEG) from the Sun, in
-- the ecliptic plane, cockpit view: the Sun and the inner zodiacal light in the frame, nothing lit.
proc.wait_frames(2)
local v = vessel.get_focusinterface()
local a = math.rad(tonumber(os.getenv("EXP_SUN_DEG") or "30"))
local p = v:get_globalpos()
local s = vec.unit({x = -p.x, y = 0, z = -p.z})            -- towards the Sun (ecliptic plane; global y = ecliptic north)
local z = {x = s.x * math.cos(a) - s.z * math.sin(a), y = 0, z = s.x * math.sin(a) + s.z * math.cos(a)}
local y = {x = 0, y = 1, z = 0}
local x = vec.crossp(y, z)
v:set_rotationmatrix({m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z})
v:set_angvel({x=0, y=0, z=0})
