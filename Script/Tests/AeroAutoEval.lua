-- Automatic aerodynamics from shape, evaluated (Tests/Aero/AutoEval.scn):
-- each stock vessel (_S) against a twin (_X) whose airfoils, cross
-- sections and rotational damping come from VESSEL::GetAutoAero. Prints:
--   AUTO   the derived parameters next to the stock ones
--   POLAR  lift, drag and pitch moment over angle of attack (and side force
--          and yaw moment over slip), both models, and their key numbers
--   FLIGHT glide and approach (angle of attack held by the elevator) and an
--          uncontrolled reentry at 40 deg, side by side
-- An evaluation, not a pass/fail test (it always exits 0 unless it breaks).

local function log(s) oapi.write_log("AeroAutoEval: " .. s) end
local earth, R
local function height(v) return oapi.global_to_equ(earth, v:get_globalpos()).rad - R end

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
	local vground = 2 * math.pi / 86164.1 * (R + alt) * math.cos(e.lat)
	st.rvel = vec.add(vec.mul(east, vground), vec.mul(path, speed))
	local Rg = {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
	st.arot = {x=math.atan2(Rg.m23, Rg.m33), y=-math.asin(Rg.m13), z=math.atan2(Rg.m12, Rg.m11)}
	v:defset_status(st)
	return Rg
end

local function vstr(v) return string.format("(%.2f %.2f %.2f)", v.x, v.y, v.z) end

-- replace a vessel's two airfoils (0: vertical, 1: horizontal, as in all
-- three stock vessels) by the automatic ones, keeping their handles (the
-- modules edit them), and its cross sections and damping
local function apply_auto(v, aa)
	for i = 0, v:get_airfoil_count() - 1 do
		local h = v:get_airfoil(i)
		local info = v:get_airfoil_info(h)
		local w = info.align == LIFT.VERTICAL and aa.wing or aa.fin
		v:edit_airfoil(h, 0x1D, w.ref, nil, w.c, w.S, w.A)
		assert(v:set_airfoil_model(h, w.model))
	end
	v:set_crosssections(aa.cs)
	v:set_rotdrag(aa.rotdrag)
end

-- total aerodynamic coefficients x area (per dynamic pressure) at angle of
-- attack a (deg, no slip) or slip b (deg, no angle of attack), as
-- Vessel::UpdateAerodynamicForces sums them: lift, drag, pitch moment
-- (Amom.x; < 0 nose down), side force, yaw moment (Amom.y)
local function coeffs(v, M, a, b)
	local L, D, Mx, Y, N = 0, 0, 0, 0, 0
	local ar, br = math.rad(a or 0), math.rad(b or 0)
	for i = 0, v:get_airfoil_count() - 1 do
		local h = v:get_airfoil(i)
		local f = v:get_airfoil_info(h)
		if f.align == LIFT.VERTICAL then
			local cl, cm, cd = v:eval_airfoil(h, ar, M)
			L = L + cl * f.S; D = D + cd * f.S
			-- force in the vessel frame: lift along (0, cos a, sin a), drag along (sin b, sin a, -cos a cos b) (small slip)
			local Fy = (cl * math.cos(ar) + cd * math.sin(ar)) * f.S
			local Fx = cd * math.sin(br) * f.S
			Mx = Mx + Fy * f.ref.z + cm * f.S * f.c
			N = N - Fx * f.ref.z
		else
			local cl, cm, cd = v:eval_airfoil(h, br, M)
			D = D + cd * f.S
			Y = Y + cl * f.S
			local Fx = (cl * math.cos(br) + cd * math.sin(br)) * f.S
			N = N - Fx * f.ref.z + cm * f.S * f.c
			local Fy = cd * math.sin(ar) * f.S
			Mx = Mx + Fy * f.ref.z
		end
	end
	return L, D, Mx, Y, N
end

local function polar_summary(name, v)
	local M = 0.3
	local rows = {}
	for a = -10, 90 do
		local L, D, Mx = coeffs(v, M, a, 0)
		rows[#rows + 1] = { a = a, L = L, D = D, Mx = Mx }
	end
	local function at(a) for _, r in ipairs(rows) do if r.a == a then return r end end end
	local r0, r5 = at(0), at(5)
	local CLa = (r5.L - r0.L) / math.rad(5)
	local Cma = (r5.Mx - r0.Mx) / math.rad(5)
	local Lmax, aLmax, LDmax, aLD = -1e9, 0, -1e9, 0
	for _, r in ipairs(rows) do
		if r.a <= 60 and r.L > Lmax then Lmax, aLmax = r.L, r.a end
		if r.a >= 0 and r.D > 0 and r.L / r.D > LDmax then LDmax, aLD = r.L / r.D, r.a end
	end
	-- trim: the first angle (from -10) where the pitch moment changes sign downward
	local trim = "none"
	for i = 2, #rows do
		if rows[i - 1].Mx >= 0 and rows[i].Mx < 0 then trim = string.format("%d", rows[i].a); break end
	end
	local r40 = at(40)
	local L5, D5 = coeffs(v, 5.0, 40, 0)
	local _, _, _, Y5, N5 = coeffs(v, M, 0, 5)
	local _, _, _, Y0, N0 = coeffs(v, M, 0, 0)
	local Yb, Nb = (Y5 - Y0) / math.rad(5), (N5 - N0) / math.rad(5)
	log(string.format("POLAR %s: L/q slope %.1f m2/rad, L/q max %.1f m2 at %d deg, D/q(0) %.2f m2, L/D max %.2f at %d deg, dMx/da %.1f m3/rad (neutral point %.2f m %s of CG), trim (elevator 0) %s deg, Mx(40) %.1f m3, hypersonic M5 a40: L/D %.2f D/q %.1f m2; slip: dY/db %.1f m2/rad, dN/db %.1f m3/rad",
		name, CLa, Lmax, aLmax, r0.D, LDmax, aLD, Cma, math.abs(Cma / CLa), (Cma < 0) and "aft" or "ahead", trim, r40.Mx, L5 / D5, D5, Yb, Nb))
	local s = {}
	for _, a in ipairs({ -10, 0, 5, 10, 15, 20, 25, 30, 40, 50, 60, 90 }) do
		local r = at(a)
		s[#s + 1] = string.format("%d:%.1f/%.2f/%.1f", a, r.L, r.D, r.Mx)
	end
	log("POLAR " .. name .. " a:L/D/Mx " .. table.concat(s, " "))
	return { CLa = CLa, Cma = Cma, LDmax = LDmax, aLD = aLD, D0 = r0.D, Lmax = Lmax, aLmax = aLmax }
end

-- hold angle of attack a (deg) with the elevator (PID; the wings stay
-- level by symmetry), for T s; statistics of the last 20 s
local function fly_hold(pairs_, a_t, T, label)
	local st = {}
	for _, v in ipairs(pairs_) do st[v] = { ie = 0, prev = nil, n = 0, sum = {}, sq = 0 } end
	local t0 = oapi.get_simtime()
	local tp = t0
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		local t = oapi.get_simtime()
		local dt = math.max(t - tp, 1e-3)
		tp = t
		for _, v in ipairs(pairs_) do
			local s = st[v]
			local a = math.deg(v:get_aoa())
			local e = a_t - a
			local da = s.prev and (a - s.prev) / dt or 0
			s.prev = a
			s.ie = math.max(-20, math.min(20, s.ie + e * dt))
			local u = 0.08 * e - 0.03 * da + 0.04 * s.ie
			u = math.max(-1, math.min(1, u))
			v:set_adclevel(AIRCTRL.ELEVATOR, u)
			if t - t0 > T - 20 then
				local hs = v:get_horizonairspeedvector()
				s.n = s.n + 1
				for k, x in pairs({ v = v:get_airspeed(), sink = -hs.y, horiz = math.sqrt(hs.x ^ 2 + hs.z ^ 2), u = u, a = a }) do s.sum[k] = (s.sum[k] or 0) + x end
				s.sq = s.sq + (a - a_t) ^ 2
				s.h = height(v)
			end
		end
	end
	for _, v in ipairs(pairs_) do
		local s = st[v]
		local m = {}
		for k, x in pairs(s.sum) do m[k] = x / math.max(s.n, 1) end
		log(string.format("FLIGHT %s %s: hold aoa %d: airspeed %.1f m/s, sink %.2f m/s, glide ratio %.2f, elevator %.3f, aoa %.2f (rms err %.2f) deg, height %.0f m",
			label, v:get_name(), a_t, m.v or 0, m.sink or 0, (m.horiz or 0) / math.max(m.sink or 1e-9, 1e-9), m.u or 0, m.a or 0, math.sqrt(s.sq / math.max(s.n, 1)), s.h or 0))
	end
end

-- uncontrolled from 40 deg: does the attitude hold?
local function fly_free(pairs_, T, label)
	local st = {}
	for _, v in ipairs(pairs_) do st[v] = { amin = 1e9, amax = -1e9, gmax = 0, marks = {} } ; v:set_adclevel(AIRCTRL.ELEVATOR, 0) end
	local t0 = oapi.get_simtime()
	local vprev = {}
	local tp = t0
	local nextmark = 15
	while oapi.get_simtime() - t0 < T do
		proc.wait_frames(1)
		local t = oapi.get_simtime()
		local dt = math.max(t - tp, 1e-3)
		tp = t
		for _, v in ipairs(pairs_) do
			local s = st[v]
			local a = math.deg(v:get_aoa())
			s.amin = math.min(s.amin, a); s.amax = math.max(s.amax, a)
			local spd = v:get_airspeed()
			if vprev[v] then s.gmax = math.max(s.gmax, (vprev[v] - spd) / dt / 9.81) end
			vprev[v] = spd
			if t - t0 >= nextmark then s.marks[#s.marks + 1] = string.format("%.0f", a) end
		end
		if t - t0 >= nextmark then nextmark = nextmark + 15 end
	end
	for _, v in ipairs(pairs_) do
		local s = st[v]
		log(string.format("FLIGHT %s %s: aoa every 15 s: %s; range %.0f..%.0f deg; peak decel %.1f g; now %.0f km, %.0f m/s",
			label, v:get_name(), table.concat(s.marks, " "), s.amin, s.amax, s.gmax, height(v) / 1000, v:get_airspeed()))
	end
end

local function main()
	proc.wait_frames(2)
	earth = oapi.get_objhandle("Earth"); R = oapi.get_size(earth)
	local V = {}
	for _, n in ipairs({ "DG_S", "DG_X", "PB_S", "PB_X", "AT_S", "AT_X" }) do V[n] = vessel.get_interface(n) end

	for _, c in ipairs({ "DG", "PB", "AT" }) do
		local s, x = V[c .. "_S"], V[c .. "_X"]
		local raw = x:get_autoaero(-1)
		-- (AERO_MARGIN: the stable margin flown, default the API's; < 0: the raw centres)
		local aa = x:get_autoaero(tonumber(os.getenv("AERO_MARGIN") or ""))
		for i = 0, s:get_airfoil_count() - 1 do
			local f = s:get_airfoil_info(s:get_airfoil(i))
			log(string.format("AUTO %s stock airfoil %d (%s): ref %s c %.2f S %.1f A %.2f", c, i, f.align == LIFT.VERTICAL and "vertical" or "horizontal", vstr(f.ref), f.c, f.S, f.A))
		end
		log(string.format("AUTO %s stock: cs %s rotdrag %s", c, vstr(s:get_crosssections()), vstr(s:get_rotdrag())))
		for _, k in ipairs({ "wing", "fin" }) do
			local w = aa[k]
			local m = w.model
			log(string.format("AUTO %s auto %s: ref %s (shape's AC %s) c %.2f S %.1f A %.2f; liftSlope %.2f /rad, stall %.1f deg, cd0 %.4f, cd90 %.2f, oswald %.2f, cpAft %.2f, wave %.3f",
				c, k, vstr(w.ref), vstr(w.ac), w.c, w.S, w.A, m.liftSlope, m.stallDeg, m.cd0, m.cd90, m.oswald, m.cpAft, m.wave.cd))
		end
		log(string.format("AUTO %s auto: cs %s rotdrag %s wetted %.0f m2 base %.1f m2", c, vstr(aa.cs), vstr(aa.rotdrag), aa.wetted, aa.base))
		polar_summary(c .. " stock", s)
		apply_auto(x, raw)
		polar_summary(c .. " auto raw", x)
		apply_auto(x, aa)
		polar_summary(c .. " auto", x)
	end

	local all = { V.DG_S, V.DG_X, V.PB_S, V.PB_X, V.AT_S, V.AT_X }
	for _, v in ipairs(all) do v:set_adcmode(7) end
	local function relaunch(alt, spd, dive, pitch)
		local rot = {}
		for _, c in ipairs({ "DG", "PB", "AT" }) do
			local sp = spd[c]
			for _, n in ipairs({ "_S", "_X" }) do rot[c .. n] = launch(V[c .. n], alt, sp, dive, pitch) end
		end
		proc.wait_frames(1)
		for n, r in pairs(rot) do V[n]:set_rotationmatrix(r) end
	end
	-- glide: 4 km, hold 6 deg; approach: 2 km, hold 10 deg (60 s each)
	relaunch(4000, { DG = 150, PB = 100, AT = 160 }, 0, 6)
	fly_hold(all, 6, 60, "glide")
	relaunch(2000, { DG = 110, PB = 90, AT = 130 }, 0, 10)
	fly_hold(all, 10, 60, "approach")
	-- reentry: 70 km, 7 km/s, 1 deg down, nose 40 deg above the path, no control
	relaunch(70000, { DG = 7000, PB = 7000, AT = 7000 }, 1, 39)
	fly_free(all, 150, "reentry")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)) end
oapi.exit(ok and 0 or 1)
