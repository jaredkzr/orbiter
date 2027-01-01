-- turn.lua (Tests/Exposure/run.py motion): after TURN_WAIT s the camera turns TURN_DEG deg over TURN_DUR s, then holds.
-- TURN_MODE track: the external camera circles the focus ship at TURN_R ship sizes (0: as it is), TURN_THT deg up
--           cockpit: the cockpit view turns;  TURN_BACK=1: and back again afterwards
local fps = 60
local wait = tonumber(os.getenv("TURN_WAIT") or "5")
local dur = tonumber(os.getenv("TURN_DUR") or "12")
local deg = tonumber(os.getenv("TURN_DEG") or "360")
local r = tonumber(os.getenv("TURN_R") or "0")
local tht = math.rad(tonumber(os.getenv("TURN_THT") or "10"))
local phi0 = math.rad(tonumber(os.getenv("TURN_PHI") or "0"))
local mode = os.getenv("TURN_MODE") or "track"
local back = os.getenv("TURN_BACK") == "1"
local fov = tonumber(os.getenv("TURN_FOV") or "0")
local zoom = tonumber(os.getenv("TURN_ZOOM") or "1")
local tacc = tonumber(os.getenv("TURN_TACC") or "1")
proc.wait_frames(3)
if fov > 0 then oapi.set_cameraaperture(math.rad(fov / 2)) end
if tacc ~= 1 then oapi.set_tacc(tacc) end
if mode == "track" and r > 0 then oapi.set_cameramode({mode = 'track', trackmode = 'locked', reldist = r, phi = phi0, tht = tht}) end
if os.getenv("TURN_VC") == "1" then oapi.set_cameramode({mode = "cockpit", cockpitmode = "vc"}) end
proc.wait_frames(math.floor(wait * fps))
local n = math.floor(dur * fps)
local function sweep(sign)
	for i = 1, n do
		local u0, u1 = (i - 1) / n, i / n
		local s = function(u) return u * u * (3 - 2 * u) end
		local d = math.rad(deg) * (s(u1) - s(u0)) * sign
		if mode == "ship" then
			-- the focus ship turned about its own y axis (the cockpit view sweeps round)
			local v = vessel.get_focusinterface(); local R = v:get_rotationmatrix(); local c, s2 = math.cos(d), math.sin(d)
			v:set_rotationmatrix({m11 = R.m11 * c - R.m13 * s2, m12 = R.m12, m13 = R.m11 * s2 + R.m13 * c, m21 = R.m21 * c - R.m23 * s2, m22 = R.m22, m23 = R.m21 * s2 + R.m23 * c, m31 = R.m31 * c - R.m33 * s2, m32 = R.m32, m33 = R.m31 * s2 + R.m33 * c})
			v:set_angvel({x = 0, y = 0, z = 0})
		else oapi.rot_camera(d, 0, zoom ^ ((s(u1) - s(u0)) * sign)) end
		proc.wait_frames(1)
	end
end
sweep(1)
if back then proc.wait_frames(3 * fps); sweep(-1) end
