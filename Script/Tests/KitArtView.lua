-- [basebuilder] M9: the corridor, launch mount and walkway kits seen in the
-- Vulkan client (Tests/Vulkan/KitArtView.cmake; Tests/Vulkan/KitArtView.py
-- checks the frames). Each kit from a ground camera, before (0) and after (1):
--  m: on the Moon, a hab, a straight, a bend, a 16 m straight and an airlock,
--     snapped door to door (the chain of builder::Snap), from 50 m south;
--  e: in the Gibson Desert on Earth, a medium launch mount and a delta-glider
--     launched on it (standing on its table, 6 m up), from 150 m south;
--  v: over Venus, two aerostats 320 m apart, then the walkway between them,
--     from beside its middle.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("KitArtView")

T.run(function()
	local hM, hE, hV = B.moon(), oapi.get_objhandle("Earth"), oapi.get_objhandle("Venus")
	local function cam(ref, lng, lat, alt, above, tht)
		oapi.set_cameramode({ mode = "ground", ref = ref, lng = math.deg(lng), lat = math.deg(lat), alt = alt, alt_above_ground = above,
			phi = math.pi / 2, tht = math.rad(tht) }) -- (phi: from east, counter-clockwise; north)
	end
	local function frame(name, n) proc.wait_frames(n); oapi.save_frame("KitArtView-" .. name .. ".png", 960, 540); proc.wait_frames(2) end
	local function off(P, lng, lat, x, z) return F.offset(P, lng, lat, x, z) end

	-- the Moon: a corridor chain
	local ml, mb = B.SITE_LNG, B.SITE_LAT
	local cl, cb = off(hM, ml, mb, 50, 8)
	cam("Moon", cl, cb, 14, 1, -12)
	frame("m0", 400)
	T.check("moon_base", oapi.base_create(hM, "Kit Moon", ml, mb), "made")
	local n = 0
	for _, p in ipairs({ { "space_hab_moon", 0, 0, 0 }, { "space_corridor_s8_moon", 0, 16.7, 0 }, { "space_corridor_bend_moon", 0, 24.7, 0 },
		{ "space_corridor_s16_moon", 12, 24.7, 270 }, { "space_corridor_airlock_moon", 22, 24.7, 270 } }) do
		local i, err = oapi.base_add_mesh(hM, "Kit Moon", "BaseKit\\" .. p[1], p[2], p[3], math.rad(p[4]))
		if i then n = n + 1 else T.log(p[1] .. ": " .. tostring(err)) end
	end
	B.settle()
	T.check("moon_pieces", n == 5, n .. " of 5 pieces")
	frame("m1", 300)

	-- Earth: a medium launch mount, a ship on its table
	local el, eb = math.rad(125.0), math.rad(-24.0)
	local ecl, ecb = off(hE, el, eb, 150, 0)
	cam("Earth", ecl, ecb, 40, 1, 2)
	frame("e0", 500)
	oapi.base_create(hE, "Kit Earth", el, eb)
	local im, merr = oapi.base_add_mesh(hE, "Kit Earth", "BaseKit\\launch_mount_medium", 0, 0, 0)
	B.settle()
	T.check("mount", im ~= nil, tostring(merr))
	local h, lerr = oapi.launch_pad(hE, "Kit Earth", 1, "DeltaGlider", "KA-1")
	T.check("launch", h ~= nil, tostring(lerr))
	frame("e1", 400)
	if h then
		local v = vessel.get_interface(h)
		local a = F.meanalt(v, hE) - oapi.surface_elevation(hE, off(hE, el, eb, 40, 0))
		T.check("on_table", a > 6.5 and a < 8.5, string.format("%.2f m over the ground beside the mount (table 6 m)", a))
	end

	-- Venus: two aerostats, then the walkway between them
	local sub = oapi.global_to_equ(hV, oapi.get_globalpos(oapi.get_objhandle("Sun")))
	local vl, vb = sub.lng - math.rad(30.0), math.rad(10.0)
	oapi.base_create(hV, "Kit Venus", vl, vb, 50000)
	local ia = oapi.base_add_mesh(hV, "Kit Venus", "BaseKit\\space_aerostat", 0, 320, 0)
	B.settle()
	local vcl, vcb = off(hV, vl, vb, 110, 160)
	cam("Venus", vcl, vcb, 50012, 0, -4)
	frame("v0", 400)
	local iw, werr = oapi.base_add_walkway(hV, "Kit Venus", 0, ia or -1)
	B.settle()
	T.check("walkway", iw ~= nil, tostring(werr))
	frame("v1", 300)
	if not T.failed then T.log("frames") end
end)
