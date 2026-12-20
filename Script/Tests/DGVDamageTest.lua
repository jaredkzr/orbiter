-- DeltaGlider V M3 task 7 (Scenarios/Tests/DGVDamageTest.scn): lost parts reach the systems.
-- DV in a 400 km orbit, running. By the API (vessel:break_part, 0.5 m/s apart):
-- - the right radiator half: rad_lost 0.5, both reactors still on;
-- - the right reactor's pod: rx2_lost 1, reactor 2 scrammed and stays so (switched off and on), reactor 1 on;
-- - the left outer wing: the systems unchanged;
-- each part flagged lost, the ship lighter by its mass, its debris drifting away.

local failed = false
local function log(s) oapi.write_log("DGVDamageTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("DV")
	local function ch(n) return v:get_channel(n) end
	local function part(name)
		for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).name == name then return i end end
	end
	local function lost(i) return v:get_partinfo(i).flags % 2 == 1 end
	-- the newest piece of debris broken off DV, its distance from the ship
	local function newest()
		local n = oapi.get_debriscount()
		return n > 0 and oapi.get_debris(n - 1) or nil, n
	end
	local function dist(h) return vec.length(vec.sub(oapi.get_globalpos(h), oapi.get_globalpos(v:get_handle()))) end
	proc.wait_simdt(2)
	check("running", ch("sys:rx:rx1") == 2 and ch("sys:rx:rx2") == 2 and ch("sys:ctrl:rad_lost") == 0,
		string.format("rx1 %d rx2 %d rad_lost %.2f", ch("sys:rx:rx1"), ch("sys:rx:rx2"), ch("sys:ctrl:rad_lost")))

	local function breakoff(name)
		local i = part(name)
		local m0, d0 = v:get_mass(), oapi.get_debriscount()
		local n = i and v:break_part(i, 0.5) or 0
		proc.wait_simdt(4)
		local h, d1 = newest()
		local info = h and oapi.get_debrisinfo(h)
		local ok = i ~= nil and n >= 1 and lost(i) and d1 > d0 and info ~= nil and info.mass > 10 and m0 - v:get_mass() > 10 and dist(h) > 1
		check("break " .. name, ok, string.format("part %s: %d parts off, debris %d -> %d (%s, %.0f kg, %.1f m away), ship %.0f -> %.0f kg",
			tostring(i), n, d0, d1, info and info.name or "-", info and info.mass or 0, h and dist(h) or 0, m0, v:get_mass()))
	end

	breakoff("right radiator")
	check("radiator half", ch("sys:ctrl:rad_lost") == 0.5 and ch("sys:rx:rx1") == 2 and ch("sys:rx:rx2") == 2,
		string.format("rad_lost %.2f, rx1 %d rx2 %d", ch("sys:ctrl:rad_lost"), ch("sys:rx:rx1"), ch("sys:rx:rx2")))

	breakoff("right reactor pod")
	local s1 = ch("sys:rx:rx2")
	v:set_channel("sys:ctrl:rx2", 0); proc.wait_simdt(1)
	v:set_channel("sys:ctrl:rx2", 1); proc.wait_simdt(1)
	check("reactor pod", ch("sys:ctrl:rx2_lost") == 1 and s1 == 3 and ch("sys:rx:rx2") == 3 and ch("sys:rx:rx1") == 2 and ch("sys:ctrl:rx1_lost") == 0,
		string.format("rx2_lost %.0f: rx2 %d, %d after off and on; rx1 %d (rx1_lost %.0f)", ch("sys:ctrl:rx2_lost"), s1, ch("sys:rx:rx2"), ch("sys:rx:rx1"), ch("sys:ctrl:rx1_lost")))

	breakoff("left outer wing")
	check("wing", ch("sys:ctrl:rad_lost") == 0.5 and ch("sys:rx:rx1") == 2 and ch("sys:rx:rx2") == 3,
		string.format("rad_lost %.2f, rx1 %d rx2 %d", ch("sys:ctrl:rad_lost"), ch("sys:rx:rx1"), ch("sys:rx:rx2")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
