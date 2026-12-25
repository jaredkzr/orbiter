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
-- ([m0b] the load channel's samples: per vessel, in the air, touching down, at rest)
local loads = {}
local function hop (vs, dh)
	local top, up = {}, {}
	local base = {}
	for i, v in ipairs(vs) do base[i] = alt(v); top[i] = alt(v) + dh; up[i] = true; v:set_thrustergrouplevel(THGROUP.HOVER, 1) end
	local t0 = oapi.get_simtime()
	local maxa = {}
	while oapi.get_simtime() - t0 < 20 do
		proc.wait_frames(1)
		for i, v in ipairs(vs) do
			-- [m0b] the load channel: in the air (engines off) ~0 g; touching
			-- down (contact, not yet at rest) the ground's push; at rest 1 g
			local ld, c, l = v:get_channel("load"), v:get_channel("contact"), v:get_flightstatus() % 2
			local s = loads[i] or { air = 0, touch = 0, touchn = 0, rest = {} }
			loads[i] = s
			-- (the load is the velocity's change over the last step: from the second step
			-- after the cut, and clear of the ground - the step that touches is the ground's)
			if c == 0 and l == 0 and not up[i] and alt(v) > base[i] + 0.3 then s.airn = (s.airn or 0) + 1; if s.airn > 2 and math.abs(ld) > s.air then s.air = math.abs(ld); s.airat = string.format("frame %d, %.2f m up, vspeed %.2f", s.airn, alt(v), v:get_channel("vspeed")) end end
			if c == 1 and l == 0 then s.touch = math.max(s.touch, ld); s.touchn = s.touchn + 1; s.last = ld end
			if l == 1 and oapi.get_simtime() - t0 > 2 then s.rest[#s.rest + 1] = ld end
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
	-- [m0b] at rest on the ground an accelerometer reads 1 g (up the vessel's y)
	for _, v in ipairs({gw, gb}) do
		local ld, lz = v:get_channel("load"), v:get_channel("loadz")
		check("load", v:get_flightstatus() % 2 == 1 and math.abs(ld - 1) < 0.02 and math.abs(lz) < 0.1,
			string.format("%s landed: load %.4f g, loadz %.4f g", v:get_name(), ld, lz))
	end
	check("steering", gw:get_nosewheelsteering() and not gb:get_nosewheelsteering(), "nose wheel steering with the gear down only")

	-- no folding of the gear under a ship that stands on it
	check("refused", not gw:do_action("gear"), "GW cannot raise its gear on the ground (enabledWhen)")
	-- its key: refused with a short message, once for a key pressed twice in a row (rate-limited)
	local function logtext()
		local f = io.open(os.getenv("ORBITER_LOG") or "Orbiter.log", "r")
		if not f then return "" end
		local t = f:read("*a"); f:close(); return t
	end
	local function count(t, pat) local n = 0; for _ in t:gmatch(pat) do n = n + 1 end return n end
	local n0 = count(logtext(), "not available now")
	oapi.set_focusobject("GW")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G)
	proc.wait_frames(2)
	local t = logtext()
	check("refused key", gw:get_channel("anim:gear") == 1, "G on GW: the gear stays down")
	check("refused message", count(t, "not available now") - n0 == 1 and t:find(": not available now") ~= nil,
		string.format("one \"not available now\" message for two presses (%d)", count(t, "not available now") - n0))
	oapi.set_focusobject("GB")
	proc.wait_frames(2)
	oapi.simulatebufferedkey(OAPI_KEY.G) -- (GB, the focus now: allowed - its gear is up - but undone at once)
	proc.wait_frames(2)
	local gk = gb:get_channel("anim:gear")
	gb:set_channel("anim:gear", 0)
	oapi.set_focusobject("CAM") -- (the focus vessel's hover follows the user's controls)
	proc.wait_frames(10)
	check("key", gk > 0, string.format("GB's G key moves its gear (%.4f)", gk))

	-- hop and land again: each on its own set
	local maxa = hop({gw, gb}, 2.5)
	local aw2, ab2 = alt(gw), alt(gb)
	log(string.format("after the hop (up to %.2f, %.2f m): GW %.3f m, GB %.3f m", maxa[1], maxa[2], aw2, ab2))
	check("hop", maxa[1] > aw + 2 and maxa[2] > ab + 2, "both left the ground")
	for i, v in ipairs({gw, gb}) do
		local s = loads[i]
		local rmin, rmax = 1e9, -1e9
		for _, x in ipairs(s.rest) do rmin = math.min(rmin, x); rmax = math.max(rmax, x) end
		log(string.format("%s load: in the air max |%.4f| g, touching down max %.3f g (%d frames), at rest %.4f..%.4f g",
			v:get_name(), s.air, s.touch, s.touchn, rmin, rmax))
		check("load", s.air < 0.05, string.format("%s falling, engines off: load at most %.4f g (%s)", v:get_name(), s.air, s.airat or ""))
		check("load", s.touchn > 0 and s.touch > 1.0, string.format("%s touching down: the ground pushes, load up to %.3f g", v:get_name(), s.touch))
		check("load", s.last and math.abs(s.last - 1) < 0.1, string.format("%s settled on its points, not yet at rest: load %.4f g (no jump to the 1 g at rest)", v:get_name(), s.last or 0))
		check("load", #s.rest > 0 and rmin > 0.98 and rmax < 1.02, string.format("%s at rest again: load %.4f..%.4f g", v:get_name(), rmin, rmax))
	end
	check("land", math.abs(aw2 - aw) < 0.1 and gw:get_flightstatus() % 2 == 1, string.format("GW landed on its wheels (%.3f m)", aw2))
	check("land", math.abs(ab2 - ab) < 0.1 and gb:get_flightstatus() % 2 == 1, string.format("GB landed on its belly (%.3f m)", ab2))

	-- GB lowers its gear on the ground: it comes up onto its wheels
	check("lower", gb:do_action("gear"), "GB lowers its gear on the ground")
	proc.wait_simdt(20)
	local ab3 = alt(gb)
	check("lower", gb:get_channel("anim:gear") == 1 and tdy(gb) == -2.57, "the gear is down, the wheels' set in use")
	check("lower", math.abs(ab3 - aw2) < 0.1, string.format("GB stands on its wheels (%.3f m, GW %.3f m)", ab3, aw2))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
