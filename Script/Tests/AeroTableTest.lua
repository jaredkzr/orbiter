-- Data airfoils (Scenarios/Tests/AeroTableTest.scn): the stock wings of the
-- delta-glider and the Shuttle-PB read through Lua and sampled into tables;
-- a twin with the tables glides as its callback original does (a second
-- original is the control: what side-by-side flight alone differs by); table
-- and flat-plate models round-trip; bad models are refused.

local failed = false
local function log(s) oapi.write_log("AeroTableTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local earth, R
local function height(v) return oapi.global_to_equ(earth, v:get_globalpos()).rad - R end

-- set a vessel going east from above where it stands, in the local horizon
-- frame (not its own, tilted by the swell it floats on): height alt [m],
-- airspeed [m/s] along a path dive [deg] below the horizon, nose pitch
-- [deg] above it, wings level; no rotation
local function launch(v, alt, speed, dive, pitch)
	local e = oapi.global_to_equ(earth, v:get_globalpos())
	local c = oapi.get_globalpos(earth)
	local p0 = vec.sub(oapi.equ_to_global(earth, {lng=e.lng, lat=e.lat, rad=R + alt}), c)
	local up = vec.unit(p0)
	local east = vec.unit(vec.sub(vec.sub(oapi.equ_to_global(earth, {lng=e.lng + 1e-6, lat=e.lat, rad=R + alt}), c), p0))
	local function tilt(a) return vec.add(vec.mul(east, math.cos(a)), vec.mul(up, math.sin(a))), vec.sub(vec.mul(up, math.cos(a)), vec.mul(east, math.sin(a))) end
	local path = tilt(-math.rad(dive))
	local z, y = tilt(math.rad(pitch))
	local x = vec.crossp(y, z)
	if vec.dotp(vec.crossp(z, x), y) < 0 then x = vec.mul(x, -1) end
	local st = v:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = p0
	-- (the air turns with the ground: its speed east at the point)
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(path, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
	return Rg
end

local function lua_api_checks(dg)
	local n = dg:get_airfoil_count()
	check("api", n == 2, "the delta-glider has 2 airfoils (" .. n .. ")")
	check("api", dg:get_airfoil(n) == nil and dg:get_airfoil(-1) == nil, "get_airfoil out of range is nil")
	local h = dg:get_airfoil(0)
	local info = dg:get_airfoil_info(h)
	check("api", info and info.model.type == "callback" and info.align == LIFT.VERTICAL, "wing: a vertical callback airfoil")
	check("api", info and math.abs(info.S - 90) < 1e-9 and math.abs(info.c - 5) < 1e-9 and math.abs(info.A - 1.5) < 1e-9 and math.abs(info.ref.z + 0.3) < 1e-9, "wing: c 5, S 90, A 1.5, ref z -0.3")
	local cl, cm, cd = dg:eval_airfoil(h, math.rad(20), 0.5)
	check("api", cl and math.abs(cl - 1.0) < 1e-12, string.format("wing at 20 deg: cl %.6f (DG table: 1)", cl or -1))

	-- a flat plate round-trips, with its defaults filled in
	local fp = { type = "flatplate", stallDeg = 18, cd0 = 0.03, cmSlope = -0.2 }
	local hf = dg:create_airfoil_model(LIFT.HORIZONTAL, {x=0, y=0, z=-5}, fp, 2, 3, 4)
	local fi = hf and dg:get_airfoil_info(hf)
	check("api", fi and fi.model.type == "flatplate" and math.abs(fi.model.stallDeg - 18) < 1e-9 and fi.model.cd0 == 0.03 and fi.model.cmSlope == -0.2 and fi.model.cd90 == 1.2 and fi.model.wave.cd == 0.04, "flat plate round-trips")
	local l0, m0, d0 = dg:eval_airfoil(hf, 0, 0.3)
	local l1 = dg:eval_airfoil(hf, math.rad(5), 0.3)
	local a = 2 * math.pi * 4 / (2 + math.sqrt(20))
	check("api", math.abs(d0 - 0.03) < 1e-6 and math.abs(l1 / math.rad(5) - a) < 0.02 * a, string.format("flat plate: cd(0) %.4f, slope %.3f (Helmbold %.3f)", d0, l1 / math.rad(5), a))
	-- a table round-trips: two Mach rows, monotone cubic
	local tb = { type = "table", interp = "pchip", aoaDeg = {-180, 0, 180}, mach = {0.5, 2},
		cl = {{0, 0, 0}, {0, 1, 0}}, cm = {{0, 0, 0}, {0, 0, 0}}, cd = {{1, 1, 1}, {3, 3, 3}},
		machDrag = { mach = {0, 1}, cd = {0, 0.1} }, induced = { aspect = 2, oswald = 0.8 } }
	check("api", dg:set_airfoil_model(hf, tb) == true, "set_airfoil_model: flat plate -> table")
	local ti = dg:get_airfoil_info(hf)
	check("api", ti.model.type == "table" and ti.model.interp == "pchip" and #ti.model.mach == 2 and #ti.model.cl == 2 and ti.model.cl[2][2] == 1 and ti.model.aoaDeg[3] == 180 and ti.model.induced.oswald == 0.8 and ti.model.machDrag.cd[2] == 0.1, "table round-trips (rows, interp, Mach drag, induced)")
	local c1, _, d1 = dg:eval_airfoil(hf, 0, 1.25)
	check("api", math.abs(c1 - 0.5) < 1e-12 and math.abs(d1 - (2 + 0.1 + 0.25 / (math.pi * 1.6))) < 1e-12, string.format("table at Mach 1.25: cl %.4f cd %.4f", c1, d1))
	-- bad models are refused, with a reason
	local hb, msg = dg:create_airfoil_model(LIFT.VERTICAL, {x=0, y=0, z=0}, { type = "table", aoaDeg = {0, 0}, cl = {0, 0}, cm = {0, 0}, cd = {0, 0} }, 1, 1, 1)
	check("api", hb == nil and msg and msg:find("aoa"), "a table with repeated knots is refused: " .. tostring(msg))
	hb, msg = dg:create_airfoil_model(LIFT.VERTICAL, {x=0, y=0, z=0}, { type = "magic" }, 1, 1, 1)
	check("api", hb == nil and msg and msg:find("type"), "an unknown model type is refused: " .. tostring(msg))
	hb, msg = dg:create_airfoil_model(LIFT.VERTICAL, {x=0, y=0, z=0}, { type = "flatplate", stallDeg = 0 }, 1, 1, 1)
	check("api", hb == nil and msg and msg:find("stall"), "a flat plate without a stall is refused: " .. tostring(msg))
	local ok = pcall(function() dg:edit_airfoil(hf, 2, {x=0, y=0, z=0}, function() return 0, 0, 0 end, 1, 1, 1) end)
	check("api", not ok, "edit_airfoil does not swap a data airfoil's callback")
	check("api", dg:del_airfoil(hf) and dg:get_airfoil_count() == 2, "a data airfoil is deleted")

	-- aerodynamics from the shape (the DG's stock cross sections are its silhouettes)
	local aa, raw, cs = dg:get_autoaero(), dg:get_autoaero(-1), dg:get_crosssections()
	check("auto", aa and math.abs(aa.cs.x / cs.x - 1) < 0.05 and math.abs(aa.cs.y / cs.y - 1) < 0.05 and math.abs(aa.cs.z / cs.z - 1) < 0.05,
		string.format("silhouettes %.1f %.1f %.1f against the stock cross sections %.1f %.1f %.1f", aa.cs.x, aa.cs.y, aa.cs.z, cs.x, cs.y, cs.z))
	check("auto", aa.wing.model.type == "flatplate" and aa.wing.S > 150 and aa.wing.A > 1 and aa.wing.A < 3 and aa.wetted > aa.wing.S, string.format("wing: S %.0f, A %.2f, wetted %.0f", aa.wing.S, aa.wing.A, aa.wetted))
	check("auto", raw.wing.ref.z == raw.wing.ac.z and raw.wing.ac.z > 0, string.format("raw: the planform's centre %.2f m ahead of the CG", raw.wing.ac.z))
	check("auto", aa.wing.ref.z < 0 and aa.fin.ref.z < 0 and math.abs(aa.wing.ref.z + 0.03 * aa.wing.c) < 1e-9, "stable margin: both reference points 0.03 chords aft of the CG")
	local ha = dg:create_airfoil_model(LIFT.VERTICAL, aa.wing.ref, aa.wing.model, aa.wing.c, aa.wing.S, aa.wing.A)
	check("auto", ha ~= nil and dg:get_airfoil_info(ha).model.liftSlope == aa.wing.model.liftSlope and dg:del_airfoil(ha), "its model makes an airfoil")
end

-- sample each airfoil of v into a table, put the tables on twin t
local function make_twin(name, v, t)
	for i = 0, v:get_airfoil_count() - 1 do
		local h, ht = v:get_airfoil(i), t:get_airfoil(i)
		local m, e = v:sample_airfoil(h)
		local m2, e2 = v:sample_airfoil(h, { tolCl = 1e-5, tolCm = 1e-6, tolCd = 1e-5 })
		log(string.format("%s airfoil %d, 10x tighter: %d knots; max err cl %.1e cm %.1e cd %.1e", name, i, #m2.aoaDeg, e2.cl, e2.cm, e2.cd))
		check(name, e2.cd < 0.3 * e.cd and #m2.aoaDeg > #m.aoaDeg, "airfoil " .. i .. ": tighter tolerances, more knots, smaller errors")
		log(string.format("%s airfoil %d: %d knots, Mach drag %d; max err cl %.1e cm %.1e cd %.1e (cd range %.3f)", name, i, #m.aoaDeg, m.machDrag and #m.machDrag.mach or 0, e.cl, e.cm, e.cd, e.cdRange))
		check(name, e.cl < 2e-4 and e.cm < 2e-5 and e.cd < 4e-4 and not e.machAxis and not e.reDependent, "airfoil " .. i .. " sampled within tolerance")
		m = m2 -- (the twin flies the tighter table)
		check(name, t:set_airfoil_model(ht, m) == true and t:get_airfoil_info(ht).model.type == "table", "airfoil " .. i .. " of the twin is a table")
		-- the twin's table against the original's callback at random points
		local worst = 0
		for k = 1, 2000 do
			local a, M = (math.random() * 2 - 1) * math.pi, math.random() * 6
			local l0, m0, d0 = v:eval_airfoil(h, a, M)
			local l1, m1, d1 = t:eval_airfoil(ht, a, M)
			worst = math.max(worst, math.abs(l1 - l0), 10 * math.abs(m1 - m0), math.abs(d1 - d0))
		end
		check(name, worst < 5e-5, string.format("airfoil %d: twin follows the callback (worst %.1e)", i, worst))
	end
end

local function state(v)
	return { h = height(v), v = v:get_airspeed(), aoa = math.deg(v:get_aoa()), pitch = math.deg(v:get_pitch()) }
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	math.randomseed(11)
	local V = {}
	for _, n in ipairs({ "DG_A", "DG_B", "DG_T", "PB_A", "PB_B", "PB_T" }) do V[n] = vessel.get_interface(n) end

	lua_api_checks(V.DG_A)
	make_twin("DG", V.DG_A, V.DG_T)
	make_twin("PB", V.PB_A, V.PB_T)

	local rot = {}
	for _, n in ipairs({ "DG_A", "DG_B", "DG_T" }) do rot[n] = launch(V[n], 3000, 150, 0, 4) end
	for _, n in ipairs({ "PB_A", "PB_B", "PB_T" }) do rot[n] = launch(V[n], 3000, 80, 0, 2) end
	proc.wait_frames(1)
	for n, r in pairs(rot) do V[n]:set_rotationmatrix(r) end

	local diff = { DG = { ctl = {}, twin = {} }, PB = { ctl = {}, twin = {} } }
	local t0 = oapi.get_simtime()
	local T = 20
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		for _, c in ipairs({ "DG", "PB" }) do
			local a, b, t = state(V[c .. "_A"]), state(V[c .. "_B"]), state(V[c .. "_T"])
			if os.getenv("AERO_TRACE") then
				log(string.format("TR %s %.2f A h %.1f v %.2f aoa %.2f pitch %.2f | B h %.1f v %.2f aoa %.2f | T h %.1f v %.2f aoa %.2f", c, oapi.get_simtime() - t0, a.h, a.v, a.aoa, a.pitch, b.h, b.v, b.aoa, t.h, t.v, t.aoa))
			end
			for k, _ in pairs(a) do
				diff[c].ctl[k] = math.max(diff[c].ctl[k] or 0, math.abs(b[k] - a[k]))
				diff[c].twin[k] = math.max(diff[c].twin[k] or 0, math.abs(t[k] - a[k]))
			end
		end
	end
	local tol = { h = 1.0, v = 0.2, aoa = 0.2, pitch = 0.2 }
	for _, c in ipairs({ "DG", "PB" }) do
		local a = state(V[c .. "_A"])
		log(string.format("%s after %d s: height %.0f m, airspeed %.1f m/s, aoa %.1f, pitch %.1f deg", c, T, a.h, a.v, a.aoa, a.pitch))
		for _, k in ipairs({ "h", "v", "aoa", "pitch" }) do
			local d, e = diff[c].twin[k], diff[c].ctl[k]
			check(c, d <= math.max(2 * e, tol[k]), string.format("%s: table twin within %.3g of the original (control pair %.3g)", k, d, e))
		end
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
