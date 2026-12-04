-- [r19] design 19 acceptance fix group C (M1, fix round 1): the scenario Scenario.SpaceplaneRotate saved with AccDGHome's
-- control surfaces switched off (its block: AFCMODE 0), loaded again (Scenarios/SpaceplaneRotateLoad.scn in the build tree):
-- AccDGHome loads with them off, CalibDG (left on) on, the spaceplane whose own scenario said AFCMODE 0 off, the Legacy
-- plane off.

local failed = false
local function log(s) oapi.write_log("SpaceplaneRotateLoad: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(3)
	local m = {}
	for _, n in ipairs({ "ADG", "ADG0", "CDG", "KP" }) do m[n] = vessel.get_interface(n):get_adcmode() end
	check("reloaded", m.ADG == 0 and m.ADG0 == 0 and m.CDG == 7 and m.KP == 0,
		string.format("loaded again: AccDGHome saved off %d (0), the one its scenario set off %d (0), CalibDG %d (7), KitPlane %d (0)", m.ADG, m.ADG0, m.CDG, m.KP))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
