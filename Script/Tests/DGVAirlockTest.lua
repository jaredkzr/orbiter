-- DeltaGlider V M5 task 9 (Scenarios/Tests/DGVAirlockTest.scn): the airlock's doors (switches inner_valve, outer_valve).
-- AO in orbit: the inner opens at once; the outer is refused while it is open; shut, the outer vents the chamber, then
-- opens; the cabin keeps its air. AG on the ground: both may open; the living module comes aboard with both doors open and
-- its air in the cabin's; off again, the outer door is shut.
local failed = false
local function log(s) oapi.write_log("DGVAirlockTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function main()
	proc.wait_frames(3)
	local o, g = vessel.get_interface("AO"), vessel.get_interface("AG")
	local function doors(v) return v:get_channel("dgv:lock_inner"), v:get_channel("dgv:lock_outer") end
	local function p(v, vol) return v:get_channel("sys:press:" .. vol) or -1 end
	local function say(v) local i, u = doors(v); return string.format("doors %.2f %.2f; cabin %.1f kPa, airlock %.1f kPa", i, u, p(v, "cabin") / 1e3, p(v, "airlock") / 1e3) end
	local i, u = doors(o)
	check("shut", i == 0 and u == 0, say(o))
	check("inner", o:do_action("toggle:inner_valve"), "switched on"); proc.wait_simdt(4)
	i, u = doors(o); check("inner open", i == 1 and u == 0, say(o))
	check("outer refused", not o:do_action("toggle:outer_valve") and o:get_channel("sys:ctrl:outer_valve") == 0, "while the inner is open")
	o:do_action("toggle:inner_valve"); proc.wait_simdt(1)
	check("not shut yet", not o:do_action("toggle:outer_valve"), "refused as well"); proc.wait_simdt(3)
	local p0 = p(o, "cabin")
	check("outer", o:do_action("toggle:outer_valve"), "switched on"); proc.wait_simdt(2)
	i, u = doors(o); check("waits", u == 0 and p(o, "airlock") > 1000, say(o)); proc.wait_simdt(40)
	i, u = doors(o); check("outer open", i == 0 and u == 1 and p(o, "airlock") < 100 and p(o, "cabin") > 0.99 * p0, say(o))
	check("inner refused", not o:do_action("toggle:inner_valve"), "while the outer is open to space")

	check("ground", g:do_action("toggle:inner_valve") and g:do_action("toggle:outer_valve"), "both"); proc.wait_simdt(10)
	i, u = doors(g); check("both open", i == 1 and u == 1, say(g))
	g:do_action("toggle:inner_valve"); g:do_action("toggle:outer_valve"); proc.wait_simdt(4)
	check("module", g:do_action("payload:living_module 0"), "aboard"); proc.wait_simdt(1)
	i, u = doors(g); check("open to it", i == 1 and u == 1 and g:get_channel("sys:ctrl:open_through") == 1 and g:get_channel("sys:ctrl:open_out") == 0, say(g))
	check("off", g:do_action("payload:EMPTY"), "the module"); proc.wait_simdt(1)
	i, u = doors(g); check("shut behind it", i == 1 and u == 0 and g:get_channel("sys:ctrl:open_through") == 0, say(g))
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
