-- Joint breakup (Scenarios/Tests/JointBreakupTest.scn, run with
-- ORBITER_DAMAGE=1): a vessel breaks only at its overloaded joints - the
-- parts that took a blow break off and the rest flies on - and breaks up
-- entirely only when its core fails.

local failed = false

local function log(s)
	oapi.write_log("JointBreakupTest: " .. s)
end

local function check(name, cond, msg)
	if cond then
		log("PASS " .. name .. " " .. msg)
	else
		log("FAIL " .. name .. " " .. msg)
		failed = true
	end
end

local earth = oapi.get_objhandle("Earth")
local function gpos(v) return oapi.get_globalpos(v:get_handle()) end
local function up(v) return vec.unit(vec.sub(gpos(v), oapi.get_globalpos(earth))) end
local function wait(t)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < t do proc.wait_frames(1) end
end
local function islost(v, i) return v:get_partinfo(i).flags % 2 == 1 end
local function lostparts(v)
	local l = {}
	for i = 1, v:get_partcount() - 1 do if islost(v, i) then l[#l + 1] = v:get_partinfo(i).name end end
	return l
end
-- (a destroyed vessel is deleted, or kept as a ghost while the instant
-- replay shows it: its core part lost)
local function exists(name)
	local h = oapi.get_objhandle(name)
	return h ~= nil and vessel.get_interface(name):get_partinfo(0).flags % 2 == 0
end
-- (a direction of v's frame, global)
local function dir(v, d) return vec.sub(v:local2global(d), gpos(v)) end
local function rotation(x, y, z)
	return {m11=x.x, m12=y.x, m13=z.x, m21=x.y, m22=y.y, m23=z.y, m31=x.z, m32=y.z, m33=z.z}
end
local function arot(R) return {x=math.atan2(R.m23, R.m33), y=-math.asin(R.m13), z=math.atan2(R.m12, R.m11)} end

-- vessels set going: each e.v placed by e.place (st, R) - its state
-- changed, its rotation matrix returned
local function set(list)
	local rot = {}
	for i, e in ipairs(list) do
		local st = e.v:get_status(2)
		st.vrot = {x=0, y=0, z=0}
		st.status = 0
		rot[i] = e.place(st)
		st.arot = arot(rot[i])
		e.v:defset_status(st)
	end
	proc.wait_frames(1)
	for i, e in ipairs(list) do e.v:set_rotationmatrix(rot[i]) end
	proc.wait_frames(1)
end
-- on the ground: alt [m] up, speed [m/s] forward, vs [m/s] vertical;
-- level with the horizon, pitched up by pitch [deg]
local function airborne(v, alt, speed, vs, pitch)
	return {v=v, place=function(st)
		local u = up(v)
		local x = dir(v, {x=1, y=0, z=0})
		x = vec.unit(vec.sub(x, vec.mul(u, vec.dotp(x, u))))
		local z = vec.crossp(x, u) -- (forward, level: the frame is left-handed)
		if vec.dotp(z, dir(v, {x=0, y=0, z=1})) < 0 then z = vec.mul(z, -1) end
		local y = u
		local p = math.rad(pitch or 0)
		z, y = vec.add(vec.mul(z, math.cos(p)), vec.mul(y, math.sin(p))), vec.sub(vec.mul(y, math.cos(p)), vec.mul(z, math.sin(p)))
		st.rpos = vec.add(st.rpos, vec.mul(u, alt))
		st.rvel = vec.add(st.rvel, vec.add(vec.mul(z, speed), vec.mul(u, vs)))
		return rotation(x, y, z)
	end}
end
-- in orbit, beside ref: at ofs in ref's frame, its axes x, y, z given in
-- ref's frame, moving at dv relative to it (ref's frame)
local function beside(v, ref, ofs, x, y, z, dv)
	return {v=v, place=function(st)
		local rs = ref:get_status(2)
		st.rbody = rs.rbody
		st.rpos = vec.add(rs.rpos, dir(ref, ofs))
		st.rvel = vec.add(rs.rvel, dir(ref, dv))
		return rotation(dir(ref, x), dir(ref, y), dir(ref, z))
	end}
end

-- the momentum of vessels (by name) and the debris broken off them,
-- and their mass
local function momentum(names)
	local P, M = {x=0, y=0, z=0}, 0
	local src = {}
	for _, n in ipairs(names) do
		src[n] = true
		local h = oapi.get_objhandle(n)
		if h then
			local m = vessel.get_interface(n):get_mass()
			if exists(n) then P = vec.add(P, vec.mul(oapi.get_globalvel(h), m)); M = M + m end
		end
	end
	for i = 0, oapi.get_debriscount() - 1 do
		local h = oapi.get_debris(i)
		local d = h and oapi.get_debrisinfo(h)
		if d and src[d.source] and not d.hidden then
			P = vec.add(P, vec.mul(oapi.get_globalvel(h), d.mass)); M = M + d.mass
		end
	end
	return P, M
end

local function main()
	proc.wait_frames(2)
	local gear, dive = vessel.get_interface("GEAR"), vessel.get_interface("DIVE")
	local hit, bump, ref = vessel.get_interface("HIT"), vessel.get_interface("BUMP"), vessel.get_interface("REF")
	local meeta, meetb = vessel.get_interface("MEETA"), vessel.get_interface("MEETB")
	local X, Y, Z = {x=1, y=0, z=0}, {x=0, y=1, z=0}, {x=0, y=0, z=1}
	local mX, mZ = {x=-1, y=0, z=0}, {x=0, y=0, z=-1}
	-- (the parts of the stock Delta-glider's structure that matter here)
	local gearL, gearR = gear:get_partat({x=-3.5, y=-2.57, z=-1}), gear:get_partat({x=3.5, y=-2.57, z=-1})
	local upper, aft = gear:get_partat({x=0, y=1.0, z=-0.1}), gear:get_partat({x=0, y=0.3, z=-5.6})
	local root = hit:get_partat({x=-5.1, y=-0.4, z=-0.3})
	local nose = bump:get_partat({x=0, y=-0.2, z=7.9})
	log(string.format("parts: gear %s, %s; kept %s, %s; struck %s; nose %s", gear:get_partinfo(gearL).name, gear:get_partinfo(gearR).name,
		gear:get_partinfo(upper).name, gear:get_partinfo(aft).name, hit:get_partinfo(root).name, bump:get_partinfo(nose).name))

	set({airborne(gear, 0.3, 0, -16), airborne(dive, 25, 160, 0, -30),
		-- (its nose at the left wing root, coming from the left at 10 m/s)
		beside(bump, hit, {x=-19.5, y=0, z=-0.3}, mZ, Y, X, {x=10, y=0, z=0}),
		beside(ref, hit, {x=0, y=100, z=0}, X, Y, Z, {x=0, y=0, z=0}),
		-- (nose to nose, closing at 120 m/s)
		beside(meetb, meeta, {x=0, y=0, z=40}, mX, Y, mZ, {x=0, y=0, z=-120})})
	local names = {"HIT", "BUMP"}
	local P0, M0 = momentum(names)
	local vr0 = oapi.get_globalvel(ref:get_handle())
	local ndeb0 = oapi.get_debriscount()
	wait(3)
	local P1, M1 = momentum(names)
	local vr1 = oapi.get_globalvel(ref:get_handle())
	wait(5)

	-- a hard landing on the gear: the parts that struck the ground break off
	local gl = lostparts(gear)
	log(string.format("GEAR: %s, %d parts lost: %s", exists("GEAR") and "flies on" or "destroyed", #gl, table.concat(gl, ", ")))
	check("GEAR", exists("GEAR"), "survives a landing on its gear at 16 m/s")
	check("GEAR", exists("GEAR") and islost(gear, gearL) and islost(gear, gearR), "loses the sections its main gear hangs from")
	check("GEAR", exists("GEAR") and not islost(gear, upper) and not islost(gear, aft), "keeps the parts that did not strike the ground")

	-- a blow in orbit: the section struck breaks off, and the striker's nose
	local hl, bl = exists("HIT") and lostparts(hit) or {}, exists("BUMP") and lostparts(bump) or {}
	log(string.format("HIT: %s, lost %s; BUMP: %s, lost %s", exists("HIT") and "flies on" or "destroyed", table.concat(hl, ", "),
		exists("BUMP") and "flies on" or "destroyed", table.concat(bl, ", ")))
	check("HIT", exists("HIT") and islost(hit, root) and #hl == 1, "struck at the wing root at 10 m/s, loses that section alone")
	check("BUMP", exists("BUMP") and #bl <= 1 and (#bl == 0 or islost(bump, nose)), "the striker loses its nose at most")
	-- (all fall alike: momentum relative to the free fall of REF beside them)
	local dP = vec.sub(vec.sub(P1, P0), vec.mul(vec.sub(vr1, vr0), M0))
	local scale = bump:get_mass() * 10
	log(string.format("momentum: change %.1f kg m/s (of %.0f), mass %.1f -> %.1f kg", vec.length(dP), scale, M0, M1))
	check("BUMP", oapi.get_debriscount() > ndeb0 and math.abs(M1 - M0) < 1e-6 * M0, "mass conserved in the pieces")
	check("BUMP", vec.length(dP) < 0.01 * scale, "momentum conserved")

	-- hard impacts: the core fails
	check("DIVE", not exists("DIVE"), "breaks up diving into the ground at 160 m/s")
	check("MEET", not exists("MEETA") and not exists("MEETB"), "two meeting head-on at 120 m/s both break up")
end

-- (a script error ends the session too, as a failure)
local ok, err = xpcall(main, debug.traceback)
if not ok then
	log("ERROR " .. tostring(err))
	failed = true
end
oapi.exit(failed and 1 or 0)
