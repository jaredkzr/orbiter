-- The Shuttle's ascent (Scenarios/Tests/StackAscentTest.scn): Atlantis and
-- its docked stack launched by the ascent autopilot must stage as always,
-- with the damage model on or off: the boosters undocked at their
-- separation (2 min after liftoff), the tank after main engine cut-off,
-- nothing torn away before (launch loads, staging), and the orbiter and its
-- payload whole and together.

local failed = false
local function log(s) oapi.write_log("StackAscentTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function iface(n)
	local h = oapi.get_objhandle(n)
	return h and vessel.get_interface(h) or nil
end

-- (the orbiter's tank port: removed at tank separation)
local function docked(v, i)
	local h = v:get_dockhandle(i)
	return h ~= nil and v:get_dockstatus(h) ~= nil
end

local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local function main()
	proc.wait_frames(2)
	local A, ET = vessel.get_interface("STS-101"), vessel.get_interface("STS-101_ET")
	local dmg = A:get_damagemodel() ~= 0
	log("damage model " .. (dmg and "on" or "off"))
	local car = A:get_attachmenthandle(false, 0)
	check("setup", docked(A, 1) and docked(ET, 1) and docked(ET, 2) and A:get_attachmentstatus(car) ~= nil, "stack docked, Carina in the bay")
	local tSRB, tET, tLift
	local maxAlt, worst = 0, 0
	local nextLog = 0
	while oapi.get_simtime() < 700 do
		proc.wait_frames(1)
		local t = oapi.get_simtime()
		local alt = A:get_altitude()
		maxAlt = math.max(maxAlt, alt)
		if not tLift and A:get_flightstatus() % 2 == 0 then tLift = t end
		local srbs = (docked(ET, 1) and 1 or 0) + (docked(ET, 2) and 1 or 0)
		if not tSRB and srbs < 2 then
			tSRB = t
			log(string.format("boosters off at %.1f s (%d left), %.0f m, %.0f m/s", t, srbs, alt, A:get_airspeed()))
		end
		if not tET and not docked(A, 1) then
			tET = t
			log(string.format("tank off at %.1f s, %.0f m, %.0f m/s", t, alt, A:get_airspeed()))
		end
		for _, n in ipairs({"STS-101", "STS-101_ET", "STS-101-SRB1", "STS-101-SRB2", "Carina"}) do
			local v = iface(n)
			-- (the boosters and tank on their own after separation: theirs)
			local mine = n == "STS-101" or n == "Carina" or (n == "STS-101_ET" and not tET) or (n:find("SRB") and not tSRB)
			if v and mine then worst = math.max(worst, lost(v)) end
		end
		if t >= nextLog then
			log(string.format("t %.0f: %.0f m, %.0f m/s, Mach %.2f, q %.0f Pa, status %d", t, alt, A:get_airspeed(), A:get_machnumber(), A:get_dynpressure(), A:get_flightstatus()))
			nextLog = t + 20
		end
		if tET and t > tET + 5 then break end
	end
	check("liftoff", tLift ~= nil and tLift < 10, string.format("at %.1f s", tLift or -1))
	-- (the autopilot lights the boosters at 4 s: separation 126 s after)
	check("boosters", tSRB ~= nil and tSRB > 125 and tSRB < 140, string.format("separated at %.1f s", tSRB or -1))
	check("tank", tET ~= nil and tSRB ~= nil and tET > tSRB + 200, string.format("separated at %.1f s", tET or -1))
	check("whole", worst == 0, string.format("no parts lost on the stack before separation, nor on the orbiter (%d)", worst))
	check("payload", A:get_attachmentstatus(car) ~= nil, "Carina still in the bay")
	check("ascent", maxAlt > 80e3, string.format("climbed to %.0f km", maxAlt / 1000))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
