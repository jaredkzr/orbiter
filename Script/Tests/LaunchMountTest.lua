-- [basebuilder] M9: launch mounts (Src/Orbiter/BaseKit.cpp SyncMounts, Baseobj.cpp
-- raised pads). A launch mount placed in a new Moon base brings its own pad,
-- numbered as the base's pads are; a ship launched on it stands on the mount's
-- table (6 m up on the medium mount, 3 m on the small), not on the ground under
-- it. Moved, the pad goes with it (refused while a ship stands there); removed,
-- the pad goes too.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("LaunchMountTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local lng, lat = B.offset(B.SITE_LNG, B.SITE_LAT, 3000, 0)
	local ok, err = oapi.base_create(hM, "Mount Base", lng, lat)
	T.check("create", ok, err)
	B.settle()
	local hb = B.base("Mount Base")
	-- an ordinary pad: the delta-glider's height over the ground on its gear
	local ip = oapi.base_add_pad(hM, "Mount Base", "small", -300, 0, 0)
	local im, merr = oapi.base_add_mesh(hM, "Mount Base", "BaseKit\\space_mount_medium", 0, 0, 0)
	B.settle()
	hb = B.base("Mount Base")
	local npad = oapi.get_basepadcount(hb)
	T.check("pad_made", im ~= nil and npad == 2, string.format("%s: %d pads", tostring(merr), npad))

	local function ground_out(plng, plat, r) -- (the levelled ground just off the table)
		local l, t = B.offset(plng, plat, r, 0)
		return (oapi.surface_elevation(hM, l, t))
	end
	local function stand(pad, name)
		local h, lerr = oapi.launch_pad(hM, "Mount Base", pad, "DeltaGlider", name)
		if not h then return nil, lerr end
		F.wait_s(5)
		local v = vessel.get_interface(h)
		local plng, plat = oapi.get_basepadequpos(hb, pad - 1) -- (0-based; launch_pad 1-based)
		local a1 = F.meanalt(v, hM)
		F.wait_s(1)
		local a2 = F.meanalt(v, hM)
		return h, a2 - ground_out(plng, plat, 12), math.abs(a2 - a1)
	end
	local h0, g = stand(1, "MG")
	T.check("gear", h0 ~= nil and g > 0 and g < 5, string.format("%.2f m over an ordinary pad", g or -1))
	if h0 then oapi.del_vessel(h0) end
	proc.wait_frames(2)

	local plng, plat = oapi.get_basepadequpos(hb, 1)
	local deck = (oapi.surface_elevation(hM, plng, plat)) - ground_out(plng, plat, 12)
	T.check("deck", math.abs(deck - 6.0) < 0.3, string.format("the table %.2f m over the ground", deck))
	local h1, a, drift = stand(2, "MM")
	T.check("on_table", h1 ~= nil and math.abs(a - g - 6.0) < 0.5 and drift < 0.05,
		string.format("%.2f m over the ground (gear %.2f), moved %.3f m in 1 s", a or -1, g or -1, drift or -1))

	-- moved: refused while the ship stands on its pad; then the pad goes with it
	local okm, err2 = oapi.base_move_object(hM, "Mount Base", im, 0, 100, 0)
	B.settle()
	T.check("move_refused", not okm and tostring(err2):find("pad") ~= nil, tostring(err2))
	if h1 then oapi.del_vessel(h1) end
	proc.wait_frames(2)
	okm, err2 = oapi.base_move_object(hM, "Mount Base", im, 0, 100, 0)
	B.settle()
	hb = B.base("Mount Base")
	local nlng, nlat = oapi.get_basepadequpos(hb, 1)
	local mlng, mlat = B.offset(lng, lat, 0, 100)
	local off = math.sqrt(((nlng - mlng) * math.cos(lat)) ^ 2 + (nlat - mlat) ^ 2) * oapi.get_size(hM)
	T.check("follows", okm and oapi.get_basepadcount(hb) == 2 and off < 0.5, string.format("%s: pad %.2f m from the mount", tostring(err2), off))
	local h2, a2 = stand(2, "MM2")
	T.check("on_table_moved", h2 ~= nil and math.abs(a2 - g - 6.0) < 0.5, string.format("%.2f m over the ground", a2 or -1))
	if h2 then oapi.del_vessel(h2) end
	proc.wait_frames(2)

	-- removed: its pad goes
	local okr, err3 = oapi.base_remove_object(hM, "Mount Base", im)
	B.settle()
	hb = B.base("Mount Base")
	T.check("gone", okr and oapi.get_basepadcount(hb) == 1, string.format("%s: %d pads", tostring(err3), oapi.get_basepadcount(hb)))

	-- the small mount: a 3 m table
	local is = oapi.base_add_mesh(hM, "Mount Base", "BaseKit\\space_mount_small", 200, 0, 0)
	B.settle()
	hb = B.base("Mount Base")
	local h3, a3 = stand(2, "MS")
	T.check("small_table", is ~= nil and h3 ~= nil and math.abs(a3 - g - 3.0) < 0.5, string.format("%.2f m over the ground", a3 or -1))
end)
