-- [basebuilder] The base-kit piece catalogue (Src/Orbiter/BaseKit.h,
-- Config/BaseKit/Catalogue.cfg): its pieces as scripts (and the builder)
-- see them, and the body versions of the habs, ISRU plants and pad berms.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseKitTest")

T.run(function()
	proc.wait_frames(2)
	local pieces = oapi.basekit_pieces()
	local office
	for _, p in ipairs(pieces) do if p.mesh == "office" then office = p end end
	T.check("Pieces", #pieces >= 40 and office ~= nil and office.category == "earth" and office.box ~= nil
		and office.box.hi.x > office.box.lo.x and office.lights > 0 and office.name == "Office",
		#pieces .. " pieces; office: " .. (office and (office.category .. ", " .. office.lights .. " lights") or "none"))
	local hMoon, hMars = oapi.get_objhandle("Moon"), oapi.get_objhandle("Mars")
	local m = oapi.basekit_resolve(hMoon, "hab")
	T.check("ResolveMoon", m == "space_hab_moon", tostring(m))
	m = oapi.basekit_resolve(hMars, "isru")
	T.check("ResolveMars", m == "space_isru_mars", tostring(m))
	m = oapi.basekit_resolve(hMoon, "nosuch")
	T.check("ResolveNone", m == nil, tostring(m))
end)
