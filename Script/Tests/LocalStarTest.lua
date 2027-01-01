-- The light a ship's systems see and the air outside it
-- (Scenarios/Tests/LocalStarTest.scn): from the star of the system it is in,
-- next to none between the stars; oxygen only where the planet's air has it.

local failed = false
local function check(name, cond, msg)
	oapi.write_log("LocalStarTest: " .. (cond and "PASS " or "FAIL ") .. name .. " " .. msg)
	if not cond then failed = true end
end
local AU, SUN = 149597870700, 1361.0

local function main()
	local function at(name)
		local v = vessel.get_interface(name)
		oapi.set_focusobject(v:get_handle())
		proc.wait_frames(8)
		return v
	end
	for _, c in ipairs({{"Earth-high", "Sun", 1}, {"Proxima-high", "Proxima", 0.0}, {"Trappist-high", "TRAPPIST-1", 0.0}, {"Nyx-far", "Hemera", 0.0108}}) do
		local v = at(c[1])
		local d = vec.length(vec.sub(v:get_globalpos(), oapi.get_globalpos(oapi.get_objhandle(c[2]))))
		local lum = v:get_channel("sys:env:sun") / SUN * (d / AU) ^ 2 -- (the luminosity that light means)
		-- (red dwarfs: 0.0015 and 0.00055 of the Sun)
		local lo, hi = c[3] * 0.999, c[3] * 1.001
		if c[2] == "Proxima" then lo, hi = 0.0014, 0.0017 elseif c[2] == "TRAPPIST-1" then lo, hi = 0.0005, 0.0006 end
		check("light " .. c[1], lum >= lo and lum <= hi, string.format("%.1f W/m2, a star of %.5f Suns at %.4f AU", v:get_channel("sys:env:sun"), lum, d / AU))
	end
	-- two suns: the luminosities seen close by each, added up between them
	local function near(name, star) local v = at(name); return v, v:get_channel("sys:env:sun") / SUN, vec.length(vec.sub(v:get_globalpos(), oapi.get_globalpos(oapi.get_objhandle(star)))) / AU end
	local _, fa, da = near("AlphaA-near", "AlphaCentauriA")
	local _, fb, db = near("AlphaB-near", "AlphaCentauriB")
	local m, fm = near("Alpha-between", "AlphaCentauriA")
	local function far(star) return vec.length(vec.sub(m:get_globalpos(), oapi.get_globalpos(oapi.get_objhandle(star)))) / AU end
	local a, b = fa * da ^ 2 / far("AlphaCentauriA") ^ 2, fb * db ^ 2 / far("AlphaCentauriB") ^ 2
	check("two suns", math.abs(fm / (a + b) - 1) < 0.005 and b > 0.05 * a and a > 0.05 * b, string.format("%.2f W/m2: %.2f (%.3f Suns, %.2f AU) and %.2f (%.3f Suns, %.2f AU)", fm * SUN, a * SUN, fa * da ^ 2, far("AlphaCentauriA"), b * SUN, fb * db ^ 2, far("AlphaCentauriB")))
	local f = at("Deep"):get_channel("sys:env:sun")
	check("light between stars", f < 1e-3, string.format("%.3g W/m2", f))
	for _, c in ipairs({{"On-Earth", 0.205, 0.215}, {"On-Mars", 0.0005, 0.003}, {"On-Titan", 0, 0}}) do
		local o = at(c[1]):get_channel("sys:env:o2")
		check("air " .. c[1], o >= c[2] and o <= c[3], string.format("%.4f oxygen", o))
	end
end
local ok, err = xpcall(main, debug.traceback)
if not ok then oapi.write_log("LocalStarTest: ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
