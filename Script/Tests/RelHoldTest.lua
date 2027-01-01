-- At rest by a planet, a moon or a star (Scenarios/Tests/RelHoldTest.scn): arrived, the
-- ship stays where it stopped - at real time, over steps of a time warp - and
-- falls when the drive is disengaged.

local failed = false
local function log(s) oapi.write_log("RelHoldTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local G0 = 9.80665

local function main()
	proc.wait_frames(5)
	local v = vessel.get_interface("DV-01")
	local hv = v:get_handle()
	local function rel(h)
		local p, q = v:get_globalpos(), oapi.get_globalpos(h)
		return vec.sub(p, q)
	end
	local first = v:get_status(2)
	for _, c in ipairs({{"Earth", 1000e3}, {"Moon", 200e3}, {"Phobos", 50e3}, {"Jupiter", 10000e3}}) do
		local name, h = c[1], oapi.get_objhandle(c[1])
		local R = oapi.get_size(h)
		oapi.reltrip_engage(hv, false)
		v:defset_status(first) -- (about the Earth again)
		proc.wait_frames(5)
		oapi.reltrip_set(hv, {target = h, arrival = "rest", alt = c[2], accel = 1000 * G0})
		oapi.reltrip_engage(hv, true)
		local ri
		local t0 = oapi.get_systime()
		repeat
			proc.wait_frames(1)
			ri = oapi.reltrip_info(hv)
			if oapi.get_tacc() < 100 and ri.time > 120 and ri.phase ~= "Holding" then oapi.set_tacc(100) end
		until ri.phase == "Holding" or ri.phase == "No trip" or ri.phase == "Arrived" or oapi.get_systime() - t0 > 30
		local p0 = rel(h)
		check("arrived " .. name, ri.phase == "Holding" and math.abs(vec.length(p0) - R - c[2]) < 0.02 * c[2], string.format("%s, %.1f km up", ri.phase, (vec.length(p0) - R) / 1e3))
		for _, w in ipairs({1, 10, 100, 1000}) do
			oapi.set_tacc(w)
			local dmax = 0
			for i = 1, 400 do proc.wait_frames(1); dmax = math.max(dmax, vec.length(vec.sub(rel(h), p0))) end
			check(string.format("held %s %dx", name, w), dmax < 10 and oapi.reltrip_info(hv).phase == "Holding",
				string.format("at most %.1f m off in %.0f s, %.3f m/s", dmax, 400 * 0.02 * w, oapi.reltrip_info(hv).speed))
		end
		oapi.set_tacc(1)
		proc.wait_frames(10)
		log(oapi.reltrip_info(hv).message)
		if name == "Earth" then -- (on from there, to where the Earth is in the way: held until it is clear, not falling in)
			local m = oapi.get_objhandle("Moon")
			local up, to = vec.unit(rel(h)), vec.unit(vec.sub(oapi.get_globalpos(m), oapi.get_globalpos(h)))
			if vec.dotp(up, to) < -0.5 then
				p0 = rel(h)
				oapi.reltrip_set(hv, {target = m, arrival = "orbit", alt = 200e3, accel = 1000 * G0})
				oapi.reltrip_engage(hv, true)
				proc.wait_simdt(120)
				ri = oapi.reltrip_info(hv)
				check("waiting", ri.phase == "Aligning" and vec.length(vec.sub(rel(h), p0)) < 3000, string.format("%s: %.1f m off in two minutes", ri.message, vec.length(vec.sub(rel(h), p0))))
			else check("waiting", false, "the Moon is not behind the Earth") end
		end
	end
	-- let go: it falls
	oapi.reltrip_engage(hv, false)
	local h = oapi.get_objhandle("Jupiter")
	local d0 = vec.length(rel(h))
	proc.wait_simdt(60)
	check("let go", vec.length(rel(h)) < d0 - 1e4, string.format("%.1f km lower after a minute", (d0 - vec.length(rel(h))) / 1e3))
	-- by stars that move with others: beside each on its way, Hemera falling about a black hole at 0.07 c
	for _, c in ipairs({{"AlphaCentauriA", 1.5e11, 100}, {"Hemera", 3e9, 50e3}}) do
		local h = oapi.get_objhandle(c[1])
		oapi.reltrip_engage(hv, false)
		local st = v:get_status(2)
		st.rbody, st.status, st.rpos, st.rvel = h, 0, {x = c[2], y = 0, z = 0}, {x = 0, y = 0, z = 0}
		v:defset_status(st)
		proc.wait_frames(10)
		oapi.reltrip_set(hv, {target = h, arrival = "rest", alt = 0.9 * c[2], accel = 10000 * G0})
		oapi.reltrip_engage(hv, true)
		local t0 = oapi.get_systime()
		repeat
			proc.wait_frames(1)
			if oapi.get_tacc() < 100 and oapi.reltrip_info(hv).time > 300 then oapi.set_tacc(100) end
		until oapi.reltrip_info(hv).phase == "Holding" or oapi.get_systime() - t0 > 20
		local p0, dmax = rel(h), 0
		for _, w in ipairs({1, 10, 100}) do
			oapi.set_tacc(w)
			for i = 1, 400 do proc.wait_frames(1); dmax = math.max(dmax, vec.length(vec.sub(rel(h), p0))) end
		end
		oapi.set_tacc(1)
		check("held " .. c[1], oapi.reltrip_info(hv).phase == "Holding" and dmax < c[3], string.format("at most %.1f m off, %.0f km from it: %s", dmax, vec.length(p0) / 1e3, oapi.reltrip_info(hv).message))
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
