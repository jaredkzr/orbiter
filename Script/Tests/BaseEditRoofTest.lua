-- [basebuilder] An edited base's collision hulls (Base::CollisionHulls): a
-- kit office (flat roof 14 m up) and a control building on a new base; a
-- ship let fall from 30 m above the office's roof rests on it. The office
-- moved (a new place each run): one part decomposed, the other's hulls kept
-- (cached); the ship, now over open ground, comes down onto the ground.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditRoofTest")

T.run(function()
	proc.wait_frames(2)
	local hM = B.moon()
	local v = vessel.get_focusinterface()
	local function wait_hulls(name)
		local n = 0
		while n < 600 do
			local ready, parts, made = oapi.base_hulls_ready(B.base(name))
			if ready then return ready, parts, made end
			proc.wait_frames(1); n = n + 1
		end
		return false
	end
	local function wait_sim(dt) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < dt do proc.wait_frames(1) end end
	-- the base (the ship away from it), then the ship set where the office stands
	oapi.base_create(hM, "Roof Base", B.SITE_LNG, B.SITE_LAT)
	oapi.base_add_mesh(hM, "Roof Base", "BaseKit\\office", 0, 0, 0)
	oapi.base_add_mesh(hM, "Roof Base", "BaseKit\\control", 0, 120, 0)
	B.settle()
	local ready, parts = wait_hulls("Roof Base")
	T.check("Ready", ready and parts == 2, "hulls of 2 parts (" .. tostring(parts) .. ")")
	B.land_at(v, B.SITE_LNG, B.SITE_LAT)
	-- let fall from 30 m above the roof
	local up = vec.unit(vec.sub(v:get_globalpos(), oapi.get_globalpos(hM)))
	local st = v:get_status(2)
	st.status = 0
	st.rpos = vec.add(st.rpos, vec.mul(up, 14 + 30 - v:get_altitude(1)))
	st.vrot = {x = 0, y = 0, z = 0}
	v:defset_status(st)
	wait_sim(20)
	local alt = v:get_altitude(1)
	local vs = vec.dotp(vec.sub(v:get_status(2).rvel, st.rvel), up)
	T.check("OnRoof", alt > 12 and alt < 22 and math.abs(vs) < 0.3, string.format("%.1f m above the ground, sinking %.2f m/s", alt, vs))
	-- an edit elsewhere (a pad): the ship stays on the roof (set down again on the ground it is on, not the terrain)
	oapi.base_add_pad(hM, "Roof Base", "small", 0, -300, 0)
	B.settle()
	wait_sim(5)
	local altk = v:get_altitude(1)
	T.check("RoofKept", altk > 12 and altk < 22, string.format("%.1f m above the ground after an edit elsewhere", altk))
	-- the office moved (a new place each run: its part decomposed, the control building's kept)
	local dx = 200 + (os.time() % 100003) * 0.001 -- (a new place each second: not in the hull cache from an earlier run)
	local ok = oapi.base_move_object(hM, "Roof Base", 0, dx, 0, 0)
	B.settle()
	local r2, p2, made = wait_hulls("Roof Base")
	T.check("PerPart", ok and r2 and p2 == 2 and made == 1, string.format("%s parts, %s decomposed", tostring(p2), tostring(made)))
	wait_sim(20)
	alt = v:get_altitude(1)
	T.check("OnGround", alt < 5, string.format("%.1f m above the ground", alt))
end)
