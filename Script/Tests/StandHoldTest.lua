-- [stages] The launch stand holds a docked stack (Scenarios/Tests/StandHoldTest.scn,
-- Src/Orbiter/StandHold.h): the stack test rocket set on the stand's top, held
-- 30 s without sagging or drifting (also after Space at a closed throttle has
-- run the first step), released once the throttle is opened (1 s after the
-- thrust passes the weight), clean off the stand; the stand stays put, and
-- nothing breaks (damage off, and on: Damage.StandHoldTest).

local failed = false
local function log(s) oapi.write_log("StandHoldTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function V(n) local h = oapi.get_objhandle(n); return h and vessel.get_interface(h) or nil end
local function sub(a, b) return { x = a.x - b.x, y = a.y - b.y, z = a.z - b.z } end
local function len(a) return math.sqrt(a.x * a.x + a.y * a.y + a.z * a.z) end
local function equ(v) local a, b = v:get_equpos(); if type(a) == "table" then return a.lng or a[1] or a.x, a.lat or a[2] or a.y end return a, b end
local function landed(v) return v:get_flightstatus() % 2 == 1 end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end
-- the stand's hold point (global)
local function hold(P)
	local pos = P:get_attachmentparams(P:get_attachmenthandle(false, 0))
	return P:local2global(pos)
end
-- where R is, seen from the stand (both turn with the Earth: the distance and the heights)
local function seat(R, P) return len(sub(R:get_globalpos(), hold(P))), R:get_altitude() - P:get_altitude() end

local function main()
	proc.wait_frames(2)
	local R, S1, P = V("R"), V("R-s1"), V("R-bl")
	P = V("P")
	S1 = V("R-s1")
	check("made", R and S1 and P and V("R-bl") and V("R-br"), "the ship, its stack and the stand")
	log("damage model " .. (R:get_damagemodel() ~= 0 and "on" or "off"))
	-- on the stand: the first stage's gear (its lowest points) on the stand's top
	local a, b, c = S1:get_touchdownpoints()
	local g = { x = (a.x + b.x + c.x) / 3, y = (a.y + b.y + c.y) / 3, z = (a.z + b.z + c.z) / 3 }
	local off = len(sub(S1:local2global(g), hold(P)))
	check("on the stand", off < 0.05 and landed(R), string.format("the first stage's gear %.3f m from the stand's hold point, landed %s", off, tostring(landed(R))))
	local d0, h0 = seat(R, P)
	local lng0, lat0 = equ(P)
	local pa0 = P:get_altitude()
	-- 30 s: no sag, no drift (Space at a closed throttle at 20 s: the first step runs, nothing lifts)
	local t0 = oapi.get_simtime()
	local worst, spaced = 0, false
	while oapi.get_simtime() - t0 < 30 do
		proc.wait_frames(1)
		if not spaced and oapi.get_simtime() - t0 > 20 then
			R:set_thrustergrouplevel(THGROUP.MAIN, 0)
			oapi.simulatebufferedkey(OAPI_KEY.SPACE)
			spaced = true
		end
		local d, h = seat(R, P)
		worst = math.max(worst, math.abs(d - d0), math.abs(h - h0))
		if not landed(R) then break end
	end
	check("held", landed(R) and worst < 0.01, string.format("30 s on the stand, moved at most %.4f m (landed %s)", worst, tostring(landed(R))))
	check("step at a closed throttle", R:get_channel("stage:step") == 1, "the first step ran, still held")
	-- full throttle: held while the thrust builds, then let go
	R:set_thrustergrouplevel(THGROUP.MAIN, 1)
	local t1 = oapi.get_simtime()
	proc.wait_simdt(0.5)
	check("hold-down", landed(R), string.format("still held %.1f s after the throttle opened", oapi.get_simtime() - t1))
	local released = nil
	while oapi.get_simtime() - t1 < 3 do
		proc.wait_frames(1)
		if not landed(R) then released = oapi.get_simtime() - t1; break end
	end
	check("released", released ~= nil and released >= 0.9 and released <= 1.5, string.format("let go %s s after the throttle opened", released and string.format("%.2f", released) or "never"))
	-- clean off the stand
	local alt0 = R:get_altitude()
	local minPitch = 90
	while oapi.get_simtime() - t1 < 12 do
		proc.wait_frames(1)
		minPitch = math.min(minPitch, R:get_pitch() * 57.2958)
	end
	local s = R:get_horizonairspeedvector()
	check("lift-off", R:get_altitude() - alt0 > 30 and s.y > 5 and minPitch > 85, string.format("up %.0f m at %.1f m/s, the nose at least %.1f deg up", R:get_altitude() - alt0, s.y, minPitch))
	check("whole", lost(R) + lost(S1) == 0 and R:get_channel("dock:aft") == 1 and V("R-bl") ~= nil and V("R-br") ~= nil, "nothing lost, the stack docked")
	-- the stand where it was
	local lng1, lat1 = equ(P)
	local moved = math.abs(lng1 - lng0) * 6.371e6 + math.abs(lat1 - lat0) * 6.371e6 + math.abs(P:get_altitude() - pa0)
	check("the stand stays", landed(P) and moved < 0.01 and lost(P) == 0, string.format("moved %.4f m, landed %s, %d parts lost", moved, tostring(landed(P)), lost(P)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
