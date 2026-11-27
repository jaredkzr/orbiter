-- Loading a parts-built vessel's damage (Scenarios/Tests/PartsRoundtrip.scn,
-- saved by PartsTest in the build tree): C's lost parts come back by their
-- ids (PART_LOST), with its mass and its pieces.

local failed = false
local function log(s) oapi.write_log("PartsLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	local e = dofile("Script/Tests/PartsRoundtrip_expect.lua")
	proc.wait_frames(1)
	local c = vessel.get_interface("C")
	local lost = {}
	for i = 0, c:get_partcount() - 1 do lost[#lost + 1] = c:get_partinfo(i).flags % 2 end
	lost = table.concat(lost, "")
	check("C", lost == e.lost, string.format("parts lost %s (saved %s)", lost, e.lost))
	check("C", math.abs(c:get_mass() - e.mass) < 1e-3, string.format("mass %.3f kg (saved %.3f)", c:get_mass(), e.mass))
	local pieces = {}
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		if d.source == "C" then pieces[#pieces + 1] = d end
	end
	table.sort(pieces, function (x, y) return x.name < y.name end)
	check("pieces", #pieces == #e.pieces, string.format("%d pieces (saved %d)", #pieces, #e.pieces))
	for i, p in ipairs(e.pieces) do
		local d = pieces[i]
		check("pieces", d ~= nil and d.name == p.name and math.abs(d.mass - p.mass) < 1e-3,
			string.format("%s: %s kg", p.name, d and string.format("%.3f", d.mass) or "missing"))
	end
	-- [m0] the pods' jets (in the lost pods' frames) still stop, the part: channels say so, met goes on
	local f0 = c:get_totalpropellantmass()
	c:set_thrusterlevel(c:get_thrusterhandle(1), 1)
	c:set_thrusterlevel(c:get_thrusterhandle(2), 1)
	proc.wait_frames(3)
	local l = c:get_thrusterlevel(c:get_thrusterhandle(1)) + c:get_thrusterlevel(c:get_thrusterhandle(2))
	check("C", l == 0 and math.abs(c:get_totalpropellantmass() - f0) < 1e-9, string.format("the lost pods' jets stop (levels %.2f)", l))
	check("C", c:get_channel("part:pod_r") == 0 and c:get_channel("part:core") == 1, "part:pod_r 0, part:core 1")
	check("C", c:get_channel("met") >= e.met, string.format("met %.2f s (saved %.2f)", c:get_channel("met"), e.met))
	-- (and the intact vessel A as it was: all its parts)
	local a = vessel.get_interface("A")
	local any = 0
	for i = 0, a:get_partcount() - 1 do any = any + a:get_partinfo(i).flags % 2 end
	check("A", a:get_partcount() == 7 and any == 0, "A has its 7 parts")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
