-- The camera jumps light years in one frame (Scenarios/Tests/Vulkan/SkyJumpView.scn):
-- from the focus ship on the Moon to a ship launched on a pad on Proxima b
-- in the same frame. The galaxy sky starts a new bake on the async compute
-- queue while Proxima b's clouds are made, which wait for the GPU to be
-- idle; the frames must go on (once a GPU deadlock: the bake waited for
-- the frame being recorded).

local function log(s) oapi.write_log("SkyJumpView: " .. s) end
local P = oapi.get_objhandle("Proxima b")
local sub = oapi.global_to_equ(P, oapi.get_globalpos(oapi.get_objhandle("Proxima")))
local lng, lat = sub.lng - math.rad(35), math.rad(12)

proc.wait_frames(30)
oapi.base_create(P, "Jump", lng, lat)
proc.wait_frames(3)
oapi.base_add_pad(P, "Jump", "medium", 60, -50, 0)
proc.wait_frames(10)
local hb = oapi.get_basebyname(P, "Jump")
local h, e = oapi.launch_pad(P, "Jump", oapi.get_basepadcount(hb), "DeltaGlider", "DG-jump")
log("launch " .. tostring(h ~= nil) .. " " .. tostring(e))
oapi.set_cameratarget(h, 1) -- (the same frame)
oapi.set_cameramode({mode = "track", trackmode = "targetrelative", reldist = 6, phi = math.rad(200), tht = math.rad(12)})
for i = 1, 6 do proc.wait_frames(50); log("frame " .. i * 50) end
local ok = h ~= nil and oapi.get_cameratarget() == h
log((ok and "passed" or "FAIL camera") .. " (300 frames after the jump)")
oapi.exit(0)
