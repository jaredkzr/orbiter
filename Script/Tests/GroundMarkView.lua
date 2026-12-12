-- [basebuilder] M8: ground patches and roads seen in the Vulkan client
-- (Tests/Vulkan/GroundMarkView.cmake; Tests/Vulkan/GroundMarkView.py checks the
-- frames). From 70 m straight above: on the Moon the bare ground (m0), a small
-- pad (m1), then a road across the pad and a hangar whose patch reaches 3 m onto
-- it (m2); from 35 m in the Gibson Desert on Earth: the bare ground (e0), then a road (e1).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("GroundMarkView")

T.run(function()
	local hM, hE = B.moon(), oapi.get_objhandle("Earth")
	local function cam(ref, lng, lat, alt)
		oapi.set_cameramode({ mode = "ground", ref = ref, lng = math.deg(lng), lat = math.deg(lat), alt = alt, alt_above_ground = 1,
			phi = 0, tht = math.rad(-89) })
	end
	local function frame(name, n) proc.wait_frames(n); oapi.save_frame("GroundMarkView-" .. name .. ".png", 960, 540); proc.wait_frames(2) end
	-- the Moon
	cam("Moon", B.SITE_LNG, B.SITE_LAT, 70)
	frame("m0", 400)
	oapi.base_create(hM, "Mark View", B.SITE_LNG, B.SITE_LAT)
	oapi.base_add_pad(hM, "Mark View", "small", 0, 0, 0)
	B.settle()
	frame("m1", 300)
	oapi.base_add_road(hM, "Mark View", 0, 0, 0, 160, 8)
	oapi.base_add_mesh(hM, "Mark View", "BaseKit\\hangar", 0, 58, 0)
	B.settle()
	frame("m2", 300)
	-- Earth
	local el, eb = math.rad(125.0), math.rad(-24.0)
	cam("Earth", el, eb, 35) -- (lower: its lines a few pixels wide)
	frame("e0", 500)
	oapi.base_create(hE, "Mark Earth", el, eb)
	oapi.base_add_road(hE, "Mark Earth", 0, 0, math.rad(90), 160, 8)
	B.settle()
	frame("e1", 300)
	local n = #(oapi.base_groundmarks(oapi.get_basebyname(hM, "Mark View")) or {})
	T.check("Marks", n == 2, string.format("%d ground marks on the Moon base (a road, a patch)", n))
	if not T.failed then T.log("frames") end
end)
