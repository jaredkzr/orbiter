-- (copied from the build tree's Script/VkTest/bhview.lua for the camera exposure reference scenes)
-- view of the test black hole: the vessel BH_R masses out (default 30), on
-- the side away from the Galactic Centre (it behind the hole), nose to the
-- hole (BH_OFF degrees off, to the right); BH_MOTION rest (held on the
-- drive), orbit (circular, prograde, in the plane through the axis' normal)
-- or fall (dropped from rest)
local C, G = 299792458.0, 6.67430e-11
local function sub(a, b) return {x = a.x - b.x, y = a.y - b.y, z = a.z - b.z} end
local function add(a, b) return {x = a.x + b.x, y = a.y + b.y, z = a.z + b.z} end
local function mul(a, f) return {x = a.x * f, y = a.y * f, z = a.z * f} end
local function len(a) return math.sqrt(a.x * a.x + a.y * a.y + a.z * a.z) end
local function unit(a) return mul(a, 1 / len(a)) end
local function cross(a, b) return {x = a.y * b.z - a.z * b.y, y = a.z * b.x - a.x * b.z, z = a.x * b.y - a.y * b.x} end
proc.wait_frames(2)
local hole = oapi.get_objhandle(os.getenv("BH_HOLE") or "TestHole")
local M = G * oapi.get_mass(hole) / (C * C)
local r = tonumber(os.getenv("BH_R") or "30")
local motion = os.getenv("BH_MOTION") or "rest"
local v = vessel.get_interface("BH")
local hv = v:get_handle()
-- (the Galactic Centre's direction, global frame: ecliptic l 266.4, b -5.6)
local gc = {x = math.cos(math.rad(-5.6)) * math.cos(math.rad(266.4)), y = math.sin(math.rad(-5.6)), z = math.cos(math.rad(-5.6)) * math.sin(math.rad(266.4))}
if os.getenv("BH_DIR") == "donor" then
	-- (the donor behind the hole: the camera opposite it, BH_DONOFF degrees off)
	local don = oapi.get_objhandle(os.getenv("BH_DONOR") or "Hemera")
	local dd = unit(sub(oapi.get_globalpos(don), oapi.get_globalpos(hole)))
	local side = unit(cross(dd, {x = 0, y = 1, z = 0}))
	local off = math.rad(tonumber(os.getenv("BH_DONOFF") or "0"))
	gc = unit(add(mul(dd, math.cos(off)), mul(side, math.sin(off))))
elseif os.getenv("BH_DIR") == "edge" then
	-- (in the plane of the donor's orbit, BH_EDGEUP degrees out of it)
	local don = oapi.get_objhandle(os.getenv("BH_DONOR") or "Hemera")
	local rr = sub(oapi.get_globalpos(don), oapi.get_globalpos(hole))
	local n = unit(cross(rr, sub(oapi.get_globalvel(don), oapi.get_globalvel(hole))))
	local e = unit(cross(n, unit(rr)))
	local up = math.rad(tonumber(os.getenv("BH_EDGEUP") or "0"))
	gc = unit(add(mul(e, math.cos(up)), mul(n, math.sin(up))))
elseif os.getenv("BH_DIR") then
	local d = {}
	for n in os.getenv("BH_DIR"):gmatch("[^,]+") do d[#d + 1] = tonumber(n) end
	gc = unit({x = d[1], y = d[2], z = d[3]})
end
local pos = mul(gc, -r * M)
local vel = {x = 0, y = 0, z = 0}
if motion == "orbit" then
	-- (in the equatorial plane: the position's height dropped; Kerr's prograde Omega)
	pos = mul(unit({x = pos.x, y = 0, z = pos.z}), math.sqrt(r * r + 0.81) * M)
	local W = 1 / (r ^ 1.5 + 0.9) * C / M
	-- (Kerr x, y = global x, z; Omega z x pos)
	vel = {x = -W * pos.z, y = 0, z = W * pos.x}
end
local st = v:get_status(2)
st.status = 0
st.rbody = hole
st.rpos = pos
st.rvel = vel
v:defset_status(st)
proc.wait_frames(2)
local zs = unit(sub(oapi.get_globalpos(hole), v:get_globalpos()))
local xs = unit(cross({x = 0, y = 1, z = 0}, zs))
local off = math.rad(tonumber(os.getenv("BH_OFF") or "0"))
local z = unit(add(mul(zs, math.cos(off)), mul(xs, math.sin(off))))
local x = unit(cross({x = 0, y = 1, z = 0}, z))
local y = cross(z, x)
v:set_rotationmatrix({m11 = x.x, m12 = y.x, m13 = z.x, m21 = x.y, m22 = y.y, m23 = z.y, m31 = x.z, m32 = y.z, m33 = z.z})
v:set_angvel({x = 0, y = 0, z = 0})
proc.wait_frames(2)
if motion == "rest" then
	-- (held on the drive, reversed: -z, away from the hole)
	local rs = oapi.get_relstate(hv)
	oapi.set_reldrive(hv, -(rs.hover or 0), true)
end
oapi.write_log(string.format("bhview: %.1f M (%.0f km) from TestHole, %s", r, r * M / 1e3, motion))
if os.getenv("BH_WARP") then oapi.set_tacc(tonumber(os.getenv("BH_WARP"))) end
