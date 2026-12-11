-- A vessel definition's state saved by id (Scenarios/Tests/VesselDefSaveTest.scn);
-- also: bad definitions are not fatal; mass from parts about their CG.

local failed = false
local function log(s) oapi.write_log("VesselDefSaveTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	local old = vessel.get_interface("OLD")
	local pbd = vessel.get_interface("PBD")
	-- the old index lines (at load, before any step)
	local lvl = old:get_propellantmass(old:get_propellanthandle(0)) / old:get_propellantmaxmass(old:get_propellanthandle(0))
	check("OLD", math.abs(lvl - 0.42) < 1e-6, string.format("PRPLEVEL 0:0.42 read (tank at %.6f)", lvl))
	local th = old:get_thrusterlevel(old:get_thrusterhandle(2))
	check("OLD", math.abs(th - 0.25) < 1e-6, string.format("THLEVEL 2:0.25 read (thruster rcs1 at %.4f)", th))
	old:set_thrusterlevel(old:get_thrusterhandle(2), 0)
	proc.wait_frames(2)

	-- bad definitions are not fatal: a syntax error (the vessel is made
	-- without its definition), a missing mesh (the vessel has none)
	os.execute("mkdir -p TestVessels/VdefBroken TestVessels/VdefNoMesh")
	local f = io.open("TestVessels/VdefBroken/vessel.def", "w")
	f:write('{ "format": 1, "class": "VdefBroken", "parts": [ {"id": "a", "mass": 1 ')
	f:close()
	f = io.open("TestVessels/VdefNoMesh/vessel.def", "w")
	f:write('{ "format": 1, "class": "VdefNoMesh", "size": 2, "parts": [ {"id": "a", "mesh": "NoSuchMesh", "mass": 100, "inertia": [1, 1, 1]} ] }\n')
	f:close()
	-- mass from parts, re-expressed about the centre of gravity: a 100 kg
	-- part at z = +2 and a 300 kg one at z = -2 have their CG at z = -1; a
	-- thruster at z = -5 (design) is at -4 about it, the first part's mesh
	-- (at +2) at +3, a dock at y = 1, z = -1 at y = 1, z = 0
	os.execute("mkdir -p TestVessels/VdefParts")
	f = io.open("TestVessels/VdefParts/vessel.def", "w")
	f:write([[{ "format": 1, "class": "VdefParts", "size": 3,
	  "parts": [ {"id": "a", "mesh": "ShuttlePB", "pos": [0, 0, 2], "mass": 100, "inertia": [1, 1, 1]},
	             {"id": "b", "parent": "a", "pos": [0, 0, -2], "mass": 300, "inertia": [1, 1, 1]} ],
	  "tanks": [ {"id": "t", "capacity": 10} ],
	  "thrusters": [ {"id": "m", "pos": [0, 0, -5], "dir": [0, 0, 1], "thrust": 100, "isp": 3000, "tank": "t"} ],
	  "docks": [ {"id": "d", "pos": [0, 1, -1], "dir": [0, 1, 0], "rot": [0, 0, 1]} ] }
]])
	f:close()
	for i, cls in ipairs({"VdefBroken", "VdefNoMesh", "VdefParts"}) do
		local st = old:get_status(1)
		st.rpos = vec.add(st.rpos, {x = 0, y = 2000 * i, z = 0})
		local h = oapi.create_vessel("X" .. i, cls, st)
		check(cls, h ~= nil, "a vessel is made (the errors are logged)")
		if cls == "VdefNoMesh" and h then
			local v = vessel.get_interface(h)
			check(cls, v:get_meshcount() == 0 and math.abs(v:get_emptymass() - 100) < 1e-9, "without a mesh, with the definition's mass")
		end
		if cls == "VdefParts" and h then
			local v = vessel.get_interface(h)
			local tp = v:get_thrusterpos(v:get_thrusterhandle(0))
			local mo = v:get_meshoffset(0)
			local dp = v:get_dockparams(v:get_dockhandle(0))
			local pmi = v:get_pmi()
			log(string.format("VdefParts: mass %.1f, thruster at z %.3f, mesh at z %.3f, dock at y %.3f z %.3f, pmi %.4f %.4f %.4f",
				v:get_emptymass(), tp.z, mo.z, dp.y, dp.z, pmi.x, pmi.y, pmi.z))
			check(cls, math.abs(v:get_emptymass() - 400) < 1e-9, "empty mass the parts' sum (400 kg)")
			check(cls, math.abs(tp.z + 4) < 1e-9 and math.abs(mo.z - 3) < 1e-9 and math.abs(dp.z) < 1e-9 and math.abs(dp.y - 1) < 1e-9,
				"thruster, mesh and dock about the parts' centre of gravity")
			-- about the CG: (100 (1 + 3^2) + 300 (1 + 1^2)) / 400 = 4 for x and y, 1 for z
			check(cls, math.abs(pmi.x - 4) < 1e-9 and math.abs(pmi.y - 4) < 1e-9 and math.abs(pmi.z - 1) < 1e-9, "inertia by the parallel-axis theorem")
		end
		proc.wait_frames(1)
		if h then oapi.del_vessel(h) end
	end
	proc.wait_frames(1)

	-- set, then save at once (no step between)
	local tank = pbd:get_propellanthandle(0)
	pbd:set_propellantmass(tank, 0.37 * pbd:get_propellantmaxmass(tank))
	pbd:set_thrusterlevel(pbd:get_thrusterhandle(0), 0.05)
	check("save", oapi.savescenario("Tests/VdefRoundtrip", "Saved by VesselDefSaveTest"), "scenario saved")

	local fn = "Scenarios/Tests/VdefRoundtrip.scn"
	local fi = io.open(fn)
	local s = fi:read("*a")
	fi:close()
	local block = (s:match("\nPBD:ShuttlePBDef\n(.-\n)END\n") or "")
	log("PBD's lines:\n" .. block)
	check("PBD", block:find("  DEFHASH %x+") ~= nil, "DEFHASH written")
	check("PBD", block:find("  TANK main 0%.37\n") ~= nil, "TANK main 0.37 written")
	check("PBD", block:find("  THRUST main 0%.05\n") ~= nil, "THRUST main 0.05 written")
	check("PBD", not block:find("PRPLEVEL") and not block:find("THLEVEL"), "no index lines")

	-- the load test's script; and a vessel saved by an older definition:
	-- another hash, a tank that is no longer there (skipped with a warning)
	local n1, n2
	s, n1 = s:gsub("Script Tests/VesselDefSaveTest", "Script Tests/VesselDefLoadTest")
	s, n2 = s:gsub("END_SHIPS", "STALE:ShuttlePBDef\n  STATUS Orbiting Earth\n  RPOS 6778000 0 -5000\n  RVEL 0 0 7668.6\n  AROT 0 0 0\n" ..
		"  DEFHASH 0123456789abcdef\n  TANK gone 0.9\n  TANK main 0.61\nEND\nEND_SHIPS")
	local fo = io.open(fn, "w")
	fo:write(s)
	fo:close()
	check("save", n1 == 1 and n2 == 1, "made the load test's scenario")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
