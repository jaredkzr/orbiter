-- [basebuilder] M8: ground patches and roads seen in the Vulkan client
-- (Tests/Vulkan/GroundMarkView.cmake; Tests/Vulkan/GroundMarkView.py checks the
-- frames). From 70 m straight above: on the Moon the bare ground (m0), a small
-- pad (m1), then a road across the pad and a hangar whose patch reaches 3 m onto
-- it (m2); two domes whose patches overlap (m3, 800 m east; m4 the same at night); from 35 m in the Gibson
-- Desert on Earth: the bare ground (e0), then a road (e1) - after a base 1 km away with
-- 64 roads (more marks than the frame took before).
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
	-- two domes 50 m apart (z), their patches overlapping 9 m: one joined patch, no seam (m3)
	local cl, cb = B.offset(B.SITE_LNG, B.SITE_LAT, 0, 800)
	oapi.base_create(hM, "Cluster View", cl, cb)
	oapi.base_add_mesh(hM, "Cluster View", "BaseKit\\space_dome", 0, 0, 0)
	oapi.base_add_mesh(hM, "Cluster View", "BaseKit\\space_dome", 0, 50, 0)
	B.settle()
	local ml, mb = B.offset(cl, cb, 0, 27)
	cam("Moon", ml, mb, 70)
	frame("m3", 400)
	-- the same at night (half a lunation on): the patch no lighter than the ground (m4)
	local mjd0 = oapi.get_simmjd()
	oapi.set_simmjd(mjd0 + 14.77)
	frame("m4", 300)
	oapi.set_simmjd(mjd0)
	-- Earth
	local el, eb = math.rad(125.0), math.rad(-24.0)
	cam("Earth", el, eb, 35) -- (lower: its lines a few pixels wide)
	frame("e0", 500)
	-- (a base nearby with 64 roads, made first: the frame's 64 marks before Mark Earth's)
	local fl, fb = B.offset(el, eb, 1000, 0)
	oapi.base_create(hE, "Earth Filler", fl, fb)
	for i = 0, 63 do oapi.base_add_road(hE, "Earth Filler", (i % 8) * 40, math.floor(i / 8) * 40, 0, 20, 4) end
	oapi.base_create(hE, "Mark Earth", el, eb)
	oapi.base_add_road(hE, "Mark Earth", 0, 0, math.rad(90), 160, 8)
	B.settle()
	frame("e1", 300)
	local n = #(oapi.base_groundmarks(oapi.get_basebyname(hM, "Mark View")) or {})
	T.check("Marks", n == 2, string.format("%d ground marks on the Moon base (a road, a patch)", n))
	if not T.failed then T.log("frames") end
end)
