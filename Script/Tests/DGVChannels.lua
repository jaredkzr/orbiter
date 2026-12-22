-- DeltaGlider V tests: the channels that make up the ship's state, and how close a reload must bring each
-- (used by DGVSaveTest/DGVLoadTest and DGVRecordTest/DGVPlaybackTest through dofile).
local M = {}
M.list = {}
local function add(name, tol) M.list[#M.list + 1] = {name = name, tol = tol} end
for _, c in ipairs({"bat", "rx1", "rx2", "tie_ab", "tie_a_ess", "tie_b_ess", "avionics", "lights", "bay_power", "rx_pump", "cab_pump",
	"cabin_heater", "o2_reg", "scrubber", "rad_switch", "rad_deployed", "inner_valve", "outer_valve", "cabin_temp_set", "main_valves",
	"aux_valves", "rcs_valves", "hydraulics", "hud", "mfd_l", "mfd_r"}) do add("sys:ctrl:" .. c, 0) end
for _, c in ipairs({"x_feed", "h2_dump", "lt_strobe", "hov_level", "hov_vs", "hov_set", "park_brk", "windshield", "rx_count", "callouts", "cb_lights", "cb_bay", "cb_hydraulics"}) do add("sys:ctrl:" .. c, 0) end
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
return M
