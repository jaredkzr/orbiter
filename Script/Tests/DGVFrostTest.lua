-- DeltaGlider V, ice on the windscreen (Scenarios/Tests/DGVFrostTest.scn): BV in orbit, running.
-- - as it is: no ice; the hull at 150 K: none, the cabin is warm; the cabin cold as well: ice within minutes;
-- - WINDSHIELD HEAT clears it, though hull and cabin are still cold; its breaker open, the ice is back.
local failed = false
local function check(name, cond, msg)
	oapi.write_log("DGVFrostTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end
proc.wait_frames(2)
local v = vessel.get_interface("BV")
oapi.set_tacc(10)
local function state() return string.format("ice %.2f, pane %.0f K", v:get_channel("dgv:frost"), v:get_channel("dgv:pane")) end
local function cold(t) -- (hull and cabin held cold for so long)
	for i = 1, t/20 do v:set_channel("sys:node:hull_up", 150); v:set_channel("sys:node:cabin", 255); proc.wait_simdt(20) end
end
proc.wait_simdt(60)
check("none", v:get_channel("dgv:frost") == 0, state())
v:set_channel("sys:node:hull_up", 150)
proc.wait_simdt(700)
check("warm cabin", v:get_channel("dgv:frost") == 0, state())
cold(700)
check("grows", v:get_channel("dgv:frost") > 0.8, state())
v:set_channel("sys:ctrl:windshield", 1)
cold(700)
check("clears", v:get_channel("dgv:frost") == 0, state())
v:set_channel("sys:ctrl:cb_windshield", 0)
cold(300)
check("breaker", v:get_channel("dgv:frost") > 0.2, state())
oapi.exit(failed and 1 or 0)
