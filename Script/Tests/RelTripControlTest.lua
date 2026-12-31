-- The trip autopilot as its MFD uses it (Scenarios/Tests/RelTripControlTest.scn):
-- a trip time that can't be made refused; the drive steady under a plain time
-- warp of 100; the trip's figures kept to after the arrival, the time warp
-- back to 1; braking to rest; a vessel in low
-- lunar orbit; a planet of another star.

local failed = false
local function log(s) oapi.write_log("RelTripControlTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C, G0, YEAR = 299792458.0, 9.80665, 365.25 * 86400
local AU = 1.495978707e11

local function until_(cond, limit)
	local t0 = oapi.get_systime()
	repeat proc.wait_frames(1) until cond() or oapi.get_systime() - t0 > (limit or 20)
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("T1")
	local hv = v:get_handle()

	-- 1. a trip time too short: refused, nothing engaged
	oapi.reltrip_set(hv, {target = "Mars", arrival = "orbit", alt = 500e3, accel = 1000 * G0, time = 600})
	check("tooshort", not oapi.reltrip_engage(hv, true) and oapi.reltrip_info(hv).phase == "Idle",
		"refused: " .. oapi.reltrip_info(hv).message)

	-- 2. to Mars at a time warp of 100 set once: held until the arrival nears
	oapi.reltrip_set(hv, {target = "Mars", arrival = "orbit", alt = 500e3, accel = 1000 * G0})
	check("engage", oapi.reltrip_engage(hv, true), "engaged")
	oapi.set_tacc(100)
	until_(function() return oapi.reltrip_info(hv).phase == "Accelerating" end)
	local plan = oapi.reltrip_profile(hv)
	proc.wait_frames(5)
	local errmax, warpmin, off, last, back, ri = 0, 1e9, 0, 0, false
	until_(function()
		ri = oapi.reltrip_info(hv)
		if ri.phase == "Arrived" or ri.phase == "No trip" then return true end
		if ri.time > 600 then
			errmax = math.max(errmax, math.deg(ri.atterr))
			warpmin = math.min(warpmin, oapi.get_tacc())
			if not oapi.get_relstate(hv).drive then off = off + 1 end
		end
		local p = oapi.reltrip_profile(hv)
		if p then
			if p.elapsed < last - 1 then back = true end
			last = p.elapsed
		end
		return false
	end, 60)
	check("steady", errmax < 2 and warpmin > 99, string.format("attitude within %.3f deg, time warp %g or more", errmax, warpmin))
	check("arrived", ri.phase == "Arrived", ri.phase)
	proc.wait_frames(5)
	local p = oapi.reltrip_profile(hv)
	check("kept", p and math.abs(p.time / plan.time - 1) < 0.02 and p.vmax == plan.vmax and p.dv == plan.dv,
		string.format("planned %.0f s, flown %.0f s; %.8f c, kept %.8f c; dv %.8f c, kept %.8f c", plan.time, p and p.time or 0, plan.vmax / C, p and p.vmax / C or 0, plan.dv / C, p and p.dv / C or 0))
	check("used", p and math.abs(p.used / p.dv - 1) < 0.05, string.format("driven %.4f c of %.4f c planned", p.used / C, p.dv / C))
	check("forward", not back, "the way along the trip only grows")
	check("warpoff", oapi.get_tacc() == 1 and oapi.get_shipwarp() == 0, "real time after the arrival")
	-- (other settings: the arrival's message and figures go)
	oapi.reltrip_set(hv, {target = "Moon", arrival = "rest", alt = 1e6, accel = 1000 * G0})
	ri = oapi.reltrip_info(hv)
	check("stale", ri.phase == "Idle" and ri.message == "", "a new target: idle again")

	-- 3. on the way to the Moon, brought to rest relative to it
	v = vessel.get_interface("T2")
	hv = v:get_handle()
	oapi.set_focusobject(hv)
	oapi.reltrip_set(hv, {target = "Mars", arrival = "orbit", alt = 500e3, accel = 1000 * G0})
	oapi.reltrip_engage(hv, true)
	oapi.set_tacc(100)
	until_(function() return oapi.reltrip_info(hv).speed > 0.02 * C end, 30)
	local v0 = oapi.reltrip_info(hv).speed
	check("stop", oapi.reltrip_stop(hv), "braking")
	oapi.set_tacc(100)
	until_(function() return oapi.reltrip_info(hv).phase == "Idle" end, 30)
	ri = oapi.reltrip_info(hv)
	check("atrest", ri.phase == "Idle" and ri.speed < 100, string.format("from %.4f c to %.2f m/s: %s", v0 / C, ri.speed, ri.message))

	-- 4. to a vessel in low orbit about the Moon: not through the Moon
	v = vessel.get_interface("T4")
	hv = v:get_handle()
	oapi.set_focusobject(hv)
	oapi.reltrip_set(hv, {target = "M1", arrival = "rest", alt = 1000, accel = 10 * G0})
	oapi.reltrip_engage(hv, true)
	until_(function()
		ri = oapi.reltrip_info(hv)
		if ri.time > 120 and oapi.get_tacc() < 100 then oapi.set_tacc(100) end
		return ri.phase == "Arrived" or ri.phase == "No trip"
	end, 30)
	check("vessel", ri.phase == "Arrived" and ri.distance < 1500 and ri.speed < 5,
		string.format("%s: %.0f m from it, %.2f m/s", ri.phase, ri.distance, ri.speed))
	oapi.set_tacc(1)

	-- 5. a planet of another star, from deep space
	v = vessel.get_interface("T3")
	hv = v:get_handle()
	oapi.set_focusobject(hv)
	local st = v:get_status(2)
	st.status = 0
	st.rbody = oapi.get_objhandle("Sun")
	st.rpos = {x = 2000 * AU, y = 0, z = 0}
	st.rvel = {x = 0, y = 0, z = 0}
	v:defset_status(st)
	proc.wait_frames(10)
	local hb = oapi.get_objhandle("ProximaCentaurib") or oapi.get_objhandle("Proxima b") or oapi.get_objhandle("TRAPPIST-1e")
	check("planet", hb ~= nil, "a planet of another star")
	if hb then
		oapi.reltrip_set(hv, {target = hb, arrival = "orbit", alt = 1000e3, accel = G0})
		ri = oapi.reltrip_info(hv)
		log(string.format("%s: %.4f ly, plan %s, %.4f years", oapi.get_objname(hb), ri.distance / (C * YEAR), tostring(ri.ok), ri.time / YEAR))
		check("planetplan", ri.ok, "planned")
		oapi.reltrip_engage(hv, true)
		oapi.set_shipwarp(1e7)
		until_(function() ri = oapi.reltrip_info(hv); return ri.phase == "Arrived" or ri.phase == "No trip" end, 60)
		local R = oapi.get_size(hb)
		check("planetorbit", ri.phase == "Arrived" and math.abs(ri.distance - R - 1000e3) < 100e3,
			string.format("%s: %.1f km above, %.1f m/s", ri.phase, (ri.distance - R) / 1e3, ri.speed))
		-- the vessels left behind: not spun up, nor thrown out of their orbits, by the warp's steps of days
		local wmax = 0
		for _, n in ipairs({"T1", "T2", "T4", "M1"}) do
			local h = oapi.get_objhandle(n)
			local o = h and vessel.get_interface(n):get_angvel()
			wmax = math.max(wmax, o and math.sqrt(o.x^2 + o.y^2 + o.z^2) or 1e9)
		end
		local hm = oapi.get_objhandle("M1")
		local p, q = oapi.get_globalpos(hm), oapi.get_globalpos(oapi.get_objhandle("Moon"))
		local r = math.sqrt((p.x-q.x)^2 + (p.y-q.y)^2 + (p.z-q.z)^2)
		check("leftbehind", wmax < 0.1 and math.abs(r - 2000e3) < 100e3,
			string.format("the vessels left behind turn at %.3g rad/s at most; M1 %.1f km from the Moon's centre", wmax, r / 1e3))
	end
	oapi.exit(failed and 1 or 0)
end

main()
