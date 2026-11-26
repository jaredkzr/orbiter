-- A vessel definition's behaviour, loaded (Scenarios/Tests/VdefBehaviourRoundtrip.scn
-- in the build tree, written by VesselDefBehaviourTest): the gear was saved
-- mid-way going up and goes on; switches, lights and the docked pair are back.

local failed = false
local function log(s) oapi.write_log("VesselDefBehaviourLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, name) return v:get_channel(name) end

local function main()
	-- (the saved value, from the file this run loaded)
	local fi = io.open("Scenarios/Tests/VdefBehaviourRoundtrip.scn")
	local s = fi:read("*a")
	fi:close()
	local gsave = tonumber((s:match("\nGL:DGDef\n.-  ANIM gear ([%d%.]+) CLOSING\n")))
	local gl = vessel.get_interface("GL")
	local g0 = ch(gl, "anim:gear")
	proc.wait_frames(2)
	local g1 = ch(gl, "anim:gear")
	-- (a script's first look is after the first step: 0.003 at 0.15/s)
	check("anim", gsave and g0 <= gsave and gsave - g0 < 0.0031, string.format("the gear at the start %.4f (saved %s)", g0, tostring(gsave)))
	check("anim", g1 < g0, string.format("... and still going up (%.4f after two steps)", g1))
	check("touchdown", gl:get_touchdownpoints(0).pos.y == -1.5, "mid-way: the belly touchdown set")
	check("switches", ch(gl, "switch:nav") == 1 and ch(gl, "switch:landing") == 2 and gl:get_lightemitter(2):is_active(),
		"SWITCH nav 1, landing 2: the landing light is on")
	proc.wait_simdt(5)
	check("anim", ch(gl, "anim:gear") == 0, "the gear arrives up")
	local dc, da = vessel.get_interface("DC"), vessel.get_interface("DA")
	check("docks", ch(dc, "dock:nose") == 1 and ch(da, "dock:nose") == 0 and ch(da, "anim:nosecone") == 0, "DC still docked; DA not, its nose cone closed")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
