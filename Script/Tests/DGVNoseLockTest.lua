-- DeltaGlider V M5 task 10b (Scenarios/Tests/DGVNoseLockTest.scn): the airlock in the nose (switches nose_in, nose_out) and the
-- cabin's vent (cab_vent). NO in orbit: the outer hatch is refused with the nosecone shut and while the inner one is open; it
-- lets the chamber's air out and opens; the nosecone stays open meanwhile; back in, the stores fill the cabin up. The cabin
-- vented: suits on, nobody harmed, filled again. NG on the ground: more people than suits: refused.
local failed = false
local function log(s) oapi.write_log("DGVNoseLockTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function main()
	proc.wait_frames(3)
	local o, g = vessel.get_interface("NO"), vessel.get_interface("NG")
	local function p(vol) return o:get_channel("sys:press:" .. vol) or -1 end
	local function hatches() return o:get_channel("dgv:nose_inner"), o:get_channel("dgv:nose_outer") end
	local function say() local i, u = hatches(); return string.format("hatches %.2f %.2f; cabin %.1f kPa, chamber %.1f kPa, N2 %.1f kg", i, u, p("cabin") / 1e3, p("nose") / 1e3, o:get_channel("sys:store:n2") or -1) end
	local i, u = hatches()
	check("shut", i == 0 and u == 0, say())
	check("nosecone shut", not o:do_action("toggle:nose_out"), "the outer hatch refused")
	o:send_bufferedkey(OAPI_KEY.K); proc.wait_simdt(60)
	check("inner", o:do_action("toggle:nose_in"), "switched on"); proc.wait_simdt(5)
	i, u = hatches(); check("inner open", i == 1 and u == 0, say())
	check("outer refused", not o:do_action("toggle:nose_out"), "while the inner is open")
	o:do_action("toggle:nose_in"); proc.wait_simdt(4)
	local p0, n0 = p("cabin"), o:get_channel("sys:store:n2")
	check("outer", o:do_action("toggle:nose_out"), "switched on"); proc.wait_simdt(2)
	i, u = hatches(); check("waits", u == 0 and p("nose") > 1000, say()); proc.wait_simdt(50)
	i, u = hatches(); check("outer open", i == 0 and u == 1 and p("nose") < 100 and p("cabin") > 0.99 * p0, say())
	o:send_bufferedkey(OAPI_KEY.K); proc.wait_simdt(2)
	i, u = hatches(); check("nosecone held", u == 1 and o:get_channel("sys:ctrl:nose_out") == 1, "while the hatch is open")
	check("inner refused", not o:do_action("toggle:nose_in"), "while the outer is open to space")
	o:do_action("toggle:nose_out"); proc.wait_simdt(4); o:do_action("toggle:nose_in"); proc.wait_simdt(30)
	oapi.set_tacc(10); proc.wait_simdt(300); oapi.set_tacc(1)
	i, u = hatches(); check("back in", i == 1 and u == 0 and p("cabin") > 0.97 * p0 and o:get_channel("sys:store:n2") < n0 - 1.5, say())

	check("vent", o:do_action("toggle:cab_vent"), "switched on"); oapi.set_tacc(10); proc.wait_simdt(300)
	check("empty", p("cabin") < 1000 and o:get_channel("sys:ctrl:suited") == 1 and o:get_channel("dgv:locked") == 0, say())
	o:do_action("toggle:cab_vent"); proc.wait_simdt(900); oapi.set_tacc(1)
	check("filled", p("cabin") > 0.95 * p0 and o:get_channel("sys:ctrl:suited") == 0, say())
	check("two suits", g:get_channel("dgv:locked") == 0 and not g:do_action("toggle:cab_vent"), "refused for three people")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
