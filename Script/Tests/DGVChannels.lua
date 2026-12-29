-- DeltaGlider V tests: the channels that make up the ship's state, and how close a reload must bring each
-- (used by DGVSaveTest/DGVLoadTest and DGVRecordTest/DGVPlaybackTest through dofile).
local M = {}
M.list = {}
local function add(name, tol) M.list[#M.list + 1] = {name = name, tol = tol} end
for _, c in ipairs({"bat", "rx1", "rx2", "tie_ab", "tie_a_ess", "tie_b_ess", "avionics", "lights", "bay_power", "rx_pump", "cab_pump",
	"cabin_heater", "o2_reg", "scrubber", "rad_switch", "rad_deployed", "inner_valve", "outer_valve", "cabin_temp_set", "main_valves",
	"aux_valves", "rcs_valves", "hydraulics", "hud", "mfd_l", "mfd_r"}) do add("sys:ctrl:" .. c, 0) end
for _, c in ipairs({"x_feed", "h2_dump", "lt_strobe", "lt_area", "hov_level", "hov_vs", "hov_set", "park_brk", "windshield", "rx_count", "callouts", "cb_lights", "cb_bay", "cb_hydraulics"}) do add("sys:ctrl:" .. c, 0) end
for _, r in ipairs({"rx1", "rx2"}) do
	for _, c in ipairs({"mode", "scram", "manual", "drums", "mstart", "inhibit", "cool"}) do add("sys:ctrl:" .. r .. "_" .. c, 0) end
	add("sys:rxcore:" .. r, 1e-6)
end
for _, b in ipairs({"main_a", "main_b", "ess"}) do add("sys:bus:" .. b, 0) end
for _, r in ipairs({"rx1", "rx2"}) do add("sys:rx:" .. r, 0); add("sys:rxcap:" .. r, 0.01); add("sys:thrust:" .. r, 0.01) end
for _, n in ipairs({"cabin", "avionics", "rx1_core", "rx2_core", "radiator", "cab_radiator", "hull_up", "hull_low"}) do add("sys:node:" .. n, 0.05) end
add("sys:store:o2", 1e-4); add("sys:bat:bat", 1e-4)
add("sys:pO2", 1); add("sys:pCO2", 1); add("sys:press", 5); add("sys:crew", 0); add("dgv:passengers", 0); add("sys:alerts", 0)
for _, d in ipairs({"gear", "nose", "hatch", "rcover", "radiator", "brake"}) do add("dgv:" .. d, 0.01) end -- (two frames' travel)

function M.snapshot(v)
	local t = {}
	for _, c in ipairs(M.list) do t[c.name] = v:get_channel(c.name) end
	return t
end
function M.write(fn, t)
	local f = io.open(fn, "w")
	for _, c in ipairs(M.list) do f:write(string.format("%s %.17g\n", c.name, t[c.name] or 0 / 0)) end
	f:close()
end
-- SM's way round the Earth, as it is saved with a payload aboard and found again
function M.track()
	local p, v = vessel.get_interface("SM"):get_relativepos(oapi.get_objhandle("Earth")), vessel.get_interface("SM"):get_relativevel(oapi.get_objhandle("Earth"))
	return {px = p.x, py = p.y, pz = p.z, vx = v.x, vy = v.y, vz = v.z}
end
function M.write_track(fn)
	local f = io.open(fn, "a")
	for k, x in pairs(M.track()) do f:write(string.format("track:%s %.17g\n", k, x)) end
	f:close()
end
function M.read(fn)
	local f = io.open(fn)
	if not f then return nil end
	local t = {}
	for line in f:lines() do local k, x = line:match("^(%S+) (%S+)$"); if k then t[k] = tonumber(x) end end
	f:close()
	return t
end
-- compare: returns the number of channels off, and a log of them (tol relative for big values, absolute for small)
function M.compare(v, want, log)
	local bad = 0
	for _, c in ipairs(M.list) do
		local got, w = v:get_channel(c.name), want[c.name]
		local tol = c.tol * math.max(1, math.abs(w or 0) / (c.tol > 0.04 and 1 or 100))
		if w == nil or got == nil or got ~= got or math.abs(got - w) > tol then
			bad = bad + 1
			log(string.format("  %s: %s, wanted %s", c.name, tostring(got), tostring(w)))
		end
	end
	return bad
end

-- the cabin of a second ship, SM, with the living module: what stands open and lit, as the save test leaves it
-- ("at:" how far open or down, "on:" what the last use asked for)
function M.cabin(check, stage)
	local ship, room = vessel.get_interface("SM"), vessel.get_interface("SM-living_module")
	if not room then check("cabin " .. stage, false, "no living module aboard SM"); return end
	local bad = {}
	local function want(v, c, x, tol)
		local got = v:get_channel(c)
		if got == nil or math.abs(got - x) > (tol or 0) then bad[#bad + 1] = c .. " " .. tostring(got) end
	end
	for c, x in pairs({["at:Drawer1"] = 1, ["at:Drawer2"] = 0, ["at:WcA"] = 1, ["at:WcB"] = 1, ["at:Over2"] = 0, ["at:Table"] = 1, ["at:BedR"] = 1,
		["on:Drawer1"] = 1, ["on:WcA"] = 1, ["on:BedR"] = 1, ["on:BedL"] = 1, ["on:Read0"] = 1, ["on:Read1"] = 0, ["on:Read2"] = 0, ["on:Read3"] = 1}) do want(room, c, x) end
	want(room, "at:BedL", 0.5, 0.02)          -- (on its way down)
	want(ship, "at:SuitR", 1); want(ship, "on:SuitR", 1); want(ship, "at:SuitL", 0)
	check("cabin " .. stage, #bad == 0, #bad == 0 and "drawer, washroom, beds, table, lamps and suit locker as left" or table.concat(bad, ", "))
end
return M
