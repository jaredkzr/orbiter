-- The far city after a start on the Moon (Scenarios/Tests/Vulkan/FarCityView.scn).
-- The Moon's scene is drawn first, so that a ray tracing structure is the first
-- thing in device memory; then the focus goes to a ship at the Cape, where the
-- buildings far off are made on worker threads (once a crash: their buffers were
-- in the structures' memory, which the CPU cannot write). Then away before
-- the first of them are in, back, and the end while New York's are being made.

local function log(s) oapi.write_log("FarCityView: " .. s) end
local E1, E2, E3 = oapi.get_objhandle("E1"), oapi.get_objhandle("E2"), oapi.get_objhandle("E3")
local path = os.getenv("ORBITER_LOG") or "Orbiter.log"

-- the last "far city: N drawn" (ORBITER_VK_PROFILE) after byte p of the log
local function drawn(p)
	local f = io.open(path, "r")
	if not f then return 0, p end
	f:seek("set", p)
	local n = 0
	for x in f:read("*a"):gmatch("far city: (%d+) drawn") do n = tonumber(x) end
	local e = f:seek("end")
	f:close()
	return n, e
end

local function go(h, name)
	oapi.set_focusobject(h)
	oapi.set_cameratarget(h, 1)
	oapi.set_cameramode({mode = "track", trackmode = "targetrelative", reldist = 5, phi = math.rad(200), tht = math.rad(15)})
	log("to " .. name)
end

-- frames until some are drawn (0: none in max frames)
local function wait_drawn(max)
	local _, p = drawn(0)
	for i = 1, max / 20 do
		proc.wait_frames(20)
		local n = drawn(p)
		if n > 0 then log(n .. " drawn after " .. i * 20 .. " frames"); return n end
	end
	return 0
end

proc.wait_frames(100)
log("the Moon drawn")
go(E2, "the Cape")
local a = wait_drawn(4000)
go(E1, "the Moon")
proc.wait_frames(60)
go(E2, "the Cape")
proc.wait_frames(15)
go(E1, "the Moon")
proc.wait_frames(60)
go(E2, "the Cape")
local b = wait_drawn(4000)
go(E3, "New York")
proc.wait_frames(200) -- (its tiles take 6 s, some 900 frames)
log((a > 0 and b > 0) and "passed" or "FAIL none drawn")
oapi.exit(0)
