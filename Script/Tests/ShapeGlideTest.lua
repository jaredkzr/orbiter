-- [shape-edit] Real balance (Scenarios/Tests/ShapeGlideTest.scn; design 5, 3.4, M4b): two ships built
-- from shapes and kit parts fly on "From the parts" aerodynamics (Tests/Shapes/GlideAft, GlideFwd,
-- assembled through the kit model). Their pitch margin is measured in flight - each held at two
-- angles of attack for one step, the margin is the change of the pitching moment over the change of
-- lift - and compared with the editor's balance check (what its overlay shows).
-- Then both glide with nobody at the controls: the aft-wing ship keeps flying nose first, the
-- forward-wing one tumbles. Nothing flies them: no autopilot, no inputs.

local failed = false
local function log(s) oapi.write_log("ShapeGlideTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

-- the editor's balance check for each ship (partsaero::Check; printed by the ships' generator)
local EXPECT = { GA = { margin = 0.850, chord = 5.655 }, GF = { margin = -0.990, chord = 5.655 } }

local earth, R
local function height(v) return oapi.global_to_equ(earth, v:get_globalpos()).rad - R end

-- (as AeroTableTest: going east at height alt, airspeed speed, level path, the nose pitch [deg] up, no rotation)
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
	local V = { GA = vessel.get_interface("GA"), GF = vessel.get_interface("GF") }
	for n, v in pairs(V) do
		check("airfoils", v:get_airfoil_count() >= 4, string.format("%s flies on its parts' airfoils (%d)", n, v:get_airfoil_count()))
	end

	-- the margin in flight: from rest at two angles of attack, one step
	local function sample(n, alpha)
		local v = V[n]
		local r = launch(v, 5000, 150, alpha)
		proc.wait_frames(1)
		v:set_rotationmatrix(r)
		v:set_angvel({x=0, y=0, z=0})
		proc.wait_frames(1)
		local pmi, m = v:get_pmi(), v:get_mass()
		return { M = v:get_angularacc().x * pmi.x * m, L = v:get_lift(), aoa = math.deg(v:get_aoa()) }
	end
	for _, n in ipairs({ "GA", "GF" }) do
		local a, b = sample(n, 2), sample(n, 6)
		-- (a positive angular acceleration about x lifts the nose: a lift acting behind the centre of
		-- gravity pitches the nose down, more as it grows)
		local margin = -(b.M - a.M) / (b.L - a.L)
		log(string.format("%s: aoa %.2f / %.2f deg, lift %.0f / %.0f N, moment %.0f / %.0f N m: margin %.3f m (the check: %.3f m)", n, a.aoa, b.aoa, a.L, b.L, a.M, b.M, margin, EXPECT[n].margin))
		check("margin", math.abs(margin - EXPECT[n].margin) <= 0.1 * EXPECT[n].chord,
			string.format("%s: the margin in flight %.2f m, the balance check's %.2f m (within a tenth of the %.2f m mean chord)", n, margin, EXPECT[n].margin, EXPECT[n].chord))
	end

	-- the glide: released at 5000 m, 150 m/s, the nose 4 deg up; 40 s with nobody at the controls
	local rot = { GA = launch(V.GA, 5000, 150, 4), GF = launch(V.GF, 5000, 150, 4) }
	proc.wait_frames(1)
	for n, r in pairs(rot) do V[n]:set_rotationmatrix(r) end
	local t0 = oapi.get_simtime()
	local worst = { GA = 0, GF = 0 }
	local rate = { GA = 0, GF = 0 }
	while oapi.get_simtime() - t0 < 40 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		for n, v in pairs(V) do
			worst[n] = math.max(worst[n], math.abs(math.deg(v:get_aoa())))
			if t > 30 then rate[n] = math.max(rate[n], math.abs(v:get_angvel().x)) end
			if os.getenv("GLIDE_TRACE") and math.floor(t * 2) ~= math.floor((t - oapi.get_simstep()) * 2) then
				log(string.format("TR %s t %.1f h %.0f v %.1f aoa %.1f pitch %.1f wx %.3f", n, t, height(v), v:get_airspeed(), math.deg(v:get_aoa()), math.deg(v:get_pitch()), v:get_angvel().x))
			end
		end
	end
	log(string.format("glide: GA worst aoa %.1f deg, pitch rate %.3f rad/s after 30 s; GF worst aoa %.1f deg", worst.GA, rate.GA, worst.GF))
	check("aft wing", worst.GA < 25 and rate.GA < 0.05, string.format("flies nose first (worst angle of attack %.1f deg, pitch rate %.3f rad/s after 30 s)", worst.GA, rate.GA))
	check("forward wing", worst.GF > 60, string.format("tumbles (worst angle of attack %.1f deg)", worst.GF))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
