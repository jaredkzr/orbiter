-- Neutron stars (Scenarios/Tests/NeutronStarTest.scn): the pulsars of
-- Config/Systems, a binary's orbit, a vessel's orbit, their tides.

local failed = false
local function log(s) oapi.write_log("NeutronStarTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg)
	else log("FAIL " .. name .. " " .. msg); failed = true end
end
local G, MSUN, AU = 6.67259e-11, 1.98847e30, 1.495978707e11
local function sub(a, b) return {x = a.x - b.x, y = a.y - b.y, z = a.z - b.z} end
local function len(a) return math.sqrt(a.x * a.x + a.y * a.y + a.z * a.z) end

-- at rest or on a circular orbit at r [m] from body h
local function place(v, h, r, orbit)
	local st = v:get_status(2)
	st.status, st.rbody = 0, h
	st.rpos = {x = r, y = 0, z = 0}
	st.rvel = {x = 0, y = 0, z = orbit and math.sqrt(G * oapi.get_mass(h) / r) or 0}
	v:defset_status(st)
end

local function main()
	proc.wait_frames(2)
	for _, n in ipairs {"Crab Pulsar", "Vela Pulsar", "Geminga", "RX J1856.5-3754", "PSR J0437-4715", "SGR 1806-20"} do
		local h = oapi.get_objhandle(n)
		local m, r = h and oapi.get_mass(h) / MSUN or 0, h and oapi.get_size(h) or 0
		check(n, m > 1.3 and m < 1.5 and r > 1.1e4 and r < 1.3e4, string.format("%.3f Msun, %.2f km", m, r / 1e3))
	end
	local a, b = oapi.get_objhandle("PSR J0437-4715"), oapi.get_objhandle("PSR J0437-4715 B")
	local d = len(sub(oapi.get_globalpos(b), oapi.get_globalpos(a))) / AU
	check("companion", math.abs(d - 0.07403) < 1e-4, string.format("%.5f AU from the pulsar", d))

	local vela = oapi.get_objhandle("Vela Pulsar")
	local v = vessel.get_interface("DS")
	local R = 2e7
	place(v, vela, R, true)
	proc.wait_frames(2)
	local T = 2 * math.pi * math.sqrt(R ^ 3 / (G * oapi.get_mass(vela)))
	local t0, lo, hi = oapi.get_simtime(), 1e30, 0
	repeat
		proc.wait_frames(1)
		local r = len(sub(v:get_globalpos(), oapi.get_globalpos(vela)))
		lo, hi = math.min(lo, r), math.max(hi, r)
	until oapi.get_simtime() - t0 > T
	check("orbit", hi - lo < 1e-3 * R, string.format("a turn in %.1f s, %.1f to %.1f km", T, lo / 1e3, hi / 1e3))

	-- 0.02 AU out, in steps of 2 s: the surface there would turn at 700 c;
	-- the vessel is not carried round with it
	R = 0.02 * AU
	place(v, vela, R, true)
	oapi.set_tacc(100)
	proc.wait_frames(150)
	oapi.set_tacc(1)
	proc.wait_frames(3) -- (a vessel placed in a long step is carried over it)
	local r, vm = len(sub(v:get_globalpos(), oapi.get_globalpos(vela))), len(sub(v:get_globalvel(), oapi.get_globalvel(vela)))
	check("warp", math.abs(r / R - 1) < 1e-3 and math.abs(vm / math.sqrt(G * oapi.get_mass(vela) / R) - 1) < 1e-2,
		string.format("%.6g km out, %.1f km/s", r / 1e3, vm / 1e3))

	-- 1000 km out: torn apart
	local w = vessel.get_interface("LOW")
	local n0 = oapi.get_debriscount()
	place(w, vela, 1e6, true)
	proc.wait_frames(20)
	check("tides", oapi.get_debriscount() > n0, (oapi.get_debriscount() - n0) .. " pieces")

	-- a trip there: its default arrival, clear of the tides
	oapi.reltrip_set(v:get_handle(), {target = "Vela Pulsar"})
	local alt = oapi.reltrip_info(v:get_handle()).alt
	check("arrival", math.abs(alt / AU - 0.02) < 1e-3, string.format("%.4f AU by default", alt / AU))
end

local ok, err = pcall(main)
if not ok then log("FAIL error " .. tostring(err)); failed = true end
log(failed and "FAIL" or "PASS all")
oapi.exit(failed and 1 or 0)
