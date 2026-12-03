-- [r19] task 6.4: the test pilot of Creator.StackPad19 (Tests/Creator/StackPad19.input; ORBITER_CREATOR_FLIGHT_SCRIPT):
-- the Shuttle-like stack flown from the hangar's launch pad. The input script presses the keys (Space releases it from the
-- stand and ignites it, the throttle opened); this pilot only holds its nose straight up once it is off the stand, by the
-- ship's attitude commands (which reach the main engines' and the boosters' gimbals), as a player steering would: the
-- main engines' thrust passes beside the stack's centre of gravity (task 6.3), so left alone it pitches over. A test's
-- pilot, not a player feature: nothing flies the ship for the player.

local function set (v, up, down, x)
	if x >= 0 then v:set_thrustergrouplevel(up, math.min(x, 1)); v:set_thrustergrouplevel(down, 0)
	else v:set_thrustergrouplevel(down, math.min(-x, 1)); v:set_thrustergrouplevel(up, 0) end
end

-- one frame: the local vertical in the ship's frame, its nose (+z) turned to it (proportional, integral - the trim the
-- off-axis thrust needs - and rate damping); the roll damped
local I = { p = 0, y = 0 }
local function hold (v, dt)
	local d = v:horizoninvrot({ x = 0, y = 1, z = 0 })
	local w = v:get_angvel()
	local ay, ax = math.deg(math.atan2(d.y, d.z)), math.deg(math.atan2(d.x, d.z))
	local k, ki, dd = 0.05, 0.01, 0.3
	I.p = math.max(-0.6, math.min(0.6, I.p + ki * ay * dt))
	I.y = math.max(-0.6, math.min(0.6, I.y + ki * ax * dt))
	set(v, THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, k * ay + I.p - dd * math.deg(w.x))
	set(v, THGROUP.ATT_YAWRIGHT, THGROUP.ATT_YAWLEFT, k * ax + I.y + dd * math.deg(w.y))
	set(v, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT, 0.3 * math.deg(w.z))
end

local held = true
while true do
	proc.wait_frames(1)
	local v = vessel.get_focusinterface()
	if v then
		local landed = v:get_flightstatus() % 2 == 1
		if held and not landed then held = false; oapi.write_log("StackPad19Pilot: off the stand: holding the nose up") end
		if not held then hold(v, oapi.get_simstep()) end
	end
end
