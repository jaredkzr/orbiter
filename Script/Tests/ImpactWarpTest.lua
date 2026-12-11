-- Impacts under high time acceleration (Scenarios/Tests/ImpactWarpTest.scn):
-- vessels hitting the Moon in long steps are set down and landed, quickly
-- and without their states going bad. With the damage model on, a vessel
-- is destroyed where it hits (its wreck on the ground, at rest), and a
-- docked pair comes apart and both are destroyed.

local failed = false
local function log(s) oapi.write_log("ImpactWarpTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function sub(a, b) return {x = a.x - b.x, y = a.y - b.y, z = a.z - b.z} end
local function len(a) return math.sqrt(a.x * a.x + a.y * a.y + a.z * a.z) end

local moon

local function state(name)
	local v = vessel.get_interface(name)
	local r = len(sub(v:get_globalpos(), oapi.get_globalpos(moon)))
	return v, r - oapi.get_size(moon), v:get_flightstatus()
end

local function run(name, warp, simt, wallmax)
	local t0, w0 = oapi.get_simtime(), oapi.get_systime()
	oapi.set_tacc(warp)
	local bad = false
	while oapi.get_simtime() - t0 < simt and oapi.get_systime() - w0 < wallmax do
		proc.wait_frames(1)
		local _, alt = state(name)
		if alt ~= alt then bad = true; break end
		local _, _, st = state(name)
		if st % 2 == 1 then break end -- (landed; docked: 3)
	end
	oapi.set_tacc(1)
	proc.wait_frames(3)
	local v, alt, st = state(name)
	local vr = len(sub(v:get_globalvel(), oapi.get_globalvel(moon)))
	log(string.format("%s at %gx: status %d, altitude %.3f km, %.1f m/s, %.1f s wall", name, warp, st, alt / 1000, vr, oapi.get_systime() - w0))
	return not bad and alt == alt, st, alt, vr, oapi.get_systime() - w0
end

-- landed (status 1); with the damage model on, destroyed (its core lost: a
-- ghost following its wreck) where it hit
local function down(name, s)
	local v = vessel.get_interface(name)
	if v:get_damagemodel() ~= 0 then return v:get_partinfo(0).flags % 2 == 1, "destroyed" end
	return s == 1, "landed"
end

local function main()
	proc.wait_frames(2)
	moon = oapi.get_objhandle("Moon")

	-- 1. from rest 1,000 km up, at 1,000x (20 s steps; ~1.4 km/s at the
	-- ground), carrying a payload (LOAD, attached on its back)
	local v = vessel.get_interface("FALL")
	local load = vessel.get_interface("LOAD")
	local hp = v:create_attachment(false, {x = 0, y = 2.5, z = 0}, {x = 0, y = 1, z = 0}, {x = 0, y = 0, z = 1}, "LOAD")
	local hc = load:create_attachment(true, {x = 0, y = -1.5, z = 0}, {x = 0, y = -1, z = 0}, {x = 0, y = 0, z = 1}, "LOAD")
	check("payload", v:attach_child(load:get_handle(), hp, hc) and v:get_attachmentstatus(hp) ~= nil, "attached")
	local st = v:get_status(2)
	st.status = 0; st.rbody = moon
	st.rpos = {x = 1738e3 + 1000e3, y = 0, z = 0}; st.rvel = {x = 0, y = 0, z = 0}
	v:defset_status(st)
	proc.wait_frames(5)
	local ok, s, alt, vr, wall = run("FALL", 1000, 4000, 60)
	-- (landed: on the terrain, the Moon's surface within +-10 km of its mean radius)
	local d, what = down("FALL", s)
	check("fall", ok and d and math.abs(alt) < 11e3 and vr < 10 and wall < 20,
		string.format("%s at %.3f km, %.1f m/s, %.1f s", what, alt / 1000, vr, wall))
	-- (its payload: destroyed with it, let go; else carried down with it)
	if v:get_damagemodel() ~= 0 then
		local ld = load:get_partinfo(0).flags % 2 == 1
		check("payload down", ld and v:get_attachmentstatus(hp) == nil, string.format("let go (%s) and destroyed (%s)", tostring(v:get_attachmentstatus(hp) == nil), tostring(ld)))
	else
		local _, la = state("LOAD")
		check("payload down", v:get_attachmentstatus(hp) ~= nil and math.abs(la) < 11e3, string.format("carried down, at %.3f km", la / 1000))
	end

	-- 2. an orbit through the ground, at 10,000x (stabilised steps of 200 s)
	ok, s, alt, vr, wall = run("DIVE", 10000, 20000, 60)
	d, what = down("DIVE", s)
	check("dive", ok and d and math.abs(alt) < 11e3 and vr < 10 and wall < 20,
		string.format("%s at %.3f km, %.1f m/s, %.1f s", what, alt / 1000, vr, wall))

	-- 3. a docked pair (a supervessel) on an orbit through the ground, at
	-- 1,000x: the group is set down where it hits, as it is; with the
	-- damage model on, it comes apart at its dock and each vessel is
	-- destroyed there (StackBreak.h)
	ok, s, alt, vr, wall = run("PAIRA", 1000, 20000, 60)
	local pb, altb, sb = state("PAIRB")
	local pa = vessel.get_interface("PAIRA")
	if pa:get_damagemodel() ~= 0 then
		local da, db = pa:get_partinfo(0).flags % 2 == 1, pb:get_partinfo(0).flags % 2 == 1
		local docked = pa:get_dockstatus(pa:get_dockhandle(0)) ~= nil
		check("pair", ok and da and db and not docked and math.abs(alt) < 11e3 and math.abs(altb) < 11e3 and vr < 10 and wall < 20,
			string.format("torn apart (%s) and destroyed (%s, %s) at %.3f and %.3f km, %.1f m/s, %.1f s",
				tostring(not docked), tostring(da), tostring(db), alt / 1000, altb / 1000, vr, wall))
	else
		check("pair", ok and s == 3 and sb == 3 and math.abs(alt) < 11e3 and math.abs(altb) < 11e3 and vr < 10 and wall < 20,
			string.format("landed at %.3f and %.3f km, %.1f m/s, %.1f s", alt / 1000, altb / 1000, vr, wall))
	end

	-- 4. the high orbit is undisturbed
	local _, ahigh, shigh = state("HIGH")
	check("high", shigh == 0 and ahigh > 1200e3, string.format("in orbit at %.0f km", ahigh / 1000))

	oapi.exit(failed and 1 or 0)
end

main()
