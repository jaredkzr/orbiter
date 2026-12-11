-- [basebuilder] Touching down on a base made in play (BaseEdit.h): a ship let
-- down onto a large pad of a base made while it fell holds that pad (the
-- ships learn of the new base at once); let down 40 m from the pad's centre
-- (a large pad reaches further than the old 30 m), it holds it too.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditTouchdownTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local function wait_sim(dt) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < dt do proc.wait_frames(1) end end
	-- set down at a place, lifted 3 m and let go
	local function drop_at(lng, lat, h, during)
		B.land_at(v, lng, lat)
		local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(hM)))
		local st = v:get_status(2)
		st.status = 0
		st.rpos = vec.add(st.rpos, vec.mul(up, h))
		st.vrot = {x = 0, y = 0, z = 0}
		v:defset_status(st)
		proc.wait_frames(2)
		if during then during() end
		-- (until it has come to rest and is landed: the touchdown is reported then)
		local t0 = oapi.get_simtime()
		while oapi.get_simtime() - t0 < 40 and v:get_flightstatus() % 2 == 0 do proc.wait_frames(1) end
		wait_sim(1)
	end
	-- (the base made while the ship falls: it knew no base when let go)
	drop_at(B.SITE_LNG, B.SITE_LAT, 15, function()
		oapi.base_create(hM, "Touch Base", B.SITE_LNG, B.SITE_LAT)
		oapi.base_add_pad(hM, "Touch Base", "large", 0, 0, 0)
		B.settle()
	end)
	local hb = B.base("Touch Base")
	-- (the pad held: it cannot be removed - a refused edit queues nothing. A
	-- touchdown does not set the ship's own pad number: stock behaviour)
	local function held()
		local ok, err = oapi.base_remove_object(hM, "Touch Base", 0)
		return not ok and err ~= nil and err:find("pad 1") ~= nil, tostring(err)
	end
	local h1, e1 = held()
	T.check("NewPadHeld", v:get_flightstatus() % 2 == 1 and h1, "landed, pad 1 of the new base held: " .. e1)
	local l40, b40 = B.offset(B.SITE_LNG, B.SITE_LAT, 0, 40)
	drop_at(l40, b40, 3)
	local h2, e2 = held()
	T.check("LargePadHeld", v:get_flightstatus() % 2 == 1 and h2, "40 m from the centre, pad 1 held: " .. e2)
	local ok, err = oapi.base_delete(hM, "Touch Base")
	T.check("Protected", not ok and err and err:find("pad 1") ~= nil, "the base with the ship on its pad not deleted: " .. tostring(err))
end)
