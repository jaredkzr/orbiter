-- Loads Scenarios/Tests/DGVRingRoundtrip.scn (saved by DGVRingTest while WA's ring folded): the ring is where it was and
-- folds on, its flywheels keep their charge, the engines are free once it is stowed. WD's ring stands as it stood.
local failed = false
local function log(s) oapi.write_log("DGVRingLoadTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, n) return v:get_channel(n) or -1 end

local function main()
	local A, D = vessel.get_interface("WA"), vessel.get_interface("WD")
	proc.wait_frames(1)
	local f = io.open("DGVRing.values"); local way, energy = f:read("*n", "*n"); f:close()
	local now = ch(A, "dgv:warp:way")
	check("way", math.abs(now - way) < 0.002, string.format("saved at %.4f, now %.4f", way, now))
	check("energy", energy > 0.001 and math.abs(ch(A, "sys:acc:warp") - energy) < 1e-6, string.format("%.0f J in the flywheels", energy * 1e8))
	proc.wait_simdt(2)
	check("goes on", ch(A, "dgv:warp:state") == 8 and ch(A, "dgv:warp:way") < now - 0.012, string.format("%.4f", ch(A, "dgv:warp:way")))
	A:set_thrustergrouplevel(THGROUP.MAIN, 1); proc.wait_frames(3)
	check("locked", vec.length(A:get_thrustvector()) == 0, "main engines still locked")
	A:set_thrustergrouplevel(THGROUP.MAIN, 0)
	check("other ship", ch(D, "dgv:warp:way") == 1 and ch(D, "dgv:warp:state") ~= 0, "WD's ring stands unfolded")
	local t0 = oapi.get_simtime()
	while ch(A, "dgv:warp:way") > 0 and oapi.get_simtime() - t0 < 145 do proc.wait_frames(1) end
	proc.wait_frames(2)
	check("stowed", ch(A, "dgv:warp:state") == 0, string.format("stowed after %.0f s", oapi.get_simtime() - t0))
	check("doors", A:set_channel("dgv:bay", 0) and A:set_channel("dgv:radiator", 0), "doors and radiator free again")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
