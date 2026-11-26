-- A vessel definition lands on its gear or its belly (Scenarios/Tests/
-- VesselDefLandingTest.scn): the touchdown set follows the gear's channel.

local failed = false
local function log(s) oapi.write_log("VesselDefLandingTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function alt(v) return v:get_altitude(ALTMODE.GROUND) end
local function tdy(v) return v:get_touchdownpoints(0).pos.y end

-- hover both up by `dh`, cut the engines, wait until they are at rest
local function hop (vs, dh)
	local top, up = {}, {}
	for i, v in ipairs(vs) do top[i] = alt(v) + dh; up[i] = true; v:set_thrustergrouplevel(THGROUP.HOVER, 1) end
	local t0 = oapi.get_simtime()
	local maxa = {}
	while oapi.get_simtime() - t0 < 20 do
		proc.wait_frames(1)
		for i, v in ipairs(vs) do
			maxa[i] = math.max(maxa[i] or 0, alt(v))
			if up[i] and alt(v) > top[i] then v:set_thrustergrouplevel(THGROUP.HOVER, 0); up[i] = false end
		end
	end
	for i, v in ipairs(vs) do v:set_thrustergrouplevel(THGROUP.HOVER, 0) end
	return maxa
end

local function main()
	local gw, gb = vessel.get_interface("GW"), vessel.get_interface("GB")
	proc.wait_frames(5)
	local aw, ab = alt(gw), alt(gb)
	log(string.format("at rest: GW %.3f m (gear down), GB %.3f m (gear up)", aw, ab))
	check("sets", tdy(gw) == -2.57 and tdy(gb) == -1.5, "GW on its wheels' set, GB on its belly's")
	check("rest", aw - ab > 0.8, string.format("GW stands %.2f m higher than GB", aw - ab))
	check("steering", gw:get_nosewheelsteering() and not gb:get_nosewheelsteering(), "nose wheel steering with the gear down only")

	-- no gear down on the ground
	check("refused", not gb:do_action("gear"), "GB cannot lower its gear on the ground (enabledWhen)")
	-- its key: refused with a short message, once for a key pressed twice in a row (rate-limited)
	local function logtext()
		local f = io.open(os.getenv("ORBITER_LOG") or "Orbiter.log", "r")
		if not f then return "" end
		local t = f:read("*a"); f:close(); return t
	end
	local function count(t, pat) local n = 0; for _ in t:gmatch(pat) do n = n + 1 end return n end
	local n0 = count(logtext(), "not available now")
	oapi.set_focusobject("GB")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_frames(2)
	local t = logtext()
	check("refused key", gb:get_channel("anim:gear") == 0, "G on GB: the gear stays up")
	check("refused message", count(t, "not available now") - n0 == 1 and t:find(": not available now") ~= nil,
		string.format("one \"not available now\" message for two presses (%d)", count(t, "not available now") - n0))
	oapi.set_focusobject("GW")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G) -- (GW, the focus now: allowed - its gear is down - but undone at once)
	proc.wait_frames(2)
	local gk = gw:get_channel("anim:gear")
	gw:set_channel("anim:gear", 1)
	oapi.set_focusobject("CAM") -- (the focus vessel's hover follows the user's controls)
	proc.wait_frames(10)
	check("key", gk < 1, string.format("GW's G key moves its gear (%.4f)", gk))

	-- hop and land again: each on its own set
	local maxa = hop({gw, gb}, 2.5)
	local aw2, ab2 = alt(gw), alt(gb)
	log(string.format("after the hop (up to %.2f, %.2f m): GW %.3f m, GB %.3f m", maxa[1], maxa[2], aw2, ab2))
	check("hop", maxa[1] > aw + 2 and maxa[2] > ab + 2, "both left the ground")
	check("land", math.abs(aw2 - aw) < 0.1 and gw:get_flightstatus() % 2 == 1, string.format("GW landed on its wheels (%.3f m)", aw2))
	check("land", math.abs(ab2 - ab) < 0.1 and gb:get_flightstatus() % 2 == 1, string.format("GB landed on its belly (%.3f m)", ab2))

	-- GW raises its gear on the ground: it settles onto its belly
	check("raise", gw:do_action("gear"), "GW raises its gear on the ground")
	proc.wait_simdt(10)
	local aw3 = alt(gw)
	check("raise", gw:get_channel("anim:gear") == 0 and tdy(gw) == -1.5, "the gear is up, the belly set in use")
	check("raise", math.abs(aw3 - ab2) < 0.1, string.format("GW settled onto its belly (%.3f m, GB %.3f m)", aw3, ab2))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
