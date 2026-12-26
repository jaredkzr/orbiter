-- Old wreckage (Scenarios/Tests/WreckageTest.scn, ORBITER_DAMAGE=1 and a
-- short replay): five crashes; what stays, what goes, and when. The scenario
-- is saved for Scenario.WreckageLoadTest (WreckageLoadTest.lua).

local failed = false
local function log(s) oapi.write_log("WreckageTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end

proc.wait_frames(2)
local earth = oapi.get_objhandle("Earth")
local speed, dive, pitch = 120, math.rad(50), math.rad(-50) -- (nose first: with the gear down a flatter one is a hard landing)
local alt = 4 + speed * math.sin(dive) * 2
local function lin(a, ka, b, kb) return vec.add(vec.mul(a, ka), vec.mul(b, kb)) end
local rest = vessel.get_interface("DV"):get_rawstatus(2) -- (raw: a table is read as the old status, without the place)
local function crash(A)
	local g = A:get_globalpos()
	local up = vec.unit(vec.sub(g, oapi.get_globalpos(earth)))
	local x = vec.sub(A:local2global({x=1, y=0, z=0}), g)
	local z = vec.sub(A:local2global({x=0, y=0, z=1}), g)
	local yv = vec.crossp(z, x)
	if vec.dotp(yv, up) < 0 then yv = vec.mul(yv, -1) end
	local path = lin(z, math.cos(dive), yv, -math.sin(dive))
	local zA, yA = lin(z, math.cos(pitch), yv, math.sin(pitch)), lin(yv, math.cos(pitch), z, -math.sin(pitch))
	local R = {m11=x.x, m12=yA.x, m13=zA.x, m21=x.y, m22=yA.y, m23=zA.y, m31=x.z, m32=yA.z, m33=zA.z}
	local st = A:get_status(2)
	st.status = 0; st.vrot = {x=0, y=0, z=0}
	st.rpos = vec.add(st.rpos, vec.mul(up, alt))
	st.rvel = vec.add(st.rvel, vec.mul(path, speed))
	st.arot = {x=math.atan2(R.m23, R.m33), y=-math.asin(R.m13), z=math.atan2(R.m12, R.m11)}
	A:defset_status(st)
	oapi.set_cameramode({mode='track', trackmode='free', reldist=3.5, phi=math.rad(215), tht=math.rad(14)})
end

-- the pieces of each ship, by its name; and how many are without graphics
local function pieces()
	local n, far, all = {}, 0, 0
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		n[d.source] = (n[d.source] or 0) + 1
		if d.far then far = far + 1 end
		all = all + 1
	end
	return n, far, all
end
local function same(a, b, but)
	for k, v in pairs(a) do if not (but and but[k]) and b[k] ~= v then return false end end
	return true
end
local function show(n)
	local t = {}
	for k, v in pairs(n) do t[#t + 1] = k .. " " .. v end
	table.sort(t)
	return table.concat(t, ", ")
end
local function go(name, dist)
	oapi.set_focusobject(oapi.get_objhandle(name))
	proc.wait_frames(2)
	oapi.set_cameramode({mode='track', trackmode='free', reldist=dist or 4, phi=0, tht=0})
	proc.wait_frames(2)
end
-- the camera turned about its ship to or away from the wrecks
local function look(at, to)
	local best, phi = nil, 0
	for k = 0, 11 do
		oapi.set_cameramode({mode='track', trackmode='free', reldist=4, phi=math.rad(k * 30), tht=math.rad(5)})
		proc.wait_frames(75)
		local c = vec.dotp(vec.unit(vec.sub(oapi.get_globalpos(at), oapi.get_cameraglobalpos())), oapi.get_cameraglobaldir())
		if not to then c = -c end
		if not best or c > best then best, phi = c, k * 30 end
	end
	oapi.set_cameramode({mode='track', trackmode='free', reldist=4, phi=math.rad(phi), tht=math.rad(5)})
	proc.wait_frames(75)
	return best
end

local function main()
	-- a wing tip lost by a ship that flies on: in orbit, the oldest and far away, it goes first
	local tip = {DRIFT=true}
	local drift = vessel.get_interface("DRIFT")
	drift:break_part(drift:get_partat({x=-8.5, y=0, z=-4}), 1.0)
	proc.wait_frames(2)

	local name = "DV"
	for i = 1, 5 do
		crash(vessel.get_interface(name))
		proc.wait_simdt(12)
		if i < 5 then
			local h = oapi.create_vessel("DV" .. i, "DeltaGliderV", rest)
			oapi.set_focusobject(h)
			name = "DV" .. i
			proc.wait_frames(3)
		end
	end
	local HERE = oapi.create_vessel("HERE", "DeltaGlider", rest)
	go("HERE")
	local start = pieces()
	log("after the crashes: " .. show(start))
	check("crashes", start.DV and start.DV1 and start.DV2 and start.DV3 and start.DV4, "five wrecks")

	proc.wait_simdt(75)
	local n, far = pieces()
	check("near", same(start, n, tip) and far == 0, "all pieces there after 75 s beside them")

	go("LAND")
	local c = look(HERE, true)
	proc.wait_simdt(75)
	n, far = pieces()
	check("in view", c > 0.9 and same(start, n, tip) and far == 0, string.format("50 km away, on the screen (%.2f): all there after 75 s", c))

	c = look(HERE, false)
	proc.wait_simdt(20)
	n, far = pieces()
	check("out of view", c > 0.5 and same(start, n, tip) and far > 0, string.format("(%.2f) for 20 s: all there, %d without graphics", c, far))
	go("HERE")
	n, far = pieces()
	check("back", same(start, n, tip) and far == 0, "at once: all there, with graphics")
	proc.wait_simdt(5)

	-- a recording: nothing goes
	go("ORBIT")
	oapi.set_recorder(true, "WreckageTest")
	proc.wait_simdt(75)
	n, far = pieces()
	check("recording", same(start, n, tip) and far == 0, "all there after 75 s of it in orbit")
	oapi.set_recorder(false)
	proc.wait_simdt(50)
	n = pieces()
	check("within a minute", same(start, n, tip), "after the recording: all there")
	proc.wait_simdt(25)
	n = pieces()
	log("after a minute: " .. show(n))
	check("oldest", (n.DV or 0) < start.DV, "pieces taken away")
	check("last three", same(start, n, {DV=true, DV1=true, DRIFT=true}), "crashes whole")
	check("wing tip", n.DRIFT == nil, "taken away; its ship is there")
	check("ships", oapi.get_objhandle("DRIFT") and oapi.get_objhandle("LAND") and oapi.get_objhandle("HERE"), "all there")
	proc.wait_simdt(70)
	local m = pieces()
	check("enough", same(n, m), "nothing more goes")

	-- saved, for the load test
	local e, all = {}, 0
	for k, v in pairs(m) do e[#e + 1] = string.format("  [%q] = %d,\n", k, v) end
	local f = io.open("Script/Tests/WreckageRoundtrip_expect.lua", "w")
	f:write("return {\n" .. table.concat(e) .. "}\n")
	f:close()
	check("save", oapi.savescenario("Tests/WreckageRoundtrip", "Saved by WreckageTest"), "scenario saved")
	local fn = "Scenarios/Tests/WreckageRoundtrip.scn"
	local fi = io.open(fn)
	local s, k = fi:read("*a"):gsub("Script Tests/WreckageTest", "Script Tests/WreckageLoadTest")
	fi:close()
	local fo = io.open(fn, "w")
	fo:write(s)
	fo:close()
	check("save", k == 1, "for the load test")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
