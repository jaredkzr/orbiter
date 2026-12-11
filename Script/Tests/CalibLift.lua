-- [r19] design 19 (task 5.3): the calibration ships' lift and landing speed in the sim (Scenarios/Tests/CalibLift.scn).
-- CalibDG (Future tech) against the stock Delta-glider, CalibShuttle (Real tech) against Atlantis: each held for a step
-- at 5 and at 10 degrees angle of attack (within 0.05 deg: launched again until it is), 150 m/s, 50 m above the Cape (sea-level air), level path, no rotation, gear
-- up, controls and trim neutral, its tanks emptied; its own lift reading (vessel:get_lift) taken. Checked, each on its
-- own: the lift at 5 degrees (built / stock within 0.9 .. 1.1), and the landing speed - the speed at which the lift at
-- 10 degrees equals the weight, 150 m/s x sqrt (weight / lift) - (built / stock within 0.9 .. 1.1).
-- [r19] (task 8.2) And CalibDG's landing speed against the Creator's read-out of it (within 0.9 .. 1.1).

local failed = false
local function log(s) oapi.write_log("CalibLift: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local SPEED, ALT = 150, 50
local READOUT_LANDING_CDG = 58.9 -- [m/s] [r19] (task 8.2) the Creator's read-out for CalibDG
local earth, R

-- (as ShapeGlideTest: going east at height alt above where the vessel stands, airspeed speed, level path, the nose
-- pitch [deg] up, no rotation)
local function launch(v, alt, speed, pitch)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local function tilt(a) return vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a))), vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a))) end
	local z, y = tilt(math.rad(pitch))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(east, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
	return Rg
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local names = { "DG", "AT", "CDG", "CSH" }
	local V, home = {}, {}
	for _, n in ipairs(names) do
		V[n] = vessel.get_interface(n)
		-- tanks empty (the landing weight: the empty ship)
		for i = 0, V[n]:get_propellantcount() - 1 do V[n]:set_propellantmass(V[n]:get_propellanthandle(i), 0) end
	end
	proc.wait_frames(2)
	-- one at a time, each back on the ground after (so they never meet)
	-- the hold: launched nose up by the angle, a step later the angle of attack has moved (the ship turns in that step);
	-- launched again with the nose up by the difference, until the angle read is within 0.05 deg of the one asked for
	local function sample(n, alpha)
		local v = V[n]
		local st = v:get_status(2)
		local pitch, s = alpha, nil
		for k = 1, 12 do
			local r = launch(v, ALT, SPEED, pitch)
			proc.wait_frames(1)
			v:set_rotationmatrix(r)
			v:set_angvel({x=0, y=0, z=0})
			proc.wait_frames(1)
			s = { L = v:get_lift(), aoa = math.deg(v:get_aoa()), m = v:get_mass(), rho = v:get_atmdensity(), V = v:get_airspeed(), tries = k }
			if math.abs(s.aoa - alpha) < 0.05 then break end
			pitch = pitch + (alpha - s.aoa)
		end
		v:defset_status(st)
		proc.wait_frames(1)
		check("hold", math.abs(s.aoa - alpha) < 0.05, string.format("%s held at %.3f deg for %g deg (%d launches)", n, s.aoa, alpha, s.tries))
		return s
	end
	local M = {}
	for _, n in ipairs(names) do
		local a, b = sample(n, 5), sample(n, 10)
		local W = b.m * 9.80665
		M[n] = { L5 = a.L, L10 = b.L, m = b.m, vland = SPEED * math.sqrt(W / b.L) }
		log(string.format("%s: mass %.0f kg; at %.2f deg, %.1f m/s, density %.4f kg/m3: lift %.0f N; at %.2f deg: lift %.0f N; landing speed %.1f m/s",
			n, b.m, a.aoa, a.V, a.rho, a.L, b.aoa, b.L, M[n].vland))
	end
	for _, p in ipairs({ { "CDG", "DG" }, { "CSH", "AT" } }) do
		local built, stock = M[p[1]], M[p[2]]
		local rl, rv = built.L5 / stock.L5, built.vland / stock.vland
		check("lift", rl >= 0.9 and rl <= 1.1, string.format("%s / %s lift at 5 deg: %.0f / %.0f N = %.3f (0.9 .. 1.1)", p[1], p[2], built.L5, stock.L5, rl))
		check("landing", rv >= 0.9 and rv <= 1.1, string.format("%s / %s landing speed: %.1f / %.1f m/s = %.3f (0.9 .. 1.1)", p[1], p[2], built.vland, stock.vland, rv))
	end
	-- [r19] (task 8.2) the Creator's landing speed read-out (partsaero::AirSpeeds: the airfoils' curves at 10 deg, sea-level
	-- density, the empty mass; Creator.Calib "[r19] the speeds read-out" holds these values) against the one measured here
	for n, ro in pairs({ CDG = READOUT_LANDING_CDG }) do
		local r = ro / M[n].vland
		check("readout", r >= 0.9 and r <= 1.1, string.format("%s landing speed: the read-out %.1f m/s / measured %.1f m/s = %.3f (0.9 .. 1.1)", n, ro, M[n].vland, r))
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
