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
	local damage = h and vessel.get_interface(h):get_damagemodel() ~= 0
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

	-- a ship on the second (bare) deck: its aerostat may not go from under it
	if h then
		local v = vessel.get_interface(h)
		F.wait_s(1) -- (the frame of an edit: a landed ship near it is put down again a frame late)
		F.lift(v, V, 0.3, 360, 0)
		F.wait_s(10)
		local a = F.meanalt(v, V)
		T.check("on_second_deck", a > 52000 and a < 52005, string.format("FV-1 %.2f m", a))
		local okb, berr = oapi.base_remove_object(V, "Cloud Test", ia or 2)
		B.settle()
		F.wait_s(1)
		T.check("bare_deck_refused", not okb and berr ~= nil and berr:find("a ship is on") ~= nil and F.meanalt(v, V) > 52000,
			string.format("%s; FV-1 %.1f m", tostring(berr), F.meanalt(v, V)))
	end

	-- a ship landed on a deck set landed by its status (no base) on a deck at
	-- another height (Aphrodite's, by F1, 3 km higher): on that deck, the top one there
	if h then
		local v = vessel.get_interface(h)
		local nb = v:get_status(2).base -- (Cloud Test, which it was launched at: 30 km away, not its level)
		local pf = oapi.global_to_equ(V, vessel.get_interface("F1"):get_globalpos())
		local lt, tt
		for _, o in ipairs({ { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 } }) do
			local a, b = F.offset(V, pf.lng, pf.lat, o[1], o[2])
			if not lt and math.abs(oapi.surface_elevation(V, a, b) - 55000) < 1 then lt, tt = a, b end
		end
		if lt then
			F.set_landed(v, V, lt, tt)
			local a = F.meanalt(v, V)
			T.check("moved_up_deck", a > 55000 and a < 55010, string.format("FV-1 %.1f m (deck 55000)", a))
		else
			T.check("moved_up_deck", false, "no site by F1")
		end
	end

	-- long steps (time acceleration: 0.2 s, ~200 m a step) onto the first deck:
	-- caught, not fallen through (damage on: a wreck; the run without damage checks it)
	local h2 = oapi.launch_pad(V, "Cloud Test", 1, "DeltaGlider", "FV-2")
	if h2 and not damage then
		local v = vessel.get_interface(h2)
		F.lift(v, V, 800, 0, 0, 1500)
		oapi.set_tacc(100) -- (10x here: 0.2 s steps)
		local amin = 1e9
		for i = 1, 8 do proc.wait_frames(1); amin = math.min(amin, F.meanalt(v, V)) end -- (the fall and its impact; it bounces off after)
		oapi.set_tacc(1)
		T.check("long_step_deck", amin > 51999, string.format("FV-2 down to %.1f m (deck 52000)", amin))
	end

	-- a ground base under the floating one: on the ground, not on the deck
	oapi.base_create(V, "Ground Under", lng, lat)
	B.settle()
	oapi.base_add_pad(V, "Ground Under", "small", 0, 0, 0)
	B.settle()
	local hg, gerr = oapi.launch_pad(V, "Ground Under", 1, "DeltaGlider", "FG-1")
	if hg then F.wait_s(1) end
	local ag = hg and F.meanalt(vessel.get_interface(hg), V) or -1
	T.check("ground_under", hg ~= nil and ag < 20000, string.format("%s: FG-1 %.1f m", tostring(gerr), ag))
	local hg2, gerr2 = oapi.launch_pad(V, "Ground Under", 1, "DeltaGlider", "FG-2")
	T.check("ground_pad_taken", hg2 == nil and gerr2 ~= nil, tostring(gerr2))

	-- a ship on the ground pad set landed by its status at the floating base: on its deck
	if hg then
		local v = vessel.get_interface(hg)
		local lf, tf = F.offset(V, lng, lat, 430, 0)
		F.set_landed(v, V, lf, tf, oapi.get_basebyname(V, "Cloud Test"))
		local a = F.meanalt(v, V)
		T.check("moved_to_deck", a > 52000 and a < 52010, string.format("FG-1 %.1f m (deck 52000)", a))
	end

	-- the first aerostat (the pad on its deck) may not go; nor a base's last one
	local okr, rerr = oapi.base_remove_object(V, "Cloud Test", 0)
	T.check("remove_refused", not okr and rerr ~= nil and rerr:find("off the deck") ~= nil, tostring(rerr))
	oapi.base_create(V, "Lone Cloud", lng + 0.01, lat, 50000)
	B.settle()
	local okl, lerr2 = oapi.base_remove_object(V, "Lone Cloud", 0)
	T.check("last_aerostat", not okl and lerr2 ~= nil and lerr2:find("needs one aerostat") ~= nil, tostring(lerr2))

	-- a deck made 10 km over F1 (on Aphrodite's deck, 55 km up): F1 stays where
	-- it is (a deck is ground for what is on or over it), the new pad is free
	local f1 = vessel.get_interface("F1")
	local h0 = F.meanalt(f1, V)
	local pf = oapi.global_to_equ(V, f1:get_globalpos())
	oapi.base_create(V, "Over Deck", pf.lng, pf.lat, 65000)
	B.settle()
	oapi.base_add_pad(V, "Over Deck", "small", 0, 0, 0)
	B.settle()
	F.wait_s(1)
	local h1 = F.meanalt(f1, V)
	T.check("under_deck_kept", math.abs(h1 - h0) < 1, string.format("F1 %.1f m, was %.1f m", h1, h0))
	local hu, uerr = oapi.launch_pad(V, "Over Deck", 1, "DeltaGlider", "FU-1")
	T.check("other_level", hu ~= nil, tostring(uerr))
	if hu then
		F.wait_s(1)
		local hu1 = F.meanalt(vessel.get_interface(hu), V)
		T.check("over_deck_launch", hu1 > 65000 and hu1 < 65010, string.format("FU-1 %.1f m", hu1))
	end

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
		-- on through the 1-bar level (the mean radius): no ground there
		F.wait_s(15)
		local b3 = F.meanalt(v, J)
		T.check("through_1bar", b3 < -100 and v:get_flightstatus() == 0 and not v:get_groundcontact(),
			string.format("%.1f m, status %d, contact %s", b3, v:get_flightstatus(), tostring(v:get_groundcontact())))
		-- set 5 km under it: stays there
		F.lift(v, J, -5000 - b3)
		local b4 = F.meanalt(v, J)
		T.check("set_under_1bar", b4 < -4900, string.format("%.1f m", b4))
		-- a long step through it (100x): not stopped there
		F.lift(v, J, 1000 - b4, 0, 0, 300)
		F.warp(100, 8)
		local b5 = F.meanalt(v, J)
		T.check("long_step_1bar", b5 < -500 and v:get_flightstatus() == 0, string.format("%.1f m, status %d", b5, v:get_flightstatus()))
	end

	-- a ground camera 100 m over the ground off Jupiter's decks: 100 m over the mean radius
	oapi.set_cameramode({ mode = "ground", ref = "Jupiter", lng = 20, lat = 5, alt = 100, alt_above_ground = 1 })
	proc.wait_frames(3)
	local cp, jp = oapi.get_cameraglobalpos(), oapi.get_globalpos(J)
	local ch = math.sqrt((cp.x - jp.x)^2 + (cp.y - jp.y)^2 + (cp.z - jp.z)^2) - oapi.get_size(J)
	T.check("ground_camera_jupiter", math.abs(ch - 100) < 5, string.format("%.1f m", ch))
end)
