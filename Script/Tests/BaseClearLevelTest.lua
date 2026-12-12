-- [basebuilder] Scatter stays on the ground a base levels (Planet::BaseGround):
-- a base made on the Moon re-fades the terrain's detail about it, and a large
-- pad added to it levels the ground out past its pad; the rocks already made
-- there are made again, standing on the new ground (their height above it as
-- before), not left floating or buried.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseClearLevelTest")

local function rocks(h, lng, lat, r)
	local out, n = {}, 0
	for _, o in ipairs(oapi.scatter_objects(h, lng, lat, r)) do
		out[string.format("%.7f %.7f", o.lng, o.lat)] = { off = o.elev - oapi.surface_elevation(h, o.lng, o.lat), lng = o.lng, lat = o.lat, dist = o.dist }
		n = n + 1
	end
	return out, n
end

local function compare(h, before, after, dmin)
	local stale, moved, n = 0, 0, 0
	for k, a in pairs(after) do
		local b = before[k]
		if b and a.dist >= dmin then
			n = n + 1
			if math.abs(a.off - b.off) > 0.05 then stale = stale + 1 end
		end
	end
	return stale, n
end

T.run(function()
	proc.wait_frames(2)
	local h = B.moon()
	local R = oapi.get_size(h)
	local lng, lat = B.SITE_LNG, B.SITE_LAT
	local e0 = {}
	for i = 0, 7 do -- (the ground about the site: does the base change it?)
		local a = i * math.pi / 4
		e0[i] = oapi.surface_elevation(h, lng + 90 * math.sin(a) / (R * math.cos(lat)), lat + 90 * math.cos(a) / R)
	end
	local r0, n0 = rocks(h, lng, lat, 250)
	T.check("Rocks", n0 > 50, n0 .. " scatter objects within 250 m of the site")

	oapi.base_create(h, "Level Base", lng, lat)
	B.settle()
	local r1 = rocks(h, lng, lat, 250)
	local s1, n1 = compare(h, r0, r1, 0)
	T.check("CreatedHeights", n1 > 50 and s1 == 0, string.format("%d of %d objects off the ground after the base was made", s1, n1))

	oapi.base_add_pad(h, "Level Base", "large", 0, 0, 0)
	B.settle()
	local de = 0
	for i = 0, 7 do
		local a = i * math.pi / 4
		de = math.max(de, math.abs(oapi.surface_elevation(h, lng + 90 * math.sin(a) / (R * math.cos(lat)), lat + 90 * math.cos(a) / R) - e0[i]))
	end
	local r2 = rocks(h, lng, lat, 250)
	local s2, n2 = compare(h, r1, r2, 40)
	T.check("LevelledHeights", de > 0.05 and n2 > 20 and s2 == 0,
		string.format("%d of %d objects 40-250 m away off the ground after the pad (the ground 90 m out moved %.2f m)", s2, n2, de))
end)
