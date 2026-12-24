-- DeltaGlider V (Scenarios/Tests/DGVBurstTest.scn, damage on): a push of 11.5 g downwards tears the crate off its latches
-- (they hold about 9.8 g). The bay doors are shut: both break off with it, and nothing else of the ship. Before that a
-- push the latches bear leaves everything whole.
local failed = false
local function log(s) oapi.write_log("DGVBurstTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function main()
	proc.wait_frames(5)
	local v = vessel.get_interface("SV")
	local function lost()
		local t = {}
		for i = 0, v:get_partcount() - 1 do local p = v:get_partinfo(i); if p.flags % 2 == 1 then t[#t + 1] = p.name end end
		table.sort(t)
		return table.concat(t, ", ")
	end
	local function push(g, n) for _ = 1, n do v:add_force({x = 0, y = -g * 9.81 * v:get_mass(), z = 0}, {x = 0, y = 0, z = 0}); proc.wait_frames(1) end end
	push(4, 5)
	check("holds", v:get_channel("dgv:payloads") == 1 and lost() == "", "4 g: the crate in its place, lost: '" .. lost() .. "'")
	push(11.5, 3)
	proc.wait_frames(3)
	check("burst", v:get_channel("dgv:payloads") == 0 and lost() == "left bay door, right bay door", "11.5 g: payloads " .. v:get_channel("dgv:payloads") .. ", lost: '" .. lost() .. "'")
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
