-- DeltaGlider V M2 task 5 (Scenarios/Tests/DGVBusLossTest.scn): buses gate the RCS valves, the hydraulics and the instruments.
-- BV in a 400 km orbit, running (no SYS lines), gear down:
-- - RCS forward: 5 kN; the essential bus dead (battery off, both ties to it open): no RCS thrust, the HUD and MFD loads off;
--   battery back on: RCS again;
-- - G raises the gear; 2 s in, main bus B dead (rx2 off, the A-B tie open): the hydraulics stop, the gear holds where it is
--   for 3 s; the tie closed again: the gear finishes going up.

local failed = false
local function log(s) oapi.write_log("DGVBusLossTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("BV")
	local function fz() return v:get_thrustvector().z end
	proc.wait_simdt(1)
	v:set_thrustergrouplevel(THGROUP.ATT_FORWARD, 1)
	proc.wait_simdt(0.5)
	local f0 = fz()
	v:set_channel("sys:ctrl:bat", 0); v:set_channel("sys:ctrl:tie_a_ess", 0); v:set_channel("sys:ctrl:tie_b_ess", 0)
	proc.wait_simdt(0.5)
	local f1, ess, hud = fz(), v:get_channel("sys:bus:ess"), v:get_channel("sys:load:hud")
	v:set_channel("sys:ctrl:bat", 1)
	proc.wait_simdt(0.5)
	local f2 = fz()
	v:set_thrustergrouplevel(THGROUP.ATT_FORWARD, 0)
	check("rcs", f0 > 4900 and math.abs(f1) < 1 and ess == 0 and hud == 0 and f2 > 4900,
		string.format("RCS forward %.0f N; ess dead (bus %d, hud load %d): %.0f N; battery back: %.0f N", f0, ess, hud, f1, f2))

	check("gear down", v:get_channel("dgv:gear") == 1, string.format("gear %.2f", v:get_channel("dgv:gear")))
	v:send_bufferedkey(OAPI_KEY.G)
	proc.wait_simdt(2)
	v:set_channel("sys:ctrl:rx2", 0); v:set_channel("sys:ctrl:tie_ab", 0); v:set_channel("sys:ctrl:tie_b_ess", 0)
	proc.wait_simdt(0.2)
	local g1 = v:get_channel("dgv:gear")
	proc.wait_simdt(3)
	local g2 = v:get_channel("dgv:gear")
	check("gear stops", v:get_channel("sys:load:hydraulics") == 0 and g1 > 0.3 and g1 < 0.8 and g2 == g1,
		string.format("hydraulics %d; gear %.3f, %.3f 3 s later", v:get_channel("sys:load:hydraulics"), g1, g2))
	v:set_channel("sys:ctrl:tie_ab", 1)
	proc.wait_simdt(6)
	check("gear resumes", v:get_channel("sys:load:hydraulics") == 1 and v:get_channel("dgv:gear") == 0,
		string.format("hydraulics %d; gear %.2f", v:get_channel("sys:load:hydraulics"), v:get_channel("dgv:gear")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
