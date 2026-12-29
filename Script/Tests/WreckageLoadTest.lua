-- Wreckage loaded (Scenarios/Tests/WreckageRoundtrip.scn, saved by
-- WreckageTest in the build tree): the pieces there when it was saved, none of
-- those taken away.

local failed = false
local function check(name, cond, msg)
	oapi.write_log("WreckageLoadTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end
local ok, err = pcall(function()
	local e = dofile("Script/Tests/WreckageRoundtrip_expect.lua")
	proc.wait_frames(2)
	local n, all = {}, 0
	for i = 0, oapi.get_debriscount() - 1 do
		local s = oapi.get_debrisinfo(oapi.get_debris(i)).source
		n[s] = (n[s] or 0) + 1
	end
	for k, v in pairs(e) do check(k, n[k] == v, string.format("%d pieces (saved %d)", n[k] or 0, v)); all = all + v end
	check("all", oapi.get_debriscount() == all, string.format("%d pieces (saved %d)", oapi.get_debriscount(), all))
end)
if not ok then check("ERROR", false, tostring(err)) end
oapi.exit(failed and 1 or 0)
