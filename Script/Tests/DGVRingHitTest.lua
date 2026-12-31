-- The DeltaGlider V's warp drive hit by others (Scenarios/Tests/DGVRingHitTest.scn): four ships with their rings out, a
-- crate or a glider drifting at each along the ship's axis from ahead.
-- HA: a crate at the ring's side: it is stopped and the ship pushed, nothing breaks. HB: a crate between the wing and the
-- ring: it goes through. HC, its ring half out: a crate where the ring will close: through. HD: a glider at 12 m/s at the
-- ring's side: the drive is torn loose, the ship's fins stay on.
local failed = false
local function log(s) oapi.write_log("DGVRingHitTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, n) return v:get_channel(n) or -1 end
-- b in a's frame: where, how fast
local function rel(a, b)
	local R, sa, sb = a:get_rotationmatrix(), a:get_status(2), b:get_status(2)
	return mat.tmul(R, vec.sub(sb.rpos, sa.rpos)), mat.tmul(R, vec.sub(sb.rvel, sa.rvel))
end
local function put(a, b, at, speed)
	local R, s, t = a:get_rotationmatrix(), a:get_status(2), b:get_status(2)
	t.rpos, t.rvel = vec.add(s.rpos, mat.mul(R, at)), vec.add(s.rvel, mat.mul(R, {x = 0, y = 0, z = -speed}))
	t.arot, t.vrot = s.arot, {x = 0, y = 0, z = 0}
	b:defset_status(t)
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local function main()
	local S, P = {}, {}
	for _, k in ipairs{"A", "B", "C", "D"} do S[k], P[k] = vessel.get_interface("H" .. k), vessel.get_interface("P" .. k) end
	proc.wait_frames(5)
	check("rings", ch(S.A, "dgv:warp:way") == 1 and ch(S.D, "dgv:warp:way") == 1 and math.abs(ch(S.C, "dgv:warp:way") - 0.45) < 0.01, "out; HC's half way")
	S.C:set_channel("sys:ctrl:wd_hold", 1)
	put(S.A, P.A, {x = 10.2, y = 0.6, z = 6}, 1)
	put(S.B, P.B, {x = 5.2, y = -2.3, z = 6}, 1)
	put(S.C, P.C, {x = 1.0, y = -4.6, z = 6}, 1)
	put(S.D, P.D, {x = 17.5, y = 0.6, z = 28}, 12)
	proc.wait_simdt(1.5)
	local _, v = rel(S.A, P.A)
	check("coming", math.abs(v.z + 1) < 0.05, string.format("%.2f m/s towards the ring", v.z))
	proc.wait_simdt(10.5)
	local p, w = rel(S.A, P.A)
	check("stopped", p.z > 0.4 and w.z > -0.3, string.format("the crate at %.1f %.1f %.1f, %.2f m/s", p.x, p.y, p.z, w.z))
	check("whole", lost(S.A) == 0 and ch(S.A, "dgv:payloads") == 1 and ch(S.A, "dgv:warp:state") ~= 7, "nothing broken")
	local turn = vec.length(S.A:get_angvel())
	check("pushed", turn > 1e-5, string.format("the ship turns at %.5f rad/s", turn))
	p, w = rel(S.B, P.B)
	check("through", p.z < -3 and math.abs(w.z + 1) < 0.1, string.format("between wing and ring: at %.1f, %.2f m/s", p.z, w.z))
	p, w = rel(S.C, P.C)
	check("half", p.z < -3 and math.abs(w.z + 1) < 0.1, string.format("where the ring is not yet: at %.1f, %.2f m/s", p.z, w.z))
	check("torn", ch(S.D, "dgv:payloads") == 0, "a glider at 12 m/s tears the drive loose")
	local spin = vec.length(S.D:get_angvel())
	check("spin", spin < 0.5, string.format("the ship turns at %.3f rad/s afterwards", spin))
	check("fins", lost(S.D) == 0, string.format("%d parts of the ship lost", lost(S.D)))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
