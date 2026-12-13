-- A scenario's ground camera on a body with a space in its name
-- (Scenarios/Tests/CameraSpaceNameTest.scn: TRACKMODE Ground Proxima b):
-- the camera is on Proxima b, not on the star Proxima.

local function log(s) oapi.write_log("CameraSpaceNameTest: " .. s) end
local function sub(a, b) return {x = a.x - b.x, y = a.y - b.y, z = a.z - b.z} end
local function len(a) return math.sqrt(a.x * a.x + a.y * a.y + a.z * a.z) end

proc.wait_frames(3)
local hp = oapi.get_objhandle("Proxima b")
local d = len(sub(oapi.get_cameraglobalpos(), oapi.get_globalpos(hp)))
local R = oapi.get_size(hp)
local _, mode = oapi.get_cameramode()
local ok = mode == "ground" and d > R and d < R + 20000
log(string.format("%s camera-ground-space mode %s, %.0f m from Proxima b's centre (radius %.0f m)",
	ok and "PASS" or "FAIL", tostring(mode), d, R))
oapi.exit(ok and 0 or 1)
