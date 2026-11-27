-- A staged ship's hard landing (Scenarios/Tests/StackDropTest.scn): the
-- test rocket lifts off on Space, tips over, drops one fairing petal while
-- docked to its stack (an action's jettison: a debris body whatever the
-- Damage option), cuts its throttle and comes down on its side.
-- Damage off: nothing breaks - the stack stays docked, no part but the
-- petal is lost. Damage on (Damage.StackDropTest): the stack comes apart
-- at its joints.

local G = dofile("Script/Tests/StackGuide.lua")
local failed = false
local function log(s) oapi.write_log("StackDropTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local function ch(v, n) if not v then return nil end local ok, x = pcall(function() return v:get_channel(n) end); return ok and x or nil end
local function pieces(src)
	local n = 0
	for i = 0, oapi.get_debriscount() - 1 do
		local d = oapi.get_debrisinfo(oapi.get_debris(i))
		if d.source == src then n = n + 1 end
	end
	return n
end
local function lost(v)
	local n = 0
	for i = 0, v:get_partcount() - 1 do if v:get_partinfo(i).flags % 2 == 1 then n = n + 1 end end
	return n
end

local function main()
	proc.wait_frames(2)
	local R = G.V("R")
	local dmg = R:get_damagemodel() ~= 0
	log("damage model " .. (dmg and "on" or "off"))
	local m0 = R:get_mass()
	R:set_thrustergrouplevel(THGROUP.MAIN, 1)
	oapi.simulatebufferedkey(OAPI_KEY.SPACE)
	local t0 = oapi.get_simtime()
	local cut, dropped, vmax = false, false, 0
	while oapi.get_simtime() - t0 < 40 do
		proc.wait_frames(1)
		local t = oapi.get_simtime() - t0
		if not R or not oapi.get_objhandle("R") then R = nil; break end
		G.steer(R, t < 2 and 90 or 35) -- (tipped over: it comes down on its side)
		local hs = R:get_horizonairspeedvector()
		local vs = hs.y
		vmax = math.max(vmax, math.sqrt(hs.x * hs.x + hs.y * hs.y + hs.z * hs.z))
		if not cut and t > 7 then
			-- a petal off while docked and flying: a debris body
			check("jettison", R:do_action("petal"), "the action ran")
			proc.wait_frames(1)
			check("jettison", pieces("R") == 1 and lost(R) == 1 and ch(R, "dock:aft") == 1,
				string.format("one petal a debris body (%d), the stack still docked", pieces("R")))
			check("jettison", math.abs(m0 - R:get_mass() - 150) < 200, string.format("the ship %.0f kg lighter (with the fuel burned)", m0 - R:get_mass()))
			R:set_thrustergrouplevel(THGROUP.MAIN, 0)
			cut = true
			dropped = true
		end
		if cut and t > 4 and R:get_flightstatus() % 2 == 1 and math.abs(vs) < 0.5 then break end
	end
		check("drop", dropped and vmax > 18, string.format("came down at %.1f m/s", vmax))
	proc.wait_simdt(3)
	local names = {"R", "R-s1", "R-bl", "R-br"}
	local alive = 0
	for _, n in ipairs(names) do if oapi.get_objhandle(n) then alive = alive + 1 end end
	local S1 = G.V("R-s1")
	R = G.V("R")
	local docks = (ch(R, "dock:aft") or 0) + (ch(S1, "dock:left") or 0) + (ch(S1, "dock:right") or 0)
	if not dmg then
		check("whole", alive == 4 and docks == 3, string.format("all four vessels, all three joints docked (%d, %d)", alive, docks))
		check("whole", R and lost(R) == 1 and pieces("R") == 1, "nothing lost but the petal")
		local any = 0
		for _, n in ipairs({"R-s1", "R-bl", "R-br"}) do local v = G.V(n); if v and lost(v) > 0 then any = any + 1 end end
		check("whole", any == 0, "the stages whole")
	else
		check("apart", docks == 0, string.format("the stack came apart at its joints (%d docked, %d vessels left)", docks, alive))
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
