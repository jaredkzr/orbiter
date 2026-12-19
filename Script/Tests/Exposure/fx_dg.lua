-- (copied from the build tree's Script/VkTest/fx_dg.lua for the camera exposure reference scenes)
-- (VkTest/fx_dg: FX audit. FX_VESSEL (default GL-01) put in flight at FX_ALT [m] (0: stays landed),
-- FX_SPD [m/s] horizontally along its heading, nose up FX_PITCH [deg] (angle of attack),
-- main engines FX_MAIN (0..1), hover FX_HOVER (0..1); camera FX_CAM_R/PHI/THT (track, target relative))
proc.wait_frames(3)
local function env(n, d) return tonumber(os.getenv(n) or d) end
local A = vessel.get_interface(os.getenv("FX_VESSEL") or "GL-01")
local alt, speed = env("FX_ALT", "0"), env("FX_SPD", "0")
if alt > 0 then
	local earth = oapi.get_objhandle("Earth")
	local g = oapi.get_globalpos(A:get_handle())
	local up = vec.unit(vec.sub(g, oapi.get_globalpos(earth)))
	local x = vec.sub(A:local2global({x=1, y=0, z=0}), g)
	local z = vec.sub(A:local2global({x=0, y=0, z=1}), g)
	z = vec.unit(vec.sub(z, vec.mul(up, vec.dotp(z, up)))) -- (level)
	x = vec.unit(vec.crossp(up, z)); if vec.dotp(x, vec.sub(A:local2global({x=1, y=0, z=0}), g)) < 0 then x = vec.mul(x, -1) end
	local st = A:get_status(2)
	local ground = st.rvel
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = vec.add(st.rpos, vec.mul(up, alt))
	st.rvel = vec.add(ground, vec.mul(z, speed))
	A:defset_status(st)
	proc.wait_frames(1)
	local p = math.rad(env("FX_PITCH", "0"))
	local zp = vec.add(vec.mul(z, math.cos(p)), vec.mul(up, math.sin(p)))
	local yp = vec.sub(vec.mul(up, math.cos(p)), vec.mul(z, math.sin(p)))
	A:set_rotationmatrix({m11=x.x, m12=yp.x, m13=zp.x, m21=x.y, m22=yp.y, m23=zp.y, m31=x.z, m32=yp.z, m33=zp.z})
	A:set_angvel({x=0, y=0, z=0})
	A:set_adclevel(AIRCTRL.ELEVATORTRIM, env("FX_TRIM", "0"))
end
local function levels()
	A:set_thrustergrouplevel(THGROUP.MAIN, env("FX_MAIN", "0"))
	if os.getenv("FX_HOVER") then A:set_thrustergrouplevel(THGROUP.HOVER, env("FX_HOVER", "0")) end
end
levels()
oapi.set_cameramode({mode="track", trackmode="targetrelative", reldist=env("FX_CAM_R", "4"), phi=env("FX_CAM_PHI", "0.4"), tht=env("FX_CAM_THT", "0.15")})
oapi.write_log(string.format("fx_dg: %s alt %.0f speed %.0f", A:get_name(), alt, speed))
-- (no autopilot: hold the levels; FX_HOLD: hold the attitude too, a steady view of the wake)
local hold = os.getenv("FX_HOLD")
-- (FX_HOVER_ALT [m]: the hover engines hold this altitude above the ground, PD + integral)
local hAlt = os.getenv("FX_HOVER_ALT") and env("FX_HOVER_ALT", "0")
local integ, prev = 0.5, nil
while true do
	proc.wait_frames(1)
	if hAlt then
		local dt = math.max(oapi.get_simstep(), 1e-3)
		local a = A:get_altitude(ALTMODE.GROUND)
		local vs = prev and (a - prev) / dt or 0; prev = a
		local err = hAlt - a
		integ = math.min(math.max(integ + 0.15 * err * dt, 0), 1)
		A:set_thrustergrouplevel(THGROUP.HOVER, math.min(math.max(integ + 0.05 * err - 0.12 * vs, 0), 1))
		A:set_thrustergrouplevel(THGROUP.MAIN, env("FX_MAIN", "0"))
		A:set_angvel({x=0, y=0, z=0})
	else levels() end
	if hold then A:set_angvel({x=0, y=0, z=0}) end
end
