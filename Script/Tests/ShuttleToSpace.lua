-- The shaped Shuttle stack reaches space (Scenarios/Tests/ShuttleToSpace.scn; design 19, U8 and 12; task 6.3).
-- The CalibShuttleStack (Tests/Kit/CalibShuttleStack: the CalibShuttle orbiter, named STS, on a shaped external tank
-- STS-et and two shaped solid boosters STS-srb_l, STS-srb_r, all Real tech) is held upright on the launch stand Pad by its
-- boosters' skirts. Flown as a player would, by the ship's commands:
-- - Space runs the first step (the launch stand lets go once the thrust holds the weight), and the second (the main
--   engines and the boosters, at the throttle set: full);
-- - a pitch programme by the ship's attitude commands (the main engines' gimbals, and the boosters', the commands
--   passed on to them): up, over to the east by altitude while the boosters burn, then for a level flight path at
--   115 km, the command turned no faster than 0.5 deg/s; the wings held level while the boosters burn, the roll left
--   free after; the throttle held to 3 g once they are gone;
-- - the boosters drop by themselves once burnt out (their step's auto);
-- - the main engines burn the tank's propellant across the dock (the crossfeed) until it is dry; then the
--   throttle is closed (main engine cut-off) and Space drops the tank;
-- - Space fires the OMS (held out of the main group until then) on the orbiter's own propellant, 20 s.
-- Checks: the apoapsis at least 100 km by 60 s after the tank leaves; the orbiter's own tanks at least 90 % full
-- when it does (its OMS tank untouched); the boosters burnt out and separated. The flight's figures are logged.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log (s) oapi.write_log("ShuttleToSpace: " .. s) end
local function check (name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function key () oapi.simulatebufferedkey(OAPI_KEY.SPACE); proc.wait_frames(1) end
local function ch (v, n) if not v then return nil end local ok, x = pcall(function () return v:get_channel(n) end); return ok and x or nil end

local G0 = 9.80665
local SSME_VAC = 3 * 2170732        -- [N] the three main engines' thrust in vacuum (CalibShuttle)
local MAXG = 3.0                    -- [g] the throttle holds the acceleration to this once the boosters are gone
local ELEV_RATE = 0.5               -- [deg/s] the pitch programme's command turns no faster than this

-- the orbiter's own tanks (its definition's: "rcs", "main" - the OMS's), by capacity; the crossfeed's feed tanks
-- and the stack's command tank are not its own
local function ownTanks (S)
	local t = {}
	for i = 0, S:get_propellantcount() - 1 do
		local h = S:get_propellanthandle(i)
		local m = S:get_propellantmaxmass(h)
		if math.abs(m - 160) < 0.5 then t.rcs = h elseif math.abs(m - 11186) < 0.5 then t.oms = h end
	end
	return t
end
local function prop (v) return v and v:get_propellantmass(v:get_propellanthandle(0)) or 0 end

-- one frame of attitude control: the nose to `elev` [deg] above the horizon, to the east (the way its -y side faces
-- on the pad, then along its path); proportional, integral (the main engines' trim: their thrust is off the stack's
-- centre of gravity) and rate damping
local I = { p = 0, y = 0 }
local function unit (x, y, z)
	local l = math.sqrt(x * x + y * y + z * z)
	return l > 0 and { x = x / l, y = y / l, z = z / l } or { x = 0, y = 0, z = 1 }
end
local function set (v, up, down, x)
	if x >= 0 then v:set_thrustergrouplevel(up, math.min(x, 1)); v:set_thrustergrouplevel(down, 0)
	else v:set_thrustergrouplevel(down, math.min(-x, 1)); v:set_thrustergrouplevel(up, 0) end
end
local function steer (v, elev, dt, roll)
	local hs = v:get_airspeedvector(REFFRAME.HORIZON)
	local az
	if hs.x * hs.x + hs.z * hs.z > 80 * 80 then az = unit(hs.x, 0, hs.z)
	else
		local m = v:horizonrot({ x = 0, y = -1, z = 0 })
		az = unit(m.x, 0, m.z)
	end
	local e = math.rad(elev)
	local d = v:horizoninvrot({ x = az.x * math.cos(e), y = math.sin(e), z = az.z * math.cos(e) })
	local w = v:get_angvel()
	local ay, ax = math.deg(math.atan2(d.y, d.z)), math.deg(math.atan2(d.x, d.z))
	local k, ki, dd, kb = 0.05, 0.01, 0.3, 0.03
	I.p = math.max(-0.6, math.min(0.6, I.p + ki * ay * dt))
	I.y = math.max(-0.6, math.min(0.6, I.y + ki * ax * dt))
	-- the roll: damped; once over from the vertical, the wings held level (the orbiter on top of the tank)
	local bank = math.deg(v:get_pitch()) < 80 and math.deg(v:get_bank()) or 0
	set(v, THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, k * ay + I.p - dd * math.deg(w.x))
	set(v, THGROUP.ATT_YAWRIGHT, THGROUP.ATT_YAWLEFT, k * ax + I.y + dd * math.deg(w.y))
	if roll then set(v, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT, dd * math.deg(w.z) - kb * bank)
	else set(v, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT, 0) end
	return ay, ax
end
-- the nose's elevation [deg] for a vertical speed that brings the path level at `h` [m]; a: the thrust's acceleration
local function insert (v, h, a)
	local alt = v:get_altitude()
	local r = alt + G.RE
	local vs = v:get_airspeedvector(REFFRAME.HORIZON).y
	local vi = v:get_relativevel(v:get_gravityref())
	local vh = math.sqrt(math.max(0, vi.x * vi.x + vi.y * vi.y + vi.z * vi.z - vs * vs))
	local vsT = math.max(-150, math.min(250, (h - alt) / 40))
	local g = 3.986e14 / (r * r) - vh * vh / r
	local sn = ((vsT - vs) / 40 + g) / a
	return math.deg(math.asin(math.max(-0.5, math.min(0.9, sn))))
end

local function main ()
	proc.wait_frames(2)
	local S, ET, SL, SR = G.V("STS"), G.V("STS-et"), G.V("STS-srb_l"), G.V("STS-srb_r")
	log("damage model " .. (S:get_damagemodel() ~= 0 and "on" or "off"))
	-- ---- on the pad: the stack made, docked at its joints, held upright on the launch stand by its boosters' skirts
	check("stack", ET ~= nil and SL ~= nil and SR ~= nil, "the members made (STS-et, STS-srb_l, STS-srb_r)")
	check("stack", ch(S, "dock:et") == 1 and ch(ET, "dock:left") == 1 and ch(ET, "dock:right") == 1, "docked at the joints")
	proc.wait_simdt(3)
	check("pad", S:get_flightstatus() % 2 == 1 and math.deg(S:get_pitch()) > 89.5,
		string.format("held on the stand, upright (status %d, the orbiter's nose %.2f deg up)", S:get_flightstatus(), math.deg(S:get_pitch())))
	local own = ownTanks(S)
	check("pad", own.rcs ~= nil and own.oms ~= nil, "the orbiter's own tanks found (rcs 160 kg, OMS 11 186 kg)")
	local own0 = S:get_propellantmass(own.oms) + S:get_propellantmass(own.rcs)
	local et0, srb0 = prop(ET), prop(SL)
	check("crossfeed", ch(S, "crossfeed:ssme_main") == 1 and ch(S, "crossfeed:ssme_m_main") == 1 and ch(S, "crossfeed:ssme_top_main") == 1,
		"the three main engines fed from the tank")
	log(string.format("pad: orbiter %.0f kg (own propellant %.0f kg), tank %.0f kg (propellant %.0f kg), boosters %.0f kg each (propellant %.0f kg)",
		S:get_mass(), own0, ET:get_mass(), et0, SL:get_mass(), srb0))
	log(string.format("pad: booster thrust %.0f N (vacuum)", SL:get_thrustermax0(SL:get_thrusterhandle(0))))

	-- ---- Space: released from the stand (held until the thrust holds the weight); the throttle open, Space: ignition
	key()
	proc.wait_frames(2)
	check("release", ch(S, "stage:step") == 1 and S:get_flightstatus() % 2 == 1, "Space ran the first step (release): still held, nothing lit")
	S:set_thrustergrouplevel(THGROUP.MAIN, 1)
	key()
	proc.wait_frames(2)
	check("ignite", ch(S, "stage:step") == 2, "Space ran the second step (the main engines and the boosters)")
	local t0 = oapi.get_simtime()
	local tLift, tSRB, tMECO, tET, tOMS, tEnd
	local qMax, qT, aMax, aT = 0, 0, 0, 0
	local hE = S:get_gravityref()
	local vPrev, tPrev
	local ownET, apET, omsET
	local worstErr = 0
	local nl = 0
	local omsBurn0
	local elevCmd
	while oapi.get_simtime() - t0 < 1000 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		local alt = S:get_altitude()
		local docked = ch(S, "dock:et") == 1
		if not tLift and S:get_flightstatus() % 2 == 0 and alt > 30 then tLift = t end
		-- the pitch programme
		local elev
		if not tSRB then
			elev = alt < 400 and 90 or math.max(G.target(alt), 25)
		elseif docked then
			local M = S:get_mass() + (ET and ET:get_mass() or 0)
			elev = insert(S, 115e3, SSME_VAC * S:get_thrustergrouplevel(THGROUP.MAIN) / M)
		else elev = nil end
		if elev then
			local dt = oapi.get_simstep()
			if elevCmd then elev = elevCmd + math.max(-ELEV_RATE * dt, math.min(ELEV_RATE * dt, elev - elevCmd)) end
			elevCmd = elev
			local ay = steer(S, elev, dt, not tSRB)
			if tLift and t > tLift + 2 and docked then worstErr = math.max(worstErr, math.abs(ay)) end
		else G.release(S) end
		-- the throttle: 3 g once the boosters are gone
		if tSRB and docked and not tMECO then
			local M = S:get_mass() + ET:get_mass()
			S:set_thrustergrouplevel(THGROUP.MAIN, math.min(1, MAXG * G0 * M / SSME_VAC))
		end
		-- dynamic pressure and the acceleration felt (the velocity's change less gravity, over 0.5 s), while stacked
		if docked then
			local q = S:get_dynpressure()
			if q > qMax then qMax, qT = q, t end
		end
		if not tPrev or t - tPrev >= 0.5 then
			local v, r = S:get_relativevel(hE), S:get_relativepos(hE)
			if tPrev and tLift then
				local dt = t - tPrev
				local rl = math.sqrt(r.x * r.x + r.y * r.y + r.z * r.z)
				local gk = -3.986004418e14 / (rl * rl * rl)
				local ax, ay, az = (v.x - vPrev.x) / dt - gk * r.x, (v.y - vPrev.y) / dt - gk * r.y, (v.z - vPrev.z) / dt - gk * r.z
				local a = math.sqrt(ax * ax + ay * ay + az * az) / G0
				if a > aMax and (not tET or t < tET) then aMax, aT = a, t end
			end
			vPrev, tPrev = v, t
		end
		-- the boosters: by themselves once burnt out
		if not tSRB and ch(ET, "dock:left") == 0 and ch(ET, "dock:right") == 0 then
			tSRB = t
			check("boosters", prop(SL) <= 1 and prop(SR) <= 1, string.format("burnt out (%.1f, %.1f kg left)", prop(SL), prop(SR)))
			check("boosters", ch(S, "stage:step") == 3 and docked, string.format("dropped by themselves at %.1f s (step %s), %.1f km, %.0f m/s; the tank still on",
				t, tostring(ch(S, "stage:step")), alt / 1000, S:get_airspeed()))
			log(string.format("boosters off: tank %.0f kg propellant left (%.1f percent)", prop(ET), 100 * prop(ET) / et0))
		end
		-- the tank dry: main engine cut-off (the throttle closed), then Space drops the tank
		if tSRB and docked and not tMECO and prop(ET) <= 0.5 then
			proc.wait_simdt(1.5) -- (the engines' feed tanks drain)
			S:set_thrustergrouplevel(THGROUP.MAIN, 0)
			tMECO = oapi.get_simtime() - t0
			log(string.format("main engine cut-off at %.1f s: %.1f km, %.0f m/s, ap %.1f km, pe %.1f km", tMECO, S:get_altitude() / 1000, S:get_airspeed(), G.ap(S) / 1000, G.pe(S) / 1000))
		end
		if tMECO and docked and t > tMECO + 3 then
			G.release(S)
			ownET = S:get_propellantmass(own.oms) + S:get_propellantmass(own.rcs)
			omsET = S:get_propellantmass(own.oms)
			key()
			proc.wait_frames(2)
			tET = oapi.get_simtime() - t0
			apET = G.ap(S)
			check("tank", ch(S, "dock:et") == 0 and ch(S, "stage:step") == 4, string.format("Space dropped the tank at %.1f s, %.1f km, %.0f m/s", tET, S:get_altitude() / 1000, S:get_airspeed()))
			check("crossfeed", ownET >= 0.9 * own0, string.format("the orbiter's own tanks %.1f percent full at tank separation (%.0f of %.0f kg; OMS %.1f percent, RCS %.1f percent)",
				100 * ownET / own0, ownET, own0, 100 * omsET / 11186, 100 * S:get_propellantmass(own.rcs) / 160))
			check("crossfeed", omsET >= 11186 - 0.5, string.format("the OMS held out of the ascent: its tank untouched (%.1f kg)", omsET))
		end
		-- the OMS, 5 s after: Space fires it, 20 s on the orbiter's own propellant
		if tET and not tOMS and t > tET + 5 then
			S:set_thrustergrouplevel(THGROUP.MAIN, 1)
			key()
			proc.wait_frames(2)
			tOMS = oapi.get_simtime() - t0
			omsBurn0 = S:get_propellantmass(own.oms)
			check("oms", ch(S, "stage:step") == 5, "Space fired the OMS")
		end
		if tOMS and not tEnd and t > tOMS + 20 then
			S:set_thrustergrouplevel(THGROUP.MAIN, 0)
			local used, flow = omsBurn0 - S:get_propellantmass(own.oms), 2 * 26700 / 3049.9
			check("oms", used > 0.9 * flow * 20 and used < 1.1 * flow * 20, string.format("after separation the engines burn the orbiter's own tanks: the OMS %.0f kg in 20 s (%.0f expected)", used, flow * 20))
			tEnd = t
		end
		if tET and t >= tET + 60 then
			check("space", G.ap(S) >= 100e3, string.format("apoapsis %.1f km 60 s after the tank left (%.1f km at separation); periapsis %.1f km", G.ap(S) / 1000, apET / 1000, G.pe(S) / 1000))
			break
		end
		if t >= nl then
			log(string.format("t %.0f: alt %.1f km, %.0f m/s, elev %.1f (target %s), q %.1f kPa, ap %.1f pe %.1f km, throttle %.2f, step %s",
				t, alt / 1000, S:get_airspeed(), math.deg(S:get_pitch()), elev and string.format("%.1f", elev) or "-", S:get_dynpressure() / 1000,
				G.ap(S) / 1000, G.pe(S) / 1000, S:get_thrustergrouplevel(THGROUP.MAIN), tostring(ch(S, "stage:step"))))
			nl = t + 20
		end
		if alt < 0 or (tLift and alt < 50 and t > tLift + 30) then log("fell back"); break end
	end
	G.release(S)
	check("liftoff", tLift ~= nil and tLift < 10, string.format("lifted off at %.1f s", tLift or -1))
	check("boosters", tSRB ~= nil, string.format("separated (%.1f s)", tSRB or -1))
	check("tank", tET ~= nil, string.format("separated (%.1f s)", tET or -1))
	check("steer", worstErr < 10, string.format("followed the pitch programme while stacked (worst %.1f deg)", worstErr))
	log(string.format("FIGURES liftoff %.1f s, boosters off %.1f s, MECO %.1f s, tank off %.1f s, apoapsis at tank sep %.1f km, own tanks at tank sep %.1f percent, max q %.1f kPa at %.0f s, max acceleration %.2f g at %.0f s",
		tLift or -1, tSRB or -1, tMECO or -1, tET or -1, (apET or 0) / 1000, ownET and 100 * ownET / own0 or -1, qMax / 1000, qT, aMax, aT))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
