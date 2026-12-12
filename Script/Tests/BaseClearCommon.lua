-- [basebuilder] Shared helpers of the ground clearing tests (Src/Orbiter/GroundClearing.h):
-- a site among Houston's houses and trees, a piece's footprint, what lies inside it.
local M = {}
M.MARGIN = 10.0 -- (GroundClearing CLEAR_MARGIN [m])
function M.earth() return oapi.get_objhandle("Earth") end
-- base frame (x south, z east [m]) of a point about a base at (blng, blat)
function M.xz(R, blng, blat, lng, lat) return -(lat - blat) * R, (lng - blng) * R * math.cos(blat) end
-- a site: the building nearest a point dist [m] (default 1.2 km) north of (lng, lat) (away from the ship's own clearing)
function M.site(h, lng, lat, dist)
	local R = oapi.get_size(h)
	local clat = lat + (dist or 1200) / R
	local best, bd
	for _, b in ipairs(oapi.city_buildings(h, lng, clat, 400)) do
		if b.width <= 30 and b.depth <= 30 and (not bd or b.dist < bd) then best, bd = b, b.dist end
	end
	if not best then return nil end
	return best.lng, best.lat
end
-- the office's footprint placed at (x, z), turned rotDeg (as basekit::Footprints)
function M.office_rect(x, z, rotDeg)
	local box
	for _, p in ipairs(oapi.basekit_pieces()) do if p.mesh == "office" then box = p.box end end
	local cx, cz = 0.5 * (box.lo.x + box.hi.x), 0.5 * (box.lo.z + box.hi.z)
	local a = math.rad(rotDeg)
	return { x = x + math.cos(a) * cx - math.sin(a) * cz, z = z + math.sin(a) * cx + math.cos(a) * cz,
		hx = 0.5 * (box.hi.x - box.lo.x), hz = 0.5 * (box.hi.z - box.lo.z), rot = rotDeg }
end
function M.dist(r, x, z)
	local a = math.rad(r.rot)
	local dx, dz = x - r.x, z - r.z
	local lx, lz = math.cos(a) * dx + math.sin(a) * dz, -math.sin(a) * dx + math.cos(a) * dz
	local ex, ez = math.max(0, math.abs(lx) - r.hx), math.max(0, math.abs(lz) - r.hz)
	return math.sqrt(ex * ex + ez * ez)
end
-- buildings (any part of them) and scatter objects within the margin of a footprint
function M.inside(h, blng, blat, r)
	local R = oapi.get_size(h)
	local nb, ns = 0, 0
	for _, b in ipairs(oapi.city_buildings(h, blng, blat, 150)) do
		local x, z = M.xz(R, blng, blat, b.lng, b.lat)
		if M.dist(r, x, z) < M.MARGIN + 0.5 * math.sqrt(b.width ^ 2 + b.depth ^ 2) then nb = nb + 1 end
	end
	for _, o in ipairs(oapi.scatter_objects(h, blng, blat, 150)) do
		local x, z = M.xz(R, blng, blat, o.lng, o.lat)
		if M.dist(r, x, z) < M.MARGIN then ns = ns + 1 end
	end
	return nb, ns
end
-- what lies within dmin..dmax [m] of a point: "lng lat" keys of buildings (and scatter objects)
function M.ring(h, lng, lat, dmin, dmax, scatter)
	local out, n = {}, 0
	local list = scatter and oapi.scatter_objects(h, lng, lat, dmax) or oapi.city_buildings(h, lng, lat, dmax)
	for _, b in ipairs(list) do
		if b.dist >= dmin then out[string.format("%.7f %.7f", b.lng, b.lat)] = true; n = n + 1 end
	end
	return out, n
end
-- the looks (seed) of the buildings within dmin..dmax [m] of a point, by "lng lat"
function M.looks(h, lng, lat, dmin, dmax)
	local out = {}
	for _, b in ipairs(oapi.city_buildings(h, lng, lat, dmax)) do
		if b.dist >= dmin then out[string.format("%.7f %.7f", b.lng, b.lat)] = b.seed end
	end
	return out
end
function M.same(a, b)
	for k in pairs(a) do if not b[k] then return false end end
	for k in pairs(b) do if not a[k] then return false end end
	return true
end
return M
