-- [basebuilder] Kit lights follow the pieces (basekit::SetKitLights): a kit
-- piece added to a base brings its lamps, they move and turn with it and go
-- when it is removed; a stock base's floodlights stay when one of its kit
-- pieces is moved.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditLightsTest")

local function lights(t, kind)
	local out = {}
	for l in (t or ""):gmatch("[^\n]+") do
		local k, x, y, z = l:match("^(%u+) (%S+) (%S+) (%S+)")
		if k == kind then out[#out + 1] = { x = tonumber(x), y = tonumber(y), z = tonumber(z), line = l } end
	end
	return out
end

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local nOffice
	for _, p in ipairs(oapi.basekit_pieces()) do if p.mesh == "office" then nOffice = p.lights end end

	oapi.base_create(hM, "Lamp Base", B.SITE_LNG, B.SITE_LAT)
	local ok, err = oapi.base_add_mesh(hM, "Lamp Base", "BaseKit\\office", 100, 50, 0)
	B.settle()
	local L = lights(oapi.base_vklights(B.base("Lamp Base")), "LIGHT")
	T.check("Added", ok and #L == nOffice and nOffice > 0, #L .. " LIGHT lines, the office has " .. tostring(nOffice) .. " (" .. tostring(err) .. ")")
	local lx, ly, lz = L[1].x - 100, L[1].y, L[1].z - 50

	oapi.base_move_object(hM, "Lamp Base", 0, -40, 10, math.rad(90))
	B.settle()
	L = lights(oapi.base_vklights(B.base("Lamp Base")), "LIGHT")
	local ex, ez = -40 - lz, 10 + lx -- (turned 90 degrees: X = -z, Z = x)
	T.check("Moved", #L == nOffice and math.abs(L[1].x - ex) < 0.011 and math.abs(L[1].z - ez) < 0.011 and math.abs(L[1].y - ly) < 0.011,
		string.format("first lamp at %.2f %.2f, expected %.2f %.2f", L[1] and L[1].x or 0, L[1] and L[1].z or 0, ex, ez))

	oapi.base_remove_object(hM, "Lamp Base", 0)
	B.settle()
	L = lights(oapi.base_vklights(B.base("Lamp Base")), "LIGHT")
	T.check("Removed", #L == 0, #L .. " LIGHT lines left")

	-- a stock base: one of Brighton Beach's habitats moved 20 m
	local f = io.open("Config/VK/Bases/Brighton_Beach.cfg", "r")
	local file = f and f:read("*a") or ""
	if f then f:close() end
	local idx
	for i, o in ipairs(oapi.base_objects(hM, "Brighton Beach")) do
		if o.kind == "MESH" and math.abs(o.x + 300) < 0.5 and math.abs(o.z + 400) < 0.5 then idx = i - 1 end
	end
	ok, err = oapi.base_move_object(hM, "Brighton Beach", idx or -1, -300, -380, math.rad(90))
	B.settle()
	local after = oapi.base_vklights(B.base("Brighton Beach")) or ""
	local f0, f1 = lights(file, "FLOODLIGHTH"), lights(after, "FLOODLIGHTH")
	local same = #f0 == #f1 and #f0 > 0
	for i = 1, math.min(#f0, #f1) do same = same and f0[i].line == f1[i].line end
	T.check("StockKept", ok and same and #lights(after, "LIGHT") == #lights(file, "LIGHT") and after ~= file,
		string.format("%d floodlights kept (%d), %d kit lamps (%d), moved: %s", #f1, #f0, #lights(after, "LIGHT"), #lights(file, "LIGHT"), tostring(err)))
end)
