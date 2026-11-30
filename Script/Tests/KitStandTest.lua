-- [impl16] The launch stand holds a rocket until it is released (Scenarios/Tests/KitStandTest.scn,
-- Src/Orbiter/StandHold.h): the user's rule, never by the thrust alone. A: no sequence (Space
-- releases it). B: its first step releases the stand. Both at full throttle, thrust past the
-- weight: held 5 s; Space on A lets A go (1 s later), B still held; Space on B runs its release
-- step, B lets go too.

local failed = false
local function log(s) oapi.write_log("KitStandTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function V(n) local h = oapi.get_objhandle(n); return h and vessel.get_interface(h) or nil end
local function landed(v) return v:get_flightstatus() % 2 == 1 end
-- seconds until v leaves the stand (nil: still held after limit s)
local function leaves(v, limit)
	local t0 = oapi.get_simtime()
	while oapi.get_simtime() - t0 < limit do
		proc.wait_frames(1)
		if not landed(v) then return oapi.get_simtime() - t0 end
	end
	return nil
end

local function main()
	proc.wait_frames(2)
	local A, B = V("A"), V("B")
	check("made", A and B and V("PA") and V("PB"), "two rockets on two stands")
	check("on the stands", landed(A) and landed(B), "both landed (held)")
	local a0, b0 = A:get_altitude(), B:get_altitude()
	-- full throttle: the thrust past the weight, both still held
	A:set_thrustergrouplevel(THGROUP.MAIN, 1)
	B:set_thrustergrouplevel(THGROUP.MAIN, 1)
	proc.wait_simdt(1)
	local F = A:get_thrustvector()
	local W = A:get_mass() * 9.81
	check("thrust", F.z > 1.2 * W, string.format("A's thrust %.0f kN against its weight %.0f kN", F.z / 1000, W / 1000))
	local t = leaves(A, 5)
	check("A held", t == nil and landed(B), "5 s at full throttle, both still on the stands (no release yet)")
	-- Space on A (no sequence): released, lifts off as the thrust holds the weight
	oapi.set_focusobject("A")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE)
	t = leaves(A, 3)
	check("A released", t ~= nil and t >= 0.9 and t <= 1.6, string.format("Space let A go %s s later", t and string.format("%.2f", t) or "never"))
	check("B still held", landed(B), "B, not released, still on its stand")
	-- Space on B: its first step releases the stand
	oapi.set_focusobject("B")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE)
	t = leaves(B, 3)
	check("B released", t ~= nil and t >= 0.9 and t <= 1.6, string.format("its release step let B go %s s later", t and string.format("%.2f", t) or "never"))
	check("B step", B:get_channel("stage:step") >= 1, "the release step ran")
	proc.wait_simdt(5)
	check("lift-off", A:get_altitude() - a0 > 20 and B:get_altitude() - b0 > 20, string.format("A %.0f m, B %.0f m up", A:get_altitude() - a0, B:get_altitude() - b0))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
