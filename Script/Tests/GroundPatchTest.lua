-- [basebuilder] M8: ground patches and roads (Src/Orbiter/Base.cpp, Baseobj.cpp).
-- At a sloping site on the Moon a new base (GroundPatch = 5) gets a hangar: the
-- ground under it and 5 m about it is levelled, and the base describes its patch;
-- moved, the patch and the levelling go with it. Two roads, along and across the
-- slope: each level across its width, following the ground along it; a ship rests
-- on one. A pad on a road, a hangar's patch reaching onto it: one level with the
-- patch, the road ramped to it (no step). A stock base (Brighton Beach) edited: no patches, nothing levelled. A
-- floating base: no patches.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("GroundPatchTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local function elev(lng, lat) return (oapi.surface_elevation(hM, lng, lat)) end
	local function wait_sim(dt) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < dt do proc.wait_frames(1) end end
	-- a sloping site: > 2 m across 100 m (along z), searched about the test site
	local lng, lat
	for i = 0, 40 do
		local l1, b1 = B.offset(B.SITE_LNG, B.SITE_LAT, (i % 7) * 800, math.floor(i / 7) * 800)
		local l2, b2 = B.offset(l1, b1, 0, 100)
		if math.abs(elev(l1, b1) - elev(l2, b2)) > 2 then lng, lat = l1, b1; break end
	end
	T.check("site", lng ~= nil, "a sloping site found")
	if not lng then return end
	local function at(x, z) return elev(B.offset(lng, lat, x, z)) end
	-- the spread of the ground over points (base frame)
	local function spread(pts)
		local lo, hi = 1e30, -1e30
		for _, p in ipairs(pts) do local e = at(p[1], p[2]); lo = math.min(lo, e); hi = math.max(hi, e) end
		return hi - lo
	end
	-- a hangar's footprint (Config/BaseKit/Catalogue.cfg: x -24..24, z -32..20.3) and 4.5 m of its 5 m margin, about (x, z)
	local function corners(x, z)
		return { { x - 28.5, z - 36.5 }, { x + 28.5, z - 36.5 }, { x - 28.5, z + 24.8 }, { x + 28.5, z + 24.8 }, { x, z - 5.85 } }
	end
	local before = spread(corners(0, 0))
	T.check("sloped", before > 0.3, string.format("%.2f m over the hangar's patch before", before))

	oapi.base_create(hM, "Patch Base", lng, lat)
	oapi.base_add_mesh(hM, "Patch Base", "BaseKit\\hangar", 0, 0, 0)
	B.settle()
	proc.wait_frames(5)
	local s = spread(corners(0, 0))
	T.check("patch_level", s < 0.05, string.format("%.3f m over the hangar's patch (was %.2f)", s, before))
	local marks = oapi.base_groundmarks(B.base("Patch Base")) or {}
	local m = marks[1] or {}
	T.check("patch_marks", #marks == 1 and m.type == 1 and m.surface == 2 and math.abs((m.hl or 0) - 29) < 0.01
		and math.abs((m.hw or 0) - 31.15) < 0.01 and math.abs((m.z or 0) + 5.85) < 0.01,
		string.format("%d marks; type %s surface %s, %.2f x %.2f at %.2f %.2f", #marks, tostring(m.type), tostring(m.surface),
			m.hl or -1, m.hw or -1, m.x or 0, m.z or 0))

	-- moved: the old place's ground the data's again, the new place levelled
	local ok = oapi.base_move_object(hM, "Patch Base", 0, 0, -150, 0)
	B.settle()
	proc.wait_frames(5)
	local sOld, sNew = spread(corners(0, 0)), spread(corners(0, -150))
	T.check("patch_follows_move", ok and sOld > 0.3 and sNew < 0.05, string.format("old place %.2f m, new %.3f m", sOld, sNew))

	-- roads: along the slope (z) and across it (along x), 8 m wide
	local iA, eA = oapi.base_add_road(hM, "Patch Base", -150, 0, math.rad(90), 200, 8)
	local iB, eB = oapi.base_add_road(hM, "Patch Base", 150, 0, 0, 200, 8)
	B.settle()
	proc.wait_frames(5)
	T.check("roads_added", iA ~= nil and iB ~= nil, tostring(eA) .. " " .. tostring(eB))
	local worst = 0
	for k = -2, 2 do
		worst = math.max(worst, math.abs(at(-150 - 3.5, k * 45) - at(-150 + 3.5, k * 45))) -- (road A: across is x)
		worst = math.max(worst, math.abs(at(150 + k * 45, -3.5) - at(150 + k * 45, 3.5))) -- (road B: across is z)
	end
	local along = math.abs(at(-150, -95) - at(-150, 95))
	T.check("road_level_across", worst < 0.05 and along > 1, string.format("across %.3f m at worst; along road A %.2f m", worst, along))
	marks = oapi.base_groundmarks(B.base("Patch Base")) or {}
	local roads = 0
	for _, g in ipairs(marks) do if g.type == 0 and math.abs(g.hl - 100) < 0.01 and math.abs(g.hw - 4) < 0.01 then roads = roads + 1 end end
	T.check("road_marks", roads == 2 and marks[1].type == 0 and marks[#marks].type == 1, string.format("%d roads in %d marks", roads, #marks))

	-- a ship on road A
	local lr, br = B.offset(lng, lat, -150, 40)
	B.land_at(v, lr, br)
	local function above()
		local d = vec.length(vec.sub(v:get_globalpos(), oapi.get_globalpos(hM)))
		return d - oapi.get_size(hM) - elev(lr, br)
	end
	local a0 = above()
	wait_sim(10)
	local a1 = above()
	T.check("ship_on_road", v:get_flightstatus() % 2 == 1 and math.abs(a1 - a0) < 0.05 and a1 > 0 and a1 < 4,
		string.format("landed %s, %.3f m then %.3f m over the road", tostring(v:get_flightstatus() % 2 == 1), a0, a1))

	-- a small pad on road A and a hangar beside it, its patch reaching 3 m onto the pad:
	-- pad and patch one level; along the road the ground ramps to the pad, no step
	oapi.base_add_pad(hM, "Patch Base", "small", -150, -60, 0)
	oapi.base_add_mesh(hM, "Patch Base", "BaseKit\\hangar", -100, -60 + 5.85, 0)
	B.settle()
	proc.wait_frames(5)
	local dpp = math.abs(at(-150, -60) - at(-100, -60))
	T.check("pad_meets_patch", dpp < 0.05, string.format("pad %.3f m off the hangar's patch", dpp))
	local jump, zj = 0, 0
	for z = -60, 60 do
		local d = math.abs(at(-150, z + 1) - at(-150, z))
		if d > jump then jump, zj = d, z end
	end
	T.check("road_meets_pad", jump < 0.03, string.format("%.3f m in 1 m along road A at z %d at worst", jump, zj))

	-- a boulder 300-450 m out (the colliding ground scatter) under a short road: cleared
	do
		local R = oapi.get_size(hM)
		local cl, cb = B.offset(lng, lat, 375, 375)
		local bx, bz
		for _, o in ipairs(oapi.scatter_objects(hM, cl, cb, 75) or {}) do
			if o.collide then bx, bz = -(o.lat - lat) * R, (o.lng - lng) * R * math.cos(lat); break end
		end
		local function near()
			local n, ol, ob = 0, B.offset(lng, lat, bx, bz)
			for _, o in ipairs(oapi.scatter_objects(hM, ol, ob, 8) or {}) do if o.collide then n = n + 1 end end
			return n
		end
		local n0 = bx and near() or 0
		if bx then oapi.base_add_road(hM, "Patch Base", bx, bz, 0, 20, 8); B.settle(); proc.wait_frames(5) end
		local n1 = bx and near() or -1
		T.check("road_clear", bx ~= nil and n0 > 0 and n1 == 0,
			string.format("%d boulders within 8 m of %.0f %.0f before a road over it, %d after", n0, bx or 0, bz or 0, n1))
	end

	-- a stock base: no patches; a piece added levels nothing
	local hBB = oapi.get_basebyname(hM, "Brighton Beach")
	local bl, bb = oapi.get_baseequpos(hBB)
	local function atB(x, z) local R = oapi.get_size(hM); return elev(bl + z / (R * math.cos(bb)), bb - x / R) end
	local function spreadB()
		local lo, hi = 1e30, -1e30
		for _, p in ipairs(corners(900, 900)) do local e = atB(p[1], p[2]); lo = math.min(lo, e); hi = math.max(hi, e) end
		return hi - lo
	end
	local sb0 = spreadB()
	oapi.base_add_mesh(hM, "Brighton Beach", "BaseKit\\hangar", 900, 900, 0)
	B.settle()
	proc.wait_frames(5)
	local sb1 = spreadB()
	marks = oapi.base_groundmarks(oapi.get_basebyname(hM, "Brighton Beach")) or {}
	T.check("stock_unchanged", #marks == 0 and math.abs(sb1 - sb0) < 0.01, string.format("%d marks; spread %.3f m (was %.3f)", #marks, sb1, sb0))

	-- a floating base: none
	local lf, bf = B.offset(lng, lat, 3000, 0)
	oapi.base_create(hM, "Float Patch", lf, bf, 2000)
	oapi.base_add_mesh(hM, "Float Patch", "BaseKit\\hangar", 30, 0, 0)
	B.settle()
	marks = oapi.base_groundmarks(B.base("Float Patch")) or {}
	T.check("floating_none", #marks == 0, string.format("%d marks", #marks))
end)
