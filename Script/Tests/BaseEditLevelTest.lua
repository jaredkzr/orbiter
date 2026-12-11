-- [basebuilder] An edited base's ground (Src/Orbiter/BaseEdit.h, TerrainDetail):
-- at a sloping site on the Moon a base is made with a large pad; after the
-- edit the ground at the pad is levelled, 5 km away it is as it was; a ship
-- landed 60 m from the pad (on its blend) is set down on the new ground. Deleted, the
-- ground at the pad is the data's again.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditLevelTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local function elev(lng, lat) return (oapi.surface_elevation(hM, lng, lat)) end
	-- a sloping site: > 2 m across 100 m (searched about the test site)
	local lng, lat
	for i = 0, 40 do
		local l1, b1 = B.offset(B.SITE_LNG, B.SITE_LAT, (i % 7) * 800, math.floor(i / 7) * 800)
		local l2, b2 = B.offset(l1, b1, 0, 100)
		if math.abs(elev(l1, b1) - elev(l2, b2)) > 2 then lng, lat = l1, b1; break end
	end
	T.check("Site", lng ~= nil, "a sloping site found")
	if not lng then return end
	local reach = 0.5 * 100 -- (a large pad: SCALE 1.6 of a 60 m pad, half of it [m] about)
	local lr, br = B.offset(lng, lat, 0, reach * 0.5)
	local lf, bf = B.offset(lng, lat, 0, 5000)
	local e0, ef0 = elev(lng, lat), elev(lf, bf)
	T.check("Sloped", math.abs(e0 - elev(lr, br)) > 0.1, string.format("%.2f m across the pad before", e0 - elev(lr, br)))
	-- a ship 60 m from where the pad goes (on the levelling's blend)
	local ls, bs = B.offset(lng, lat, 60, 0)
	B.land_at(v, ls, bs)
	-- (the ship's height above the ground under it: its distance from the
	-- centre less the radius and the ground's elevation there - not
	-- get_altitude, which a landed ship reports from where it landed)
	local function above()
		local d = vec.length(vec.sub(v:get_globalpos(), oapi.get_globalpos(hM)))
		return d - oapi.get_size(hM) - elev(ls, bs)
	end
	local alt0 = above()
	local es0 = elev(ls, bs)
	-- the base and its pad
	oapi.base_create(hM, "Level Base", lng, lat)
	oapi.base_add_pad(hM, "Level Base", "large", 0, 0, 0)
	B.settle()
	proc.wait_frames(5)
	local ec, er = elev(lng, lat), elev(lr, br)
	T.check("Levelled", math.abs(ec - er) < 0.05, string.format("centre %.3f, half its reach out %.3f", ec, er))
	T.check("FarSame", math.abs(elev(lf, bf) - ef0) < 0.01, string.format("5 km away %.3f (was %.3f)", elev(lf, bf), ef0))
	T.check("GroundMoved", math.abs(elev(ls, bs) - es0) > 0.05, string.format("the ground under the ship moved %.2f m", elev(ls, bs) - es0))
	proc.wait_frames(10)
	local alt1 = above()
	T.check("ShipSetDown", v:get_flightstatus() % 2 == 1 and math.abs(alt1 - alt0) < 0.05,
		string.format("landed, %.3f m above the ground under it (was %.3f)", alt1, alt0))
	-- deleted: the data's ground (the ship moved off first: it is not on the pad)
	oapi.base_delete(hM, "Level Base")
	B.settle()
	proc.wait_frames(5)
	T.check("Restored", math.abs(elev(lng, lat) - e0) < 0.05, string.format("%.3f (was %.3f)", elev(lng, lat), e0))
end)
