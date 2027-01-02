-- what the warp trip tests share (DGVWarpTripTest, DGVWarpTripLoadTest)
local L = {failed = false}
function L.log(s) oapi.write_log(L.name .. ": " .. s) end
function L.check(name, cond, msg)
	if cond then L.log("PASS " .. name .. " " .. msg) else L.log("FAIL " .. name .. " " .. msg); L.failed = true end
end
function L.near(a, b, e) return math.abs(a - b) <= e end
function L.ch(v, n) return v:get_channel(n) or -1 end
function L.w(v, n) return L.ch(v, "dgv:warp:" .. n) end
function L.sunvel(v) return v:get_relativevel(oapi.get_objhandle("Sun")) end
function L.apart(a, b) return vec.length(vec.sub(a, b)) end
-- coasts to the lowest point over the body: its height [m] and the burn into the circular orbit there [m/s]
function L.pass(v, body, limit)
	local h = oapi.get_objhandle(body)
	local mu, R = 6.67259e-11 * oapi.get_mass(h), oapi.get_size(h)
	local t0, r, u = oapi.get_simtime()
	repeat
		proc.wait_frames(1)
		r, u = v:get_relativepos(h), v:get_relativevel(h)
	until vec.dotp(r, u) >= 0 or oapi.get_simtime() - t0 > limit
	local d = vec.length(r)
	return d - R, vec.length(u) - math.sqrt(mu / d), oapi.get_simtime() - t0
end
-- the burn said, against an instant change at the lowest point: it is aimed for its length (12 minutes at Mars), so that it
-- ends near a circle, which costs up to 3% more
function L.cost(said, b) return said > 0.98 * b and said < 1.03 * b end
function L.run(name, main)
	L.name = name
	local ok, err = xpcall(main, debug.traceback)
	if not ok then L.log("ERROR " .. tostring(err)); L.failed = true end
	oapi.exit(L.failed and 1 or 0)
end
return L
