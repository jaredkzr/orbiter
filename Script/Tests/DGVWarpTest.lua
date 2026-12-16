-- DeltaGlider V M2 task 7 (Scenarios/Tests/DGVWarpTest.scn): 10 000x time warp in a 400 km orbit.
-- Radiator out (the Orbit scenario's state) for two days: every channel finite every frame, no alerts, both reactors
-- on, cabin within 2 K of its set point; then the radiator stowed (D) for two more days: still finite, reactors on
-- (RX_HOT may show; no scram), cabin within 2 K.

local failed = false
local function log(s) oapi.write_log("DGVWarpTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end
local C = dofile("Script/Tests/DGVChannels.lua")

local function main()
	proc.wait_frames(2)
	local v = vessel.get_interface("WV")
	local function ch(n) return v:get_channel(n) end
	local set = ch("sys:ctrl:cabin_temp_set")
	local function run(days, phase, alertsOk)
		local t0 = oapi.get_simtime()
		local nan, alerts, rxoff, cmin, cmax, coreMax, frames = 0, 0, 0, 1e9, 0, 0, 0
		oapi.set_tacc(1e4)
		while oapi.get_simtime() - t0 < days * 86400 do
			proc.wait_frames(1)
			frames = frames + 1
			for _, c in ipairs(C.list) do local x = ch(c.name); if x == nil or x ~= x or x == math.huge or x == -math.huge then nan = nan + 1 end end
			if ch("sys:alerts") > 0 and not alertsOk() then alerts = alerts + 1 end
			if ch("sys:rx:rx1") ~= 2 or ch("sys:rx:rx2") ~= 2 then rxoff = rxoff + 1 end
			local T = ch("sys:node:cabin"); cmin = math.min(cmin, T); cmax = math.max(cmax, T)
			coreMax = math.max(coreMax, ch("sys:node:rx1_core"), ch("sys:node:rx2_core"))
		end
		oapi.set_tacc(1)
		check(phase, nan == 0 and alerts == 0 and rxoff == 0 and cmin > set - 2 and cmax < set + 2,
			string.format("%d frames over %.1f days: %d non-finite readings, %d frames with alerts not allowed, %d with a reactor not on; cabin %.1f..%.1f K (set %.0f), core max %.0f K",
				frames, (oapi.get_simtime() - t0) / 86400, nan, alerts, rxoff, cmin, cmax, set, coreMax))
	end
	check("start", ch("dgv:radiator") == 1 and ch("sys:ctrl:rad_deployed") == 1 and ch("sys:rx:rx1") == 2,
		string.format("radiator %.2f deployed %d, reactors %d/%d", ch("dgv:radiator"), ch("sys:ctrl:rad_deployed"), ch("sys:rx:rx1"), ch("sys:rx:rx2")))
	run(2, "deployed", function() return false end)
	proc.wait_frames(5)                      -- (out of warp first)
	v:send_bufferedkey(OAPI_KEY.D)
	local ts = oapi.get_simtime()
	while ch("dgv:radiator") > 0 and oapi.get_simtime() - ts < 80 do proc.wait_frames(1) end
	check("stowed", ch("dgv:radiator") == 0 and ch("sys:ctrl:rad_deployed") == 0 and ch("sys:ctrl:rad_switch") == 0,
		string.format("radiator %.2f after %.0f s (50 s to stow)", ch("dgv:radiator"), oapi.get_simtime() - ts))
	run(2, "stowed", function()
		for _, code in ipairs({"RX_HOT:rx1", "RX_HOT:rx2"}) do if ch("sys:alert:" .. code) > 0 then return ch("sys:alerts") <= 2 end end
		return false
	end)
	log(string.format("stowed for two days: RX_HOT %d/%d (allowed), cores %.0f/%.0f K", ch("sys:alert:RX_HOT:rx1"), ch("sys:alert:RX_HOT:rx2"),
		ch("sys:node:rx1_core"), ch("sys:node:rx2_core")))
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
