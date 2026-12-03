-- Crossfeed across a dock (design 19, task 6.2; VesselStack.h): the crossfeed test orbiter (Tests/Stacks/
-- Crossfeed, named X) burns its docked tank's propellant ("tank": "et/lh2"), and its own tank ("feed")
-- once the tank is gone. One script for four scenarios (mode):
-- - burn (Scenario.CrossfeedTest): Space lights the engine; 20 s at full throttle on the tank's propellant
--   (its own tank untouched, the tank's down by the flow x 20 s); saved mid-burn (Tests/CrossfeedRoundtrip,
--   build tree); Space drops the tank; 5 s more on its own tank;
-- - delete (Scenario.CrossfeedDeleteTest): the tank vessel deleted mid-burn (oapi.del_vessel);
-- - impact (Scenario.CrossfeedImpactTest, damage on): a second tank rammed into the docked one's side in
--   orbit: the joint fails under the impact (StackBreak.h) and the stack comes apart there;
-- - load (Scenario.CrossfeedLoadTest): the scenario saved mid-burn, loaded: it burns on, on the tank;
-- - warp (Scenario.CrossfeedWarpTest): 240 s at 100x (2 s steps): the tank pays for every kilogram burnt.
-- After the tank is gone (deleted, broken off, dropped): from the next step the crossfeed is off
-- (channel crossfeed:main 0) and the engine burns the orbiter's own tank; nothing dangles.

local C = {}

local FLOW = 180000 / 4400   -- the engine's full flow [kg/s]

function C.run (mode)
	local tag = ({ burn = "CrossfeedTest", delete = "CrossfeedDeleteTest", impact = "CrossfeedImpactTest", load = "CrossfeedLoadTest", warp = "CrossfeedWarpTest" })[mode]
	local failed = false
	local function log (s) oapi.write_log(tag .. ": " .. s) end
	local function check (name, cond, msg)
		if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
	end
	local function V (n) local h = oapi.get_objhandle(n); return h and vessel.get_interface(h) or nil end
	local function ch (v, n) if not v then return nil end local ok, x = pcall(function () return v:get_channel(n) end); return ok and x or nil end
	local function own (X) return X:get_propellantmass(X:get_propellanthandle(0)) end
	local function etMass (E) return E:get_propellantmass(E:get_propellanthandle(0)) end
	local function burn (s, each)
		local t0 = oapi.get_simtime()
		while oapi.get_simtime() - t0 < s do
			proc.wait_frames(1)
			if each then each(oapi.get_simtime() - t0) end
		end
	end
	-- the tank gone: the next step burns the own tank, the crossfeed off; 3 s more on it
	local function onOwn (X, why)
		proc.wait_frames(2)
		X = V("X")
		check(why, X ~= nil, "the orbiter is there")
		if not X then return end
		check(why, ch(X, "crossfeed:main") == 0, "the crossfeed is off from the next step")
		log(string.format("the main throttle after: %.2f (set to 1: the pilot burns on)", X:get_thrustergrouplevel(THGROUP.MAIN)))
		X:set_thrustergrouplevel(THGROUP.MAIN, 1)
		proc.wait_frames(1)
		local th = X:get_thrusterhandle(0)
		log(string.format("main group: %d thrusters; thruster 0: level %.2f, max %.0f N, resource %s, own tank %s; flight status %d",
			X:get_groupthrustercount(THGROUP.MAIN), X:get_thrusterlevel(th), X:get_thrustermax0(th), tostring(X:get_thrusterresource(th)), tostring(X:get_propellanthandle(0)), X:get_flightstatus()))
		local o0, lvl = own(X), X:get_thrustergrouplevel(THGROUP.MAIN)
		burn(3)
		X = V("X")
		local used = o0 - own(X)
		check(why, X ~= nil and used > 0.8 * FLOW * lvl * 3 and used < 1.2 * FLOW * lvl * 3 + 1,
			string.format("the engine burns the orbiter's own tank: %.1f kg in 3 s at %.2f (%.1f expected)", used, lvl, FLOW * lvl * 3))
	end

	local function main ()
		proc.wait_frames(2)
		local X, E = V("X"), V("X-et")
		check("setup", X ~= nil and E ~= nil and ch(X, "dock:aft") == 1, "the orbiter and its tank X-et, docked")
		if mode == "load" then
			local e = dofile("Script/Tests/CrossfeedRoundtrip_expect.lua")
			-- (the propellant of the orbiter and its tank together, less what burnt since the save: none made or lost)
			log(string.format("loaded: own %.3f, feed %.3f, tank %.3f, mjd %.10f", own(X), X:get_totalpropellantmass() - own(X), etMass(E), oapi.get_simmjd()))
			local burnt = FLOW * (oapi.get_simmjd() - e.t) * 86400
			local now = X:get_totalpropellantmass() + etMass(E)
			check("loaded", math.abs(own(X) - e.own) < 0.01, string.format("own %.2f kg (saved %.2f)", own(X), e.own))
			check("loaded", math.abs((e.total - now) - burnt) < 1.0, string.format("orbiter and tank together %.2f kg (saved %.2f, %.2f burnt since)", now, e.total, burnt))
			check("loaded", ch(X, "crossfeed:main") == 1 and X:get_thrustergrouplevel(THGROUP.MAIN) > 0.99, "burning on the tank's propellant")
			local o0, et0 = own(X), etMass(E)
			burn(5)
			check("burn on", math.abs(own(X) - o0) < 0.01, string.format("its own tank untouched (%.2f kg)", own(X) - o0))
			check("burn on", math.abs((et0 - etMass(E)) - FLOW * 5) < 0.02 * FLOW * 5, string.format("the tank's propellant burnt: %.1f kg in 5 s (%.1f expected)", et0 - etMass(E), FLOW * 5))
			return
		end
		local o0, et0 = own(X), etMass(E)
		check("setup", ch(X, "crossfeed:main") == 1, "the crossfeed on while the tank is docked")
		oapi.simulatebufferedkey(OAPI_KEY.SPACE) -- (Ignite: the step lights the ship's engine)
		proc.wait_frames(2)
		X:set_thrustergrouplevel(THGROUP.MAIN, 1)
		if mode == "burn" then
			local saved = false
			burn(20, function (t)
				if not saved and t >= 10 then
					local e = io.open("Script/Tests/CrossfeedRoundtrip_expect.lua", "w")
					e:write(string.format("return { own = %.6f, et = %.6f, total = %.6f, t = %.12f }\n", own(X), etMass(E), X:get_totalpropellantmass() + etMass(E), oapi.get_simmjd()))
					log(string.format("saving: own %.3f, feed %.3f, tank %.3f, mjd %.10f", own(X), X:get_totalpropellantmass() - own(X), etMass(E), oapi.get_simmjd()))
					e:close()
					check("save", oapi.savescenario("Tests/CrossfeedRoundtrip", "Saved by CrossfeedTest"), "scenario saved mid-burn")
					local fn = "Scenarios/Tests/CrossfeedRoundtrip.scn"
					local fi = io.open(fn); local s = fi:read("*a"); fi:close()
					local n
					s, n = s:gsub("Script Tests/CrossfeedTest", "Script Tests/CrossfeedLoadTest")
					local fo = io.open(fn, "w"); fo:write(s); fo:close()
					check("save", n == 1 and s:find("STACK_FEED main ") ~= nil, "STACK_FEED main <kg> saved")
					saved = true
				end
			end)
			check("crossfeed", math.abs(own(X) - o0) < 0.01, string.format("20 s on the tank: the orbiter's own tank untouched (%.2f kg)", own(X) - o0))
			local used = et0 - etMass(E)
			check("crossfeed", math.abs(used - FLOW * 20) < 0.02 * FLOW * 20, string.format("the tank's propellant burnt: %.1f kg (%.1f expected)", used, FLOW * 20))
			check("crossfeed", ch(X, "crossfeed:main") == 1, "the crossfeed on")
			oapi.simulatebufferedkey(OAPI_KEY.SPACE) -- (Drop the tank)
			proc.wait_frames(1)
			check("separate", ch(X, "dock:aft") == 0, "the tank dropped")
			-- 5 s on its own tank
			proc.wait_frames(1)
			check("separate", ch(X, "crossfeed:main") == 0, "the crossfeed off")
			local o1 = own(X)
			burn(5)
			check("separate", o1 - own(X) > 0.9 * FLOW * 5 and o1 - own(X) < 1.1 * FLOW * 5, string.format("5 s on its own tank: %.1f kg (%.1f expected)", o1 - own(X), FLOW * 5))
		elseif mode == "warp" then
			-- 100x: 2 s steps (--fixedstep 0.02), each longer than the feed tank's 1 s of flow
			oapi.set_tacc(100)
			-- (the feed tank: the orbiter's propellant but its own tank; what the tank lost is burnt or in it)
			local function feed () return X:get_totalpropellantmass() - own(X) end
			-- (240 s: the script samples a step either side, one 2 s step under 1 % of it)
			local t0, e0, f0 = oapi.get_simtime(), etMass(E), feed()
			burn(240)
			local T = oapi.get_simtime() - t0
			local e1, f1 = etMass(E), feed()
			oapi.set_tacc(1)
			check("warp", math.abs(own(X) - o0) < 0.01, string.format("%.0f s at 100x: the orbiter's own tank untouched (%.2f kg)", T, own(X) - o0))
			local used = (e0 + f0) - (e1 + f1)
			check("warp", math.abs(used - FLOW * T) < 0.02 * FLOW * T, string.format("burnt from the tank: %.1f kg (its drop %.1f, the feed tank %.1f -> %.1f kg; flow x %.0f s: %.1f)", used, e0 - e1, f0, f1, T, FLOW * T))
		elseif mode == "delete" then
			burn(10)
			check("crossfeed", math.abs(own(X) - o0) < 0.01 and ch(X, "crossfeed:main") == 1, "10 s on the tank's propellant")
			check("delete", oapi.del_vessel(oapi.get_objhandle("X-et")) ~= false, "the tank vessel deleted mid-burn")
			onOwn(X, "deleted")
		elseif mode == "impact" then
			check("damage", X:get_damagemodel() ~= 0, "the damage model is on")
			burn(5)
			check("crossfeed", math.abs(own(X) - o0) < 0.01 and ch(X, "crossfeed:main") == 1, "5 s on the tank's propellant")
			X:set_thrustergrouplevel(THGROUP.MAIN, 0.02) -- (burning on, gently)
			-- a second tank (RAM) rammed into the side of the docked one at 13 m/s: the joint fails (1.7x its strength), the orbiter holds (slower: the joint holds; faster: the orbiter breaks up too): the impact loads the joint
			-- beyond its strength (StackBreak.h) and the stack comes apart there
			local st = E:get_status(1)
			local o = vec.sub(E:local2global({ x = 25, y = 0, z = 0 }), E:get_globalpos())
			st.rpos = vec.add(st.rpos, o)
			st.rvel = vec.sub(st.rvel, vec.mul(vec.unit(o), tonumber(os.getenv("XF_RAM") or "13")))
			check("impact", oapi.create_vessel("RAM", "Crossfeed/ET", st) ~= nil, "the ram made, 25 m off the tank's side, closing at 13 m/s")
			local tb = nil
			local nextLog = 0
			burn(10, function (t)
				local x = V("X")
				if not tb and ch(x, "dock:aft") == 0 then tb = t end
				if x and t >= nextLog then
					local lost = 0
					for i = 0, x:get_partcount() - 1 do if x:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
					log(string.format("t %.2f: docked %s, parts lost %d, crossfeed %s, own %.2f kg", t, tostring(ch(x, "dock:aft")), lost, tostring(ch(x, "crossfeed:main")), own(x)))
					nextLog = t + (t < 2 and 0.1 or 1)
				end
			end)
			check("impact", tb ~= nil, string.format("the joint broke on impact (%s)", tb and string.format("at %.2f s", tb) or "never"))
			if tb then onOwn(X, "broken") end
		end
	end

	local ok, err = xpcall(main, debug.traceback)
	if not ok then log("ERROR " .. tostring(err)); failed = true end
	oapi.exit(failed and 1 or 0)
end

return C
