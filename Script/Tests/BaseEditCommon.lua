-- [basebuilder] Shared helpers of the live base edit tests (Src/Orbiter/BaseEdit.h).
local M = {}
M.SITE_LNG, M.SITE_LAT = math.rad(-33.35), math.rad(41.2) -- (the test base: 2.3 km north of Brighton Beach)
function M.new(test)
	local T = { failed = false }
	function T.log(s) oapi.write_log(test .. ": " .. s) end
	function T.check(name, cond, msg)
		if cond then T.log("PASS " .. name .. " " .. tostring(msg))
		else T.log("FAIL " .. name .. " " .. tostring(msg)); T.failed = true end
	end
	function T.run(main)
		local ok, err = xpcall(main, debug.traceback)
		if not ok then T.log("ERROR " .. tostring(err)); T.failed = true end
		oapi.exit(T.failed and 1 or 0)
	end
	return T
end
M.moon = function() return oapi.get_objhandle("Moon") end
M.base = function(name) return oapi.get_basebyname(M.moon(), name) end
-- frames until the queued edits are made
function M.settle() proc.wait_frames(1); local n = 0; while oapi.base_edit_pending() > 0 and n < 10 do proc.wait_frames(1); n = n + 1 end end
-- a vessel set down on a base's pad (as Script/Tests/BasePadsTest.lua)
function M.land_on_pad(v, hb, pad)
	local lng, lat = oapi.get_basepadequpos(hb, pad)
	local st = v:get_status(2)
	st.status = 1
	st.rbody = M.moon()
	st.base = hb
	st.port = pad
	st.surf_lng, st.surf_lat, st.surf_hdg = lng, lat, 0.0
	v:defset_status(st)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 2.0 do proc.wait_frames(1) end
end
-- a vessel set down on the ground at a place
function M.land_at(v, lng, lat)
	local st = v:get_status(2)
	st.status = 1
	st.rbody = M.moon()
	st.base = nil
	st.port = 0
	st.surf_lng, st.surf_lat, st.surf_hdg = lng, lat, 0.0
	v:defset_status(st)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 2.0 do proc.wait_frames(1) end
end
-- base frame offsets (x south, z east) [m] to lng, lat about a point
function M.offset(lng, lat, x, z)
	local R = oapi.get_size(M.moon())
	return lng + z / (R * math.cos(lat)), lat - x / R
end
return M
