-- Loads Scenarios/Tests/DGVPayloadRoundtrip.scn (saved by DGVPayloadTest): the payloads are the saved vessels, in
-- their places, none made twice.
local failed = false
local function log(s) oapi.write_log("DGVPayloadLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function main()
	proc.wait_frames(3)
	check("vessels", vessel.get_count() == 7, vessel.get_count() .. " vessels: three ships, four payloads")
	for _, t in ipairs({{"PA", "living_module", 1.4, 2000}, {"PA", "satellite", -1.1, 2000}, {"PB", "hydrogen_tank", 1.9, 2650}, {"PB", "crate_small", -1.6, 2650}}) do
		local v, p = vessel.get_interface(t[1]), vessel.get_interface(t[1] .. "-" .. t[2])
		local q = p and v:global2local(oapi.get_globalpos(p:get_handle())) or {z=99}
		check(t[1] .. " " .. t[2], math.abs(q.z - t[3]) < 0.01 and v:get_channel("dgv:payload") == t[4], string.format("at z %.2f; %.0f kg aboard", q.z, v:get_channel("dgv:payload")))
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
