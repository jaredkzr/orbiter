-- Loading a vessel definition's state by id (Scenarios/Tests/VdefRoundtrip.scn,
-- saved by VesselDefSaveTest in the build tree).

local failed = false
local function log(s) oapi.write_log("VesselDefLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function level(v)
	local h = v:get_propellanthandle(0)
	return v:get_propellantmass(h) / v:get_propellantmaxmass(h)
end

local function main()
	local pbd = vessel.get_interface("PBD")
	check("PBD", math.abs(level(pbd) - 0.37) < 1e-6, string.format("tank main at %.6f (saved 0.37)", level(pbd)))
	local th = pbd:get_thrusterlevel(pbd:get_thrusterhandle(0))
	check("PBD", math.abs(th - 0.05) < 1e-9, string.format("thruster main at %.4f (saved 0.05)", th))
	local stale = vessel.get_interface("STALE")
	check("STALE", stale ~= nil and math.abs(level(stale) - 0.61) < 1e-6,
		string.format("loaded despite another hash and an unknown tank; tank main at %.6f", stale and level(stale) or -1))
	proc.wait_frames(2)
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
