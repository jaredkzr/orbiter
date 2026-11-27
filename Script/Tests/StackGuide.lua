-- The stack tests' pilot (StackFlightTest, StackFlightLoadTest,
-- StackCrashTest): flies the test rocket (Tests/Stacks/StackRocket) by its
-- attitude and throttle commands, as a player's keys would - the ship's
-- commands, which the core passes to the stages it has ignited. A test's
-- script, not a player feature: the sequence is run by pressing Space.

local G = {}

G.RE = 6.371e6

function G.V (n)
	local h = oapi.get_objhandle(n)
	return h and vessel.get_interface(h) or nil
end

-- the nose's elevation target [deg] by altitude: up, then over towards the horizon
function G.target (alt)
	if alt < 1000 then return 90 end
	local x = math.min(1, (alt - 1000) / 109000)
	return 90 * (1 - x ^ 0.4)
end

-- the upper stage to orbit: the nose's elevation [deg] for a vertical
-- speed that brings it level at `h` [m] (thrust `F` [N])
function G.insert (v, h, F)
	local alt = v:get_altitude()
	local r = alt + G.RE
	local s = v:get_horizonairspeedvector()
	local vs = s.y
	local vi = v:get_relativevel(v:get_gravityref())
	local vh = math.sqrt(math.max(0, vi.x * vi.x + vi.y * vi.y + vi.z * vi.z - vs * vs)) -- (inertial)
	local vsT = math.max(-150, math.min(250, (h - alt) / 40))
	local g = 3.986e14 / (r * r) - vh * vh / r
	local a = F / v:get_mass()
	local sn = ((vsT - vs) / 10 + g) / a
	return math.deg(math.asin(math.max(-0.6, math.min(0.8, sn))))
end

local function set (v, up, down, x)
	if x >= 0 then v:set_thrustergrouplevel(up, math.min(x, 1)); v:set_thrustergrouplevel(down, 0)
	else v:set_thrustergrouplevel(down, math.min(-x, 1)); v:set_thrustergrouplevel(up, 0) end
end

local function unit (x, y, z)
	local l = math.sqrt(x * x + y * y + z * z)
	return l > 0 and {x = x / l, y = y / l, z = z / l} or {x = 0, y = 0, z = 1}
end

-- one frame of attitude control: the nose to `elev` [deg] above the horizon,
-- along the way it goes (before it moves sideways: the way its -y side faces,
-- so that it pitches down from the vertical), roll held
function G.steer (v, elev)
	local hs = v:get_horizonairspeedvector()
	local az
	if hs.x * hs.x + hs.z * hs.z > 60 * 60 then az = unit(hs.x, 0, hs.z)
	else
		local m = v:horizonrot({x = 0, y = -1, z = 0}) -- (the ship's -y in the horizon frame)
		az = unit(m.x, 0, m.z)
		if m.x * m.x + m.z * m.z < 1e-6 then az = {x = 0, y = 0, z = 1} end
	end
	local e = math.rad(elev)
	local d = v:horizoninvrot({x = az.x * math.cos(e), y = math.sin(e), z = az.z * math.cos(e)})
	local w = v:get_angvel()
	local k, dd = 0.08, 0.15
	local ay, ax = math.deg(math.atan2(d.y, d.z)), math.deg(math.atan2(d.x, d.z))
	set(v, THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, k * ay - dd * math.deg(w.x))
	set(v, THGROUP.ATT_YAWRIGHT, THGROUP.ATT_YAWLEFT, k * ax + dd * math.deg(w.y))
	set(v, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT, dd * math.deg(w.z))
end

function G.release (v)
	for _, g in ipairs({THGROUP.ATT_PITCHUP, THGROUP.ATT_PITCHDOWN, THGROUP.ATT_YAWLEFT, THGROUP.ATT_YAWRIGHT, THGROUP.ATT_BANKLEFT, THGROUP.ATT_BANKRIGHT}) do
		v:set_thrustergrouplevel(g, 0)
	end
end

function G.pe (v) return (v:get_pedist() or 0) - G.RE end
function G.ap (v) return (v:get_apdist() or 0) - G.RE end

return G
