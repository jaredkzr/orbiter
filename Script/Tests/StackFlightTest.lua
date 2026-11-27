-- A staged definition ship flown to orbit (Scenarios/Tests/StackFlightTest.scn):
-- the test rocket (Tests/Stacks/StackRocket) is made on the ground with its
-- stack (a first stage and two boosters docked at their joints). Before
-- ignition the first stage's fins answer the ship's attitude commands; Space
-- runs the first step at a closed throttle (nothing burns) and the throttle
-- lights the stages. It steers with the first stage's gimbals (the ship's
-- attitude commands, passed on), drops its boosters by itself when they are
-- empty, throttles down to 2 % and separates stage 1 on Space while it
-- still burns (no engine is cut: it catches up and pushes the ship, it never
-- passes into it; the ship's own engine lights at that throttle after a wait
-- of 2 s, and the pilot throttles up), drops the fairing as debris above
-- 110 km and reaches orbit.
-- Saved during the wait as Tests/StackFlightRoundtrip (build tree) for
-- StackFlightLoadTest. Run with damage off and on (nothing breaks).

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("StackFlightTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function key() oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(1) end
local function ch(v, n) local ok, x = pcall(function() return v:get_channel(n) end); return ok and x or nil end
local function pieces(src)
	local n = 0
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		if d.source == src then n = n + 1 end
	end
	return n
end

local function main()
	proc.wait_frames(2)
	local R, S1, BL, BR = G.V("R"), G.V("R-s1"), G.V("R-bl"), G.V("R-br")
	local dmg = R:get_damagemodel() ~= 0
	log("damage model " .. (dmg and "on" or "off"))
	-- ---- made with its stack, docked at the joints, standing on the first stage and boosters
	check("stack", S1 ~= nil and BL ~= nil and BR ~= nil, "the members made (R-s1, R-bl, R-br)")
	check("stack", ch(R, "dock:aft") == 1 and ch(S1, "dock:top") == 1 and ch(S1, "dock:left") == 1 and ch(S1, "dock:right") == 1, "docked at the joints")
	local h0 = S1:get_altitude(ALTMODE.GROUND)
	check("stack", h0 > 15 and h0 < 20, string.format("standing on its first stage (its centre %.2f m up)", h0))
	check("channels", ch(R, "stack:bl.tank:fuel") == 1 and ch(R, "stage:step") == 0, "stack:bl.tank:fuel 1, stage:step 0")
	local thMain = R:get_thrusterhandle(0)
	check("held", R:get_thrustergrouplevel(THGROUP.MAIN) == 0, "throttle closed")

	proc.wait_simdt(8)
	check("stack", R:get_flightstatus() % 2 == 1 and math.abs(S1:get_altitude(ALTMODE.GROUND) - h0) < 0.05,
		string.format("at rest, landed (status %d)", R:get_flightstatus()))
	-- ---- the first stage's fins answer the ship's attitude commands before ignition
	R:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 1)
	proc.wait_simdt(1.5)
	local fin = S1:get_adclevel(AIRCTRL.ELEVATOR)
	R:set_thrustergrouplevel(THGROUP.ATT_PITCHUP, 0)
	check("fins", fin > 0.5 and S1:get_thrustergrouplevel(THGROUP.MAIN) == 0, string.format("on the pad, pitch up: the first stage's elevator %.2f, its engines still dark", fin))
	proc.wait_simdt(1.5)
	-- ---- step 1: ignite at the throttle the pilot has set (closed: nothing lights yet)
	key()
	proc.wait_frames(2)
	check("ignite", ch(R, "stage:step") == 1 and R:get_thrustergrouplevel(THGROUP.MAIN) == 0 and S1:get_thrustergrouplevel(THGROUP.MAIN) == 0,
		"Space ran step 1 at a closed throttle: nothing burns")
	R:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_frames(2)
	check("ignite", S1:get_thrustergrouplevel(THGROUP.MAIN) > 0.99 and BL:get_thrustergrouplevel(THGROUP.MAIN) > 0.99 and BR:get_thrustergrouplevel(THGROUP.MAIN) > 0.99,
		"throttle up: the first stage and the boosters follow it")
	check("ignite", R:get_thrusterlevel(thMain) == 0, "the ship's own engine waits")

	local t0 = oapi.get_simtime()
	local tLift, tBoost, tSep, tLit, tFair, tOrbit
	local saved = false
	local gapMin
	local worstPitchErr = 0
	local s1fell = false
	local nl = 0
	while oapi.get_simtime() - t0 < 1500 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		local alt = R:get_altitude(ALTMODE.GROUND)
		if not tLift and R:get_flightstatus() % 2 == 0 and alt > h0 + 20 then tLift = t end
		local elev = tLit and G.insert(R, 160e3, 180e3) or G.target(alt)
		if tSep and not tLit then G.release(R) else G.steer(R, elev) end
		if tLift and t > 15 and not tSep then worstPitchErr = math.max(worstPitchErr, math.abs(math.deg(R:get_pitch()) - elev)) end
		-- boosters: by themselves when empty
		if not tBoost and ch(R, "dock:aft") == 1 and ch(S1, "dock:left") == 0 and ch(S1, "dock:right") == 0 then
			tBoost = t
			check("boosters", ch(R, "stage:step") == 2 and ch(R, "dock:aft") == 1, string.format("dropped by themselves at %.1f s (step %s), stage 1 still docked", t, tostring(ch(R, "stage:step"))))
			local function side(b) local p = S1:global2local(b:get_globalpos()); return math.sqrt(p.x * p.x + p.y * p.y) end
			local d0, dmin, w0 = math.min(side(BL), side(BR)), 1e9, R:get_angvel()
			local wmax = 0
			for i = 1, 150 do
				proc.wait_frames(1)
				G.steer(R, G.target(R:get_altitude(ALTMODE.GROUND)))
				dmin = math.min(dmin, side(BL), side(BR))
				local w = R:get_angvel()
				wmax = math.max(wmax, math.abs(w.x - w0.x), math.abs(w.y - w0.y), math.abs(w.z - w0.z))
			end
			local wl = BL:get_angvel()
			check("boosters", dmin >= d0 - 0.05 and math.abs(wl.y) > math.rad(3), string.format("on their own, turned away (%.1f deg/s), never back towards the stack (%.2f m from its axis, at least %.2f since)", math.deg(wl.y), d0, dmin))
			check("boosters", math.deg(wmax) < 3, string.format("the stack undisturbed (its rate changed %.2f deg/s at most)", math.deg(wmax)))
		end
		-- stage 1: the throttle down to 2 %, Space when it is nearly empty (no engine is cut:
		-- it burns on behind the ship at that throttle)
		if tBoost and not tSep and (ch(R, "stack:s1.tank:main") or 1) < 0.01 then
			R:set_thrustergrouplevel(THGROUP.MAIN, 0.02)
			proc.wait_frames(2)
			key()
			tSep = oapi.get_simtime() - t0
			check("stage1", ch(R, "dock:aft") == 0 and ch(R, "stage:step") == 3, string.format("Space separated stage 1 at %.1f s, %.0f m, %.0f m/s", tSep, alt, R:get_airspeed()))
			check("stage1", R:get_thrusterlevel(thMain) == 0 and math.abs(S1:get_thrustergrouplevel(THGROUP.MAIN) - 0.02) < 1e-6, "stage 1 burns on at its throttle (2 %); the ship's engine waits 2 s")
			-- saved in the wait, for StackFlightLoadTest
			local e = io.open("Script/Tests/StackFlightRoundtrip_expect.lua", "w")
			e:write(string.format("return { mass = %.6f, step = %d }\n", R:get_mass(), ch(R, "stage:step")))
			e:close()
			check("save", oapi.savescenario("Tests/StackFlightRoundtrip", "Saved by StackFlightTest"), "scenario saved")
			local fn = "Scenarios/Tests/StackFlightRoundtrip.scn"
			local fi = io.open(fn); local s = fi:read("*a"); fi:close()
			local n
			s, n = s:gsub("Script Tests/StackFlightTest", "Script Tests/StackFlightLoadTest")
			local fo = io.open(fn, "w"); fo:write(s); fo:close()
			check("save", n == 1 and s:find("STACK made") ~= nil and s:find("STAGE_STEP stage1 2 ") ~= nil, "STACK made, STAGE_STEP stage1 2 <time left> (at its wait)")
			saved = true
		end
		-- stage 1 still burning catches up with the ship (its engine waits): it pushes the
		-- ship, it never passes into it (the joint's docks never overlap by more than 0.3 m)
		if tSep and not tLit then
			local zt = R:global2local(S1:local2global({x = 0, y = 0, z = 17.8})).z
			gapMin = math.min(gapMin or 1e9, -6.819 - zt)
		end
		if tSep and not tLit and R:get_thrusterlevel(thMain) > 0 then
			check("stage1", math.abs(R:get_thrusterlevel(thMain) - 0.02) < 1e-6, string.format("the ship's engine lit at the pilot's throttle (%.3f)", R:get_thrusterlevel(thMain)))
			R:set_thrustergrouplevel(THGROUP.MAIN, 1)
			check("stage1", gapMin > -0.3, string.format("stage 1, burning on, never passed into the ship (its top at least %.2f m below the ship's joint)", gapMin))
			tLit = oapi.get_simtime() - t0
			check("stage1", tLit - tSep > 1.9 and tLit - tSep < 2.2, string.format("the ship's engine lit %.2f s after", tLit - tSep))
		end
		if tSep and not s1fell and t > tSep + 30 then
			s1fell = true
			local a, b = R:get_globalpos(), S1:get_globalpos()
			local dist = math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2 + (a.z - b.z) ^ 2)
			check("stage1", S1:get_thrustergrouplevel(THGROUP.MAIN) > 0.0199 and dist > 300, string.format("stage 1 left behind (%.1f km), still burning at its throttle (%.3f)", dist / 1000, S1:get_thrustergrouplevel(THGROUP.MAIN)))
		end
		-- the fairing: by itself above 110 km, two debris bodies
		if not tFair and ch(R, "stage:step") == 4 then
			tFair = t
			proc.wait_frames(2)
			local lost = 0
			for i = 0, R:get_partcount() - 1 do if R:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
			check("fairing", alt > 110e3 and pieces("R") == 2 and lost == 2, string.format("dropped at %.0f km: %d pieces, %d parts lost", alt / 1000, pieces("R"), lost))
		end
		if tLit and G.pe(R) > 130e3 then
			R:set_thrustergrouplevel(THGROUP.MAIN, 0)
			tOrbit = t
			break
		end
		if tLit and R:get_thrusterlevel(thMain) == 0 and R:get_propellantmass(R:get_propellanthandle(0)) < 1 then break end
		if t >= nl then
			log(string.format("t %.0f: alt %.1f km, %.0f m/s, elev %.1f (target %.1f), ap %.0f pe %.0f km, step %s", t, alt / 1000, R:get_airspeed(),
				math.deg(R:get_pitch()), elev, G.ap(R) / 1000, G.pe(R) / 1000, tostring(ch(R, "stage:step"))))
			nl = t + 20
		end
	end
	G.release(R)
	check("liftoff", tLift ~= nil and tLift < 10, string.format("lifted off at %.1f s", tLift or -1))
	check("steer", worstPitchErr < 10, string.format("followed the pitch programme through the first stages (worst %.1f deg)", worstPitchErr))
	check("boosters", tBoost ~= nil, string.format("dropped (%.1f s)", tBoost or -1))
	check("stage1", saved and tLit ~= nil, "separated, saved, the ship's engine lit")
	check("fairing", tFair ~= nil, string.format("dropped (%.1f s)", tFair or -1))
	check("orbit", tOrbit ~= nil, string.format("in orbit at %.0f s: periapsis %.0f km, apoapsis %.0f km", tOrbit or -1, G.pe(R) / 1000, G.ap(R) / 1000))
	local lost = 0
	for i = 0, R:get_partcount() - 1 do if R:get_partinfo(i).flags % 2 == 1 then lost = lost + 1 end end
	check("whole", lost == 2, string.format("only the fairing's two petals lost (%d)", lost))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
