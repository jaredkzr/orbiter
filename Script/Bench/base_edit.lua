-- benchmark (base builder, acceptance): the frame time of live base edits
-- (Tests/Bench/BaseEdit*.scn), real-time steps. BENCH_SITE picks the place:
--  moon:  a base of 24 pieces made beside the ship 2.3 km north of Brighton
--         Beach (habs, corridors, garages, pads, a launch mount), then edits;
--  cape:  Cape Canaveral (a stock base on Earth, cities and scatter about it):
--         its buildings moved and turned;
--  venus: a floating base 50 km over Venus, three aerostats with buildings on
--         their decks and walkways between them, then edits.
-- Edits (one a second, BENCH_EDITS of them): a piece moved 12 m, turned,
-- a corridor added, removed; on Venus a walkway removed and made again. The
-- frame of each edit and the worst of the 30 frames after it (VK base remade,
-- hulls, levelling) are logged ("BASEEDIT:"); the spec's budget is ~50 ms.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local site = os.getenv("BENCH_SITE") or "moon"
local nedits = tonumber(os.getenv("BENCH_EDITS") or "40")
local function log(s) oapi.write_log("BASEEDIT: " .. s) end
local function cam(ref, lng, lat, alt, above, phi, tht)
	oapi.set_cameramode({ mode = "ground", ref = ref, lng = math.deg(lng), lat = math.deg(lat), alt = alt,
		alt_above_ground = above, phi = phi, tht = math.rad(tht) })
end
local function add(P, base, mesh, x, z, deg)
	local i, err = oapi.base_add_mesh(P, base, "BaseKit\\" .. mesh, x, z, math.rad(deg or 0))
	if not i then log(string.format("refused %s at %g %g: %s", mesh, x, z, tostring(err))) end
	return i
end

-- one edit: the frame that makes it, then the worst of the next 30
local worst, sum, n = 0, 0, 0
local function timed(name, fn)
	local ok, err = fn()
	local t0 = oapi.get_systime()
	proc.wait_frames(1)
	local t1 = oapi.get_systime()
	local after = 0
	for _ = 1, 30 do
		local a = oapi.get_systime()
		proc.wait_frames(1)
		after = math.max(after, oapi.get_systime() - a)
	end
	local f = (t1 - t0) * 1000
	worst = math.max(worst, f, after * 1000)
	sum, n = sum + f, n + 1
	log(string.format("edit %d %s %s frame %.1f ms after %.1f ms%s", n, name, ok and "ok" or "REFUSED", f, after * 1000,
		ok and "" or (" " .. tostring(err))))
end
local function idle(s) local t = oapi.get_simtime(); while oapi.get_simtime() - t < s do proc.wait_frames(1) end end

local P, base, edits
if site == "moon" then
	P, base = B.moon(), "Bench Moon"
	local l, b = B.SITE_LNG, B.SITE_LAT
	oapi.base_create(P, base, l, b)
	B.settle()
	-- a hab street: habs with corridors between, garages, a greenhouse, ISRU, pads, a mount
	local k = 0
	for row = 0, 2 do
		local x = -120 + row * 60
		for col = 0, 2 do
			local z = 40 + col * 33.4
			if add(P, base, "space_hab_moon", x, z, 0) then k = k + 1 end
		end
	end
	for _, p in ipairs({ { "space_garage", -120, 160 }, { "space_garage", -60, 160 }, { "space_greenhouse", 0, 160 },
		{ "space_isru_moon", -120, -40 }, { "space_dome", -40, -40 }, { "space_comms", 20, -40 },
		{ "space_mount_small", 120, 0 }, { "space_padberm_moon", 120, 140 } }) do
		if add(P, base, p[1], p[2], p[3]) then k = k + 1 end
	end
	for _, s in ipairs({ { "small", 60, 60 }, { "medium", 60, 160 }, { "large", 200, 60 } }) do
		if oapi.base_add_pad(P, base, s[1], s[2], s[3], 0) then k = k + 1 end
	end
	B.settle()
	log(string.format("base of %d pieces", #oapi.base_objects(P, base)))
	local cl, cb = B.offset(l, b, 260, 60)
	cam("Moon", cl, cb, 30, 1, math.pi / 2, -6)
	local hab = 0 -- (the first hab)
	local o = oapi.base_objects(P, base)[hab + 1]
	edits = {
		function() return oapi.base_move_object(P, base, hab, o.x + 12, o.z, o.rot) end,
		function() return oapi.base_move_object(P, base, hab, o.x + 12, o.z, o.rot + math.rad(90)) end,
		function() return oapi.base_move_object(P, base, hab, o.x, o.z, o.rot) end,
		function() local i, e = add(P, base, "space_corridor_s16_moon", 40, 0, 0); return i ~= nil, e end,
		function() local objs = oapi.base_objects(P, base); return oapi.base_remove_object(P, base, #objs - 1) end,
	}
elseif site == "cape" then
	P, base = oapi.get_objhandle("Earth"), "Cape Canaveral"
	local hb = oapi.get_basebyname(P, base)
	local l, b = oapi.get_baseequpos(hb)
	local idx = {}
	for i, o in ipairs(oapi.base_objects(P, base)) do if o.kind == "MESH" and #idx < 3 then idx[#idx + 1] = i - 1 end end
	log(string.format("Cape Canaveral: %d objects, moving %d", #oapi.base_objects(P, base), #idx))
	local o = oapi.base_objects(P, base)[idx[1] + 1]
	local cl, cb = F.offset(P, l, b, o.x + 400, o.z)
	cam("Earth", cl, cb, 60, 1, math.pi / 2, -5)
	edits = {}
	for _, j in ipairs(idx) do
		local oj = oapi.base_objects(P, base)[j + 1]
		edits[#edits + 1] = function() return oapi.base_move_object(P, base, j, oj.x + 12, oj.z, oj.rot) end
		edits[#edits + 1] = function() return oapi.base_move_object(P, base, j, oj.x + 12, oj.z, oj.rot + math.rad(30)) end
		edits[#edits + 1] = function() return oapi.base_move_object(P, base, j, oj.x, oj.z, oj.rot) end
	end
else -- venus
	P, base = oapi.get_objhandle("Venus"), "Bench Venus"
	local sub = oapi.global_to_equ(P, oapi.get_globalpos(oapi.get_objhandle("Sun")))
	local l, b = sub.lng - math.rad(30.0), math.rad(10.0)
	oapi.base_create(P, base, l, b, 50000)
	B.settle()
	local a1 = add(P, base, "space_aerostat", 0, 320, 0)
	local a2 = add(P, base, "space_aerostat", 280, 240, 0)
	B.settle()
	for _, p in ipairs({ { "space_hab_moon", -10, -10 }, { "space_greenhouse", 15, 15 }, { "space_hab_moon", -10, 310 },
		{ "space_comms", 15, 335 }, { "space_garage", 280, 240 } }) do add(P, base, p[1], p[2], p[3]) end
	oapi.base_add_walkway(P, base, 0, a1 or -1)
	oapi.base_add_walkway(P, base, a1 or -1, a2 or -1)
	B.settle()
	log(string.format("base of %d objects", #oapi.base_objects(P, base)))
	local cl, cb = F.offset(P, l, b, 300, 60)
	cam("Venus", cl, cb, 50060, 0, math.pi / 2, -8)
	-- (objects: the aerostats 0-2, the five buildings 3-7, the greenhouse 4; the walkways last)
	local gh = oapi.base_objects(P, base)[5]
	edits = {
		function() return oapi.base_move_object(P, base, 4, gh.x + 12, gh.z, gh.rot) end,
		function() return oapi.base_move_object(P, base, 4, gh.x, gh.z, gh.rot) end,
		function() local objs = oapi.base_objects(P, base); return oapi.base_remove_object(P, base, #objs - 1) end, -- (the walkway a1-a2)
		function() local i, e = oapi.base_add_walkway(P, base, a1 or -1, a2 or -1); return i ~= nil, e end,
	}
end

idle(15) -- (terrain and tiles in after the camera moved)
local t0 = oapi.get_simtime()
oapi.write_log(string.format("bench: measure at %.3f", t0))
for e = 1, nedits do
	timed(site .. "-" .. ((e - 1) % #edits + 1), edits[(e - 1) % #edits + 1])
	idle(1)
end
log(string.format("%s: %d edits, mean edit frame %.1f ms, worst frame within 30 after an edit %.1f ms (budget 50)",
	site, n, sum / math.max(n, 1), worst))
oapi.write_log(string.format("bench: done at %.3f worst %.1f ms", oapi.get_simtime(), worst))
oapi.exit(0)
