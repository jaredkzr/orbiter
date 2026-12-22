-- DeltaGlider V M4 task 3 (Scenarios/Tests/DGVHoverTest.scn): hover stabilisation, hands off but for the switches and
-- short pushes of the stick, as from a keyboard. HV: a light ship on the Cape's runway; HM: a full one on the Moon.
-- Lift off by HOLD V/S at +5 m/s with LEVEL on, stop at 0, 60 s hands off, tilt and let go, turn and let go, HOLD ALT,
-- come down at -1.5 m/s: it lands level and the engines stop.
local failed = false
local function log(s) oapi.write_log("DGVHoverTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local deg = math.deg

local function fly(name)
	local v = vessel.get_interface(name)
	oapi.set_focusobject(v:get_handle())
	proc.wait_simdt(1)
	local function set(c, x) if not v:set_channel("sys:ctrl:" .. c, x) then check(name .. " " .. c, false, "refused") end end
	local function vs() return v:get_groundspeedvector(REFFRAME.HORIZON).y end
	local function alt() return v:get_altitude(ALTMODE.GROUND) end
	local function tilt() return math.max(math.abs(deg(v:get_pitch())), math.abs(deg(v:get_bank()))) end
	local function rate() local w = v:get_angvel(); return deg(math.sqrt(w.x * w.x + w.y * w.y + w.z * w.z)) end
	local function hold(t, f) local t0 = oapi.get_simtime(); while oapi.get_simtime() - t0 < t do proc.wait_frames(1); if f then f() end end end
	local h0 = alt()
	set("hov_level", 1); set("hov_set", 5); set("hov_vs", 1)
	hold(25)
	local up, hov = vs(), v:get_thrustergrouplevel(THGROUP.HOVER)
	check(name .. " lift off", math.abs(up - 5) < 0.3 and tilt() < 1, string.format("%.2f m/s up (5 set) after 25 s, height %.0f m, hover throttle %.0f pct, tilt %.2f deg", up, alt() - h0, 100 * hov, tilt()))
	set("hov_set", 0); hold(10)
	local a, top, tm = alt(), 0, 0
	hold(60, function() top = math.max(top, math.abs(alt() - a)); tm = math.max(tm, tilt()) end)
	check(name .. " hands off", a - h0 > 50 and top < 2 and tm < 0.5, string.format("60 s: height within %.2f m, tilt within %.2f deg", top, tm))
	-- the stick held back 4 s, sideways 4 s, let go
	v:set_adclevel(AIRCTRL.ELEVATOR, 0.5); hold(5); local p = deg(v:get_pitch()); local w1 = math.abs(vs())
	v:set_adclevel(AIRCTRL.ELEVATOR, 0); hold(8); local p0 = tilt()
	v:set_adclevel(AIRCTRL.AILERON, 0.5); hold(5); local up_ = deg(v:get_bank())
	v:set_adclevel(AIRCTRL.AILERON, 0); hold(8)
	check(name .. " tilt", math.abs(p - 10) < 1.5 and math.abs(math.abs(up_) - 10) < 1.5 and p0 < 1 and tilt() < 1 and rate() < 0.5,
		string.format("half stick back: nose %.1f deg up (V/S off by %.2f m/s), let go %.2f; half stick right: bank %.1f, let go %.2f, turning %.2f deg/s", p, w1, p0, up_, tilt(), rate()))
	local _, hdg0 = 0, deg(v:get_yaw())
	v:set_adclevel(AIRCTRL.RUDDER, 1); hold(5); local wy = deg(v:get_angvel().y)
	v:set_adclevel(AIRCTRL.RUDDER, 0); hold(5)
	check(name .. " turn", math.abs(wy) > 8 and wy < 0 and rate() < 0.5 and tilt() < 1, string.format("full pedal right: %.1f deg/s (negative: right), let go %.2f, tilt %.2f", wy, rate(), tilt()))
	-- hold alt takes over, and V/S takes it back
	v:set_navmode(NAVMODE.HOLDALT); hold(2)
	local off = v:get_channel("sys:ctrl:hov_vs"); a, top = alt(), 0
	hold(20, function() top = math.max(top, math.abs(alt() - a)) end)
	check(name .. " hold alt", off == 0 and top < 5, string.format("HOLD V/S %d, height within %.2f m in 20 s", off, top))
	set("hov_set", -1.5); set("hov_vs", 1); hold(3)
	check(name .. " back to V/S", not v:get_navmode(NAVMODE.HOLDALT) and v:get_channel("sys:ctrl:hov_vs") == 1, "HOLD ALT off")
	if alt() - h0 > 40 then set("hov_set", -6); while alt() - h0 > 25 do proc.wait_frames(1) end; set("hov_set", -1.5) end
	local t0, touch = oapi.get_simtime(), 0
	while v:get_channel("sys:ctrl:hov_vs") == 1 and oapi.get_simtime() - t0 < 60 do touch = vs(); proc.wait_frames(1) end
	hold(3)
	check(name .. " landing", v:get_groundcontact() and v:get_channel("sys:ctrl:hov_vs") == 0 and v:get_thrustergrouplevel(THGROUP.HOVER) == 0 and touch > -2.2 and tilt() < 3,
		string.format("touched at %.2f m/s, V/S off, engines %.0f pct, tilt %.2f deg", touch, 100 * v:get_thrustergrouplevel(THGROUP.HOVER), tilt()))
	set("hov_level", 0)
	-- moving the throttle takes it back
	set("hov_set", 0); set("hov_vs", 1); hold(1); hold(0.3, function() v:set_thrustergrouplevel(THGROUP.HOVER, 0.05) end)
	check(name .. " throttle", v:get_channel("sys:ctrl:hov_vs") == 0, "moved by hand: V/S goes off")
	set("hov_vs", 0); v:set_thrustergrouplevel(THGROUP.HOVER, 0)
end

local function main() proc.wait_frames(2); fly("HV"); fly("HM") end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
