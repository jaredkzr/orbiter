-- [basebuilder] M7: floating bases made and edited at run time over Venus and
-- over a gas giant (Jupiter): an aerostat's deck is the ground for ships over
-- it, and only there (Scenarios/Tests/FloatingBaseTest.scn).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local F = dofile("Script/Tests/FloatingCommon.lua")
local T = B.new("FloatingBaseTest")

T.run(function()
	proc.wait_frames(10)
	local V, J = oapi.get_objhandle("Venus"), oapi.get_objhandle("Jupiter")
	local lng, lat = math.rad(30), math.rad(10)

	-- a floating base at 52 km: one aerostat, its deck about the origin
	local ok, err = oapi.base_create(V, "Cloud Test", lng, lat, 52000)
	T.check("create_venus", ok, err)
	B.settle()
	local hb = oapi.get_basebyname(V, "Cloud Test")
	local e0 = oapi.surface_elevation(V, lng, lat)
	local l2, t2 = F.offset(V, lng, lat, 0, 200)
	local e2 = oapi.surface_elevation(V, l2, t2)
	T.check("deck_venus", hb ~= nil and math.abs(e0 - 52000) < 0.5 and e2 < 20000, string.format("deck %.1f m, 200 m out %.1f m", e0, e2))

	-- a pad on the deck; a ship launched there, dropped 0.3 m over it: it stands on the deck
	local ip, perr = oapi.base_add_pad(V, "Cloud Test", "small", 40, 0, 0)
	T.check("pad_on_deck", ip ~= nil and ip >= 0, tostring(perr))
	B.settle()
	local h, lerr = oapi.launch_pad(V, "Cloud Test", 1, "DeltaGlider", "FV-1")
	T.check("launch_venus", h ~= nil, tostring(lerr))
	if h then
		local v = vessel.get_interface(h)
		F.lift(v, V, 0.3)
		F.wait_s(10) -- (the wind 52 km up rolls it a few metres first: still from ~5 s)
		local a1 = F.meanalt(v, V)
		F.wait_s(1)
		local a2 = F.meanalt(v, V)
		T.check("rest_venus", math.abs(a2 - a1) < 0.05 and a2 > 52000 and a2 < 52005,
			string.format("%.2f m then %.2f m over the mean radius (deck 52000)", a1, a2))
	end

	-- a pad off the deck: refused
	local ix, xerr = oapi.base_add_pad(V, "Cloud Test", "small", 200, 0, 0)
	T.check("pad_off_deck", (ix == nil or ix < 0) and xerr ~= nil and xerr:find("off") ~= nil, tostring(xerr))

	-- a second aerostat: a second deck
	local ia, aerr = oapi.base_add_mesh(V, "Cloud Test", "BaseKit\\space_aerostat", 400, 0, 0)
	B.settle()
	local l4, t4 = F.offset(V, lng, lat, 400, 0)
	local e4 = oapi.surface_elevation(V, l4, t4)
	T.check("second_aerostat", ia ~= nil and ia >= 0 and math.abs(e4 - 52000) < 0.5, string.format("%s: %.1f m at 400 m south", tostring(aerr), e4))

	-- the first aerostat (the pad on its deck) may not go; nor a base's last one
	local okr, rerr = oapi.base_remove_object(V, "Cloud Test", 0)
	T.check("remove_refused", not okr and rerr ~= nil and rerr:find("off a deck") ~= nil, tostring(rerr))
	oapi.base_create(V, "Lone Cloud", lng + 0.01, lat, 50000)
	B.settle()
	local okl, lerr2 = oapi.base_remove_object(V, "Lone Cloud", 0)
	T.check("last_aerostat", not okl and lerr2 ~= nil and lerr2:find("keeps one aerostat") ~= nil, tostring(lerr2))

	-- Jupiter: no ground base; a floating one, a ship on its deck
	local okg, gerr = oapi.base_create(J, "Jove Ground", 0.2, 0.1)
	T.check("jupiter_ground_refused", not okg and gerr ~= nil and gerr:find("floating") ~= nil, tostring(gerr))
	ok, err = oapi.base_create(J, "Jove Deck", 0.2, 0.1, 1000)
	T.check("create_jupiter", ok, tostring(err))
	B.settle()
	local ej = oapi.surface_elevation(J, 0.2, 0.1)
	local lj, tj = F.offset(J, 0.2, 0.1, 300, 0)
	local ejo = oapi.surface_elevation(J, lj, tj)
	T.check("deck_jupiter", math.abs(ej - 1000) < 0.5 and math.abs(ejo) < 0.5, string.format("deck %.1f m, 300 m out %.1f m", ej, ejo))
	oapi.base_add_pad(J, "Jove Deck", "small", 40, 0, 0)
	B.settle()
	local hj, jerr = oapi.launch_pad(J, "Jove Deck", 1, "DeltaGlider", "FJ-1")
	T.check("launch_jupiter", hj ~= nil, tostring(jerr))
	if hj then
		local v = vessel.get_interface(hj)
		F.lift(v, J, 0.3)
		if v:get_damagemodel() ~= 0 then
			-- (with damage on a delta-glider breaks up under Jupiter's 2.5 g; its
			-- wreck lies on the deck until the wind slides it over the rim)
			F.wait_s(3.5)
			local a = F.meanalt(v, J)
			T.check("rest_jupiter", a > 1000 and a < 1005, string.format("the ship or its wreck %.2f m over the mean radius (deck 1000)", a))
		else
			F.wait_s(10) -- (the wind lifts it off for a few seconds first: still from ~8 s)
			local a1 = F.meanalt(v, J)
			F.wait_s(1)
			local a2 = F.meanalt(v, J)
			T.check("rest_jupiter", math.abs(a2 - a1) < 0.05 and a2 > 1000 and a2 < 1005,
				string.format("%.2f m then %.2f m over the mean radius (deck 1000)", a1, a2))
		end
		-- 300 m off the deck: nothing to stand on (with damage on: a wreck, not moved by its status)
		if v:get_damagemodel() ~= 0 then T.check("off_deck_jupiter", true, "(damage on: a wreck; the run without damage checks it)") return end
		F.lift(v, J, 2, 300, 0)
		local b1 = F.meanalt(v, J)
		F.wait_s(1)
		local b2 = F.meanalt(v, J)
		T.check("off_deck_jupiter", b1 - b2 > 5, string.format("%.1f m then %.1f m: falling", b1, b2))
	end
end)
