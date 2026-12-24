-- DeltaGlider V M3 task 5 (Scenarios/Tests/DGVDoorsTest.scn): every door of the hull.
-- DV in a 400 km orbit, running; DA low in the air (60 km, about 9 kPa):
-- - each door opens (channel dgv:<door> to 1) and shuts again under the hydraulics;
-- - the hover doors open when the hover engines are asked for thrust, which they give only once the doors are
--   open, and shut 5 s after;
-- - the bay doors stop when the hydraulics lose power and go on when it returns;
-- - on DA the bay doors and the radiator refuse to open (above 5 kPa).

local failed = false
local function log(s) oapi.write_log("DGVDoorsTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local DOORS = {"gear", "nose", "hatch", "rcover", "bay", "brake", "radiator"}

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("DV")
	local function ch(n) return v:get_channel("dgv:" .. n) end
	local function warp(t) oapi.set_tacc(10); proc.wait_simdt(t); oapi.set_tacc(1) end
	proc.wait_simdt(1)

	-- ---- each door open, then shut (the gear starts down: up first)
	v:set_channel("dgv:gear", 0)
	for _, d in ipairs(DOORS) do if d ~= "gear" then v:set_channel("dgv:" .. d, 1) end end
	warp(60)
	local s = {}
	for _, d in ipairs(DOORS) do s[#s + 1] = string.format("%s %.2f", d, ch(d)) end
	local open = ch("gear") == 0
	for _, d in ipairs(DOORS) do if d ~= "gear" and ch(d) ~= 1 then open = false end end
	check("open", open, table.concat(s, ", "))
	v:set_channel("dgv:gear", 1)
	for _, d in ipairs(DOORS) do if d ~= "gear" then v:set_channel("dgv:" .. d, 0) end end
	warp(60)
	s = {}
	local shut = ch("gear") == 1
	for _, d in ipairs(DOORS) do s[#s + 1] = string.format("%s %.2f", d, ch(d)); if d ~= "gear" and ch(d) ~= 0 then shut = false end end
	check("shut", shut, table.concat(s, ", "))

	-- ---- the hover doors: opened by the hover engines' demand, no thrust until open, shut after
	local h0 = ch("hover")
	v:set_thrustergrouplevel(THGROUP.HOVER, 1)
	proc.wait_simdt(0.5)
	local d1, f1 = ch("hover"), v:get_thrustvector().y
	proc.wait_simdt(8)
	local d2, f2 = ch("hover"), v:get_thrustvector().y
	v:set_thrustergrouplevel(THGROUP.HOVER, 0)
	proc.wait_simdt(9)
	local d3 = ch("hover")
	check("hover doors", h0 == 0 and d1 > 0 and d1 < 1 and math.abs(f1) < 1 and d2 == 1 and f2 > 1e4 and d3 == 0,
		string.format("shut %.2f; asked 0.5 s: doors %.2f thrust %.0f N; 8.5 s: doors %.2f thrust %.0f N; 9 s idle: doors %.2f", h0, d1, f1, d2, f2, d3))

	-- ---- the bay doors stop without hydraulic power
	v:set_channel("dgv:bay", 1)
	proc.wait_simdt(5)
	v:set_channel("sys:ctrl:rx2", 0); v:set_channel("sys:ctrl:tie_ab", 0); v:set_channel("sys:ctrl:tie_b_ess", 0)
	proc.wait_simdt(0.2)
	local b1 = ch("bay")
	proc.wait_simdt(3)
	local b2 = ch("bay")
	v:set_channel("sys:ctrl:tie_ab", 1)
	warp(25)
	local b3 = ch("bay")
	check("bay stops", b1 > 0.1 and b1 < 0.5 and b2 == b1 and b3 == 1,
		string.format("bay %.3f, %.3f 3 s later without hydraulics; %.2f with them again", b1, b2, b3))

	-- ---- low in the air: no bay doors, no radiator
	local a = vessel.get_interface("DA")
	local q = a:get_dynpressure()
	a:set_channel("dgv:bay", 1); a:set_channel("dgv:radiator", 1)
	proc.wait_simdt(2)
	check("refused", q > 5000 and a:get_channel("dgv:bay") == 0 and a:get_channel("dgv:radiator") == 0,
		string.format("dynamic pressure %.0f Pa: bay %.2f, radiator %.2f", q, a:get_channel("dgv:bay"), a:get_channel("dgv:radiator")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
