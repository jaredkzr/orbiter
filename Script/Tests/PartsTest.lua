-- A vessel built from parts (Scenarios/Tests/PartsTest.scn). Run with
-- ORBITER_DAMAGE=1. Writes Scenarios/Tests/PartsRoundtrip.scn and
-- Script/Tests/PartsRoundtrip_expect.lua (build tree) for PartsLoadTest.

local failed = false
local function log(s) oapi.write_log("PartsTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function parts(v)
	local p = {}
	for i = 0, v:get_partcount() - 1 do
		local q = v:get_partinfo(i)
		q.index = i
		p[q.name] = q
		p[i] = q
	end
	return p
end

local function det(m)
	return m.m11 * (m.m22 * m.m33 - m.m23 * m.m32) - m.m12 * (m.m21 * m.m33 - m.m23 * m.m31) + m.m13 * (m.m21 * m.m32 - m.m22 * m.m31)
end

local met0
local function main()
	met0 = oapi.get_simtime()
	proc.wait_frames(2)
	local a, b, c = vessel.get_interface("A"), vessel.get_interface("B"), vessel.get_interface("C")

	-- ---- the structure is the part tree
	local p = parts(a)
	check("structure", a:get_partcount() == 7, string.format("%d parts (the definition's 7)", a:get_partcount()))
	local want = { core = 600, tank = 300, pod_r = 100, pod_l = 100, probe_r = 20, probe_l = 20, fin = 30 }
	for n, m in pairs(want) do
		check("structure", p[n] ~= nil and math.abs(p[n].mass - m) < 1e-6 and p[n].nhull > 0,
			string.format("part %s: %s kg, %s hulls", n, p[n] and string.format("%.3f", p[n].mass) or "-", p[n] and p[n].nhull or "-"))
	end
	check("structure", p.core.index == 0 and p.core.parent == -1, "the root part is core")
	check("structure", p.probe_r.parent == p.pod_r.index and p.probe_l.parent == p.pod_l.index and p.pod_r.parent == 0 and p.fin.parent == 0,
		"probes hang from their pods, pods and fin from the core")
	check("structure", math.abs(p.pod_r.cg.x + p.pod_l.cg.x) < 1e-3 and math.abs(p.pod_r.cg.y - p.pod_l.cg.y) < 1e-6
		and math.abs(p.pod_r.cg.z - p.pod_l.cg.z) < 1e-6, string.format("the pods mirror each other (cg x %.4f, %.4f)", p.pod_r.cg.x, p.pod_l.cg.x))
	check("structure", math.abs(p.pod_r.strength - 400) < 1e-6 and math.abs(p.pod_l.strength - 400) < 1e-6,
		string.format("the pods' joints have the definition's strength (%.1f, %.1f N)", p.pod_r.strength, p.pod_l.strength))
	for _, n in ipairs({"pod_r", "pod_l", "probe_r", "probe_l", "fin"}) do
		local at = a:get_partat(p[n].cg)
		check("structure", at == p[n].index, string.format("the part at %s's centre of gravity is %s", n, p[at] and p[at].name or tostring(at)))
	end
	check("mass", math.abs(a:get_emptymass() - 1170) < 1e-6, string.format("empty mass %.3f kg (the parts' sum)", a:get_emptymass()))
	-- (meshes: core, tank, pod_r, pod_l, probe_r, probe_l, fin)
	local ofs, lin = a:get_meshtransform(2)
	local ofs3, lin3 = a:get_meshtransform(3)
	local s2 = lin and det(lin) or 0
	check("mesh", lin ~= nil and math.abs(s2 - 0.064) < 1e-9 and lin3 ~= nil and math.abs(det(lin3) + 0.064) < 1e-9,
		string.format("pod_r's mesh turned and scaled 0.4 (det %.4f), pod_l's mirrored (det %.4f)", s2, lin3 and det(lin3) or 0))
	check("mesh", lin ~= nil and math.abs(lin.m13 - 0.4) < 1e-9 and math.abs(lin.m31 + 0.4) < 1e-9,
		"pod_r's nose (mesh +z) points out to +x")

	-- a single-mesh definition: the automatic parts, as its C++ module's
	local pd, pc = vessel.get_interface("PBD"), vessel.get_interface("PBC")
	local same = pd:get_partcount() == pc:get_partcount()
	if same then
		for i = 0, pd:get_partcount() - 1 do
			local x, y = pd:get_partinfo(i), pc:get_partinfo(i)
			if x.name ~= y.name or math.abs(x.mass - y.mass) > 1e-6 then same = false end
		end
	end
	check("single", same and pd:get_partcount() > 1, string.format("ShuttlePBDef has the ShuttlePB's %d automatic parts", pc:get_partcount()))

	-- ---- per-part collision: none, given hulls (a definition written here)
	os.execute("mkdir -p TestVessels/PartsCollideTest")
	local f = io.open("TestVessels/PartsCollideTest/vessel.def", "w")
	f:write([==[{ "format": 1, "class": "PartsCollideTest", "meta": {"description": "Written by Script/Tests/PartsTest.lua"}, "size": 4,
	  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [2, 2, 1]},
	             {"id": "ghost", "parent": "core", "mesh": "Cyl", "pos": [3, 0, 0], "mass": 50, "inertia": "auto", "collision": "none"},
	             {"id": "box", "parent": "core", "mesh": "Cyl", "pos": [-3, 0, 0], "rot": [0, 0, 90], "mass": 50, "inertia": "auto",
	              "collision": {"hulls": [ [[-1, 0, -1], [1, 0, -1], [-1, 1, -1], [1, 1, -1], [-1, 0, 1], [1, 0, 1], [-1, 1, 1], [1, 1, 1]] ]},
	              "drag": {"cw": 1, "area": 2}} ] }
]==])
	f:close()
	local sk = a:get_status(1)
	sk.rpos = vec.add(sk.rpos, {x = 0, y = 3000, z = 0}) -- (well away from the others)
	local hk = oapi.create_vessel("K", "PartsCollideTest", sk)
	check("collision", hk ~= nil, "PartsCollideTest created from the written definition")
	if hk then
		local k = vessel.get_interface(hk)
		local kp = parts(k)
		local nh = 0
		for i = 0, k:get_partcount() - 1 do nh = nh + kp[i].nhull end
		check("collision", kp.ghost ~= nil and kp.ghost.nhull == 0 and kp.box ~= nil and kp.box.nhull == 1 and nh == k:get_collisionhullcount(),
			string.format("\"none\": %s hulls, given: %s hull (of %d)", kp.ghost and kp.ghost.nhull or "-", kp.box and kp.box.nhull or "-", k:get_collisionhullcount()))
		-- (its "auto" centre of gravity: the given hull's centroid, turned with the part)
		check("collision", kp.box ~= nil and kp.box.cg.x < kp.core.cg.x - 2, string.format("the given hull's part on its side (cg x %.2f)", kp.box and kp.box.cg.x or 0))
		oapi.del_vessel(hk)
		proc.wait_frames(1)
	end

	-- ---- another vessel meets the fin's hulls: B let drift down onto A
	-- from 7 m above its fin, same attitude, at 0.3 m/s
	local sa = a:get_status(2)
	local ga = a:get_globalpos()
	local function dir(v) return vec.sub(a:local2global(v), a:local2global({x = 0, y = 0, z = 0})) end
	local sb = b:get_status(2)
	sb.status = 0
	sb.rpos = vec.add(sa.rpos, vec.sub(a:local2global({x = 0, y = 10, z = -1.1}), ga))
	sb.rvel = vec.add(sa.rvel, dir({x = 0, y = -0.3, z = 0}))
	sb.arot = sa.arot
	sb.vrot = {x = 0, y = 0, z = 0}
	b:defset_status(sb)
	proc.wait_frames(2)
	local ymin, t0 = 1e9, oapi.get_simtime()
	while oapi.get_simtime() - t0 < 30 do
		proc.wait_frames(1)
		local l = a:global2local(b:get_globalpos())
		ymin = math.min(ymin, l.y)
	end
	-- (the fin's top: 2.86 m in the definition's frame, 2.96 about the CG;
	-- B's hulls reach 1.1 m below its CG; the hulls' skins 0.05 m each.
	-- Unrotated the fin would stop B at 3.6 m, unscaled at 5.9 m.)
	check("collision", ymin > 3.9 and ymin < 4.35, string.format("B stopped %.3f m above A's CG (the fin's hulls: about 4.1 m)", ymin))
	check("collision", not a:get_partinfo(p.fin.index).flags or a:get_partinfo(p.fin.index).flags % 2 == 0, "the fin holds")

	-- ---- C breaks at its declared joints: its pods (400 N) under thrust
	local cp = parts(c)
	local m0, f0 = c:get_mass(), c:get_totalpropellantmass()
	c:set_thrustergrouplevel(THGROUP.MAIN, 0.1) -- (1.5 m/s^2: the pods with their probes pull 175 N)
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 2 do proc.wait_frames(1) end
	local lost = 0
	for i = 0, c:get_partcount() - 1 do lost = lost + c:get_partinfo(i).flags % 2 end
	check("break", lost == 0, "gentle thrust: nothing lost")
	c:set_thrustergrouplevel(THGROUP.MAIN, 1.0) -- (15 m/s^2: 1750 N)
	t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < 1 do proc.wait_frames(1) end
	c:set_thrustergrouplevel(THGROUP.MAIN, 0)
	proc.wait_frames(2)
	local lostNames = {}
	local flags = {}
	for i = 0, c:get_partcount() - 1 do
		local q = c:get_partinfo(i)
		flags[#flags + 1] = q.flags % 2
		if q.flags % 2 == 1 then lostNames[#lostNames + 1] = q.name end
	end
	table.sort(lostNames)
	check("break", table.concat(lostNames, " ") == "pod_l pod_r probe_l probe_r",
		"full thrust: the pods are lost with their probes (lost: " .. table.concat(lostNames, " ") .. ")")
	local pieces = {}
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		if d.source == "C" then pieces[#pieces + 1] = d end
	end
	table.sort(pieces, function (x, y) return x.name < y.name end)
	check("break", #pieces == 2 and math.abs(pieces[1].mass - 120) < 1e-6 and math.abs(pieces[2].mass - 120) < 1e-6,
		string.format("two pieces of 120 kg (%d: %s)", #pieces, #pieces > 0 and string.format("%s %.3f kg", pieces[1].name, pieces[1].mass) or ""))
	local fuel = f0 - c:get_totalpropellantmass()
	check("break", math.abs(m0 - fuel - 240 - c:get_mass()) < 1e-3, string.format("C's mass %.3f kg: %.3f less the pieces and %.3f kg burned", c:get_mass(), m0, fuel))

	-- ---- [m0] elements in a part's frame: placed with the part, and they stop with it
	local jr, jl = a:get_thrusterhandle(1), a:get_thrusterhandle(2)
	local cg = a:get_meshtransform(0) -- (core's mesh is at the design origin: its offset is the design origin in the vessel frame)
	local pr = a:get_thrusterpos(jr)
	-- (pod_r's frame: [0, 0, -3.5] turned 90 deg about y, scaled 0.4, at [4.12, -0.76, 0]: [2.72, -0.76, 0])
	check("frames", math.abs(pr.x - (2.72 + cg.x)) < 1e-6 and math.abs(pr.y - (-0.76 + cg.y)) < 1e-6 and math.abs(pr.z - cg.z) < 1e-6,
		string.format("jet_r at %.3f %.3f %.3f in the vessel frame (pod_r's frame placed)", pr.x, pr.y, pr.z))
	local pl = a:get_thrusterpos(jl)
	check("frames", math.abs(pl.x + pr.x - 2 * cg.x) < 1e-6 and math.abs(pl.y - pr.y) < 1e-9, "jet_l the mirror image of jet_r")
	local function fire(v, lvl)
		v:set_thrusterlevel(v:get_thrusterhandle(1), lvl)
		v:set_thrusterlevel(v:get_thrusterhandle(2), lvl)
	end
	fire(a, 1)
	proc.wait_frames(3)
	local la = a:get_thrusterlevel(jr) + a:get_thrusterlevel(jl)
	fire(a, 0)
	check("frames", la > 1.99, string.format("A's pod jets fire (levels %.2f)", la))
	check("frames", a:get_channel("part:pod_r") == 1 and a:get_channel("part:probe_l") == 1, "A's parts attached (part: channels 1)")
	local fc = c:get_totalpropellantmass()
	fire(c, 1)
	proc.wait_frames(3)
	local lc = c:get_thrusterlevel(c:get_thrusterhandle(1)) + c:get_thrusterlevel(c:get_thrusterhandle(2))
	fire(c, 0)
	check("lost", lc == 0 and math.abs(c:get_totalpropellantmass() - fc) < 1e-9,
		string.format("C's pod jets, on its lost pods, stop: levels %.2f, %.4f kg burned", lc, fc - c:get_totalpropellantmass()))
	check("lost", c:get_channel("part:pod_r") == 0 and c:get_channel("part:probe_l") == 0 and c:get_channel("part:core") == 1,
		string.format("part: channels (pod_r %s, probe_l %s, core %s)", tostring(c:get_channel("part:pod_r")), tostring(c:get_channel("part:probe_l")), tostring(c:get_channel("part:core"))))
	-- (the new read-only channels: an orbit about 400 km up)
	local pe, ap, met = c:get_channel("periapsis"), c:get_channel("apoapsis"), c:get_channel("met")
	check("channels", pe > 330e3 and pe < 410e3 and ap >= pe - 1 and ap > 390e3 and ap < 440e3, -- (osculating: the Earth is not round)
		string.format("periapsis %.0f m, apoapsis %.0f m", pe, ap))
	check("channels", met > 3 and math.abs(met - (oapi.get_simtime() - met0)) < 0.5, string.format("met %.2f s (in flight from the start)", met))
	check("channels", c:get_channel("dv") > 0 and math.abs(c:get_channel("loadz")) < 0.01, string.format("dv %.1f m/s, coasting: loadz %.4f g", c:get_channel("dv"), c:get_channel("loadz")))

	-- ---- saved: the lost parts by id, for PartsLoadTest
	local e = io.open("Script/Tests/PartsRoundtrip_expect.lua", "w")
	e:write(string.format("return { mass = %.6f, met = %.3f, lost = %q, pieces = {", c:get_mass(), c:get_channel("met"), table.concat(flags, "")))
	for _, d in ipairs(pieces) do e:write(string.format(" {name = %q, mass = %.6f},", d.name, d.mass)) end
	e:write(" } }\n")
	e:close()
	check("save", oapi.savescenario("Tests/PartsRoundtrip", "Saved by PartsTest"), "scenario saved")
	local fn = "Scenarios/Tests/PartsRoundtrip.scn"
	local fi = io.open(fn)
	local s = fi:read("*a")
	fi:close()
	local n
	s, n = s:gsub("Script Tests/PartsTest", "Script Tests/PartsLoadTest")
	local fo = io.open(fn, "w")
	fo:write(s)
	fo:close()
	check("save", n == 1 and s:find("PART_LOST pod_r") and s:find("PART_LOST probe_l") and not s:find("  DAMAGE "),
		"the lost parts by id (PART_LOST), not by index")
	check("save", s:find("BEGIN_DEBRIS") and s:find("GROUP [^\n]* L ") ~= nil, "the pieces' groups with their meshes' transforms")
	check("save", s:find("  MET %d") ~= nil, "the mission elapsed time saved (MET)")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
