-- Vessel definitions exported (Scenarios/Tests/VesselDefExportTest.scn):
-- each stock class created 2 km up, exported with vessel:export_def; then a
-- vessel of the exported definition, which must have the same elements.

local failed = false
local function log(s) oapi.write_log("VesselDefExportTest: " .. s) end
local function check(name, cond, msg)
	if cond then log("PASS " .. name .. " " .. msg) else log("FAIL " .. name .. " " .. msg); failed = true end
end

local classes = {
	"ShuttlePB", "ScriptPB", "DeltaGlider", "DG-S", "ShuttleA", "ShuttleA_pl",
	"Atlantis", "Atlantis_SRB", "Atlantis_Tank", "HST", "Quadcopter", "SolarSail",
	"Carina", "ISS", "LDEF", "Leonardo_mplm", "MaterialTestSphere", "Mir",
	"Module1", "Module2", "mplm", "nasa_mmu", "ProjectAlpha_ISS", "Wheel",
}
local outdir = (os and os.getenv and os.getenv("VDEF_EXPORT_DIR")) or "Testing/vdef-export"

local pb = vessel.get_interface("PB")
local report = {}

local function main()
	proc.wait_frames(2)
	for i, class in ipairs(classes) do
		local st = pb:get_status(1)
		local up = vec.unit(st.rpos)
		st.status = 0
		st.rpos = vec.add(st.rpos, vec.mul(up, 2000 + 300 * i))
		st.vrot = {x = 0, y = 0, z = 0}
		local name = "X_" .. class:gsub("[^%w]", "_")
		local h = oapi.create_vessel(name, class, st)
		check(class, h ~= nil, "created")
		if h then
			proc.wait_frames(1)
			local v = vessel.get_interface(h)
			local path = outdir .. "/" .. class .. "/vessel.def"
			local ok, notes = v:export_def(path)
			check(class, ok, "exported to " .. path)
			local bad = 0
			report[#report + 1] = "## " .. class
			for _, n in ipairs(notes) do
				report[#report + 1] = "- " .. n
				if n:find("^validation:") then bad = bad + 1 end
			end
			report[#report + 1] = ""
			check(class, bad == 0, string.format("is valid (%d items not captured)", #notes))
			-- the getters (fork additions) agree with the file's counts
			log(string.format("%s: %d airfoils, %d control surfaces, %d drag elements, %d particle streams",
				class, v:get_airfoil_count(), v:get_controlsurfacecount(), v:get_dragelementcount(), v:get_particlestreamcount()))
			-- and back: a vessel of the exported definition (TestVessels/<class>_rt
			-- in the build tree) has what the exported one has
			local fi = io.open(path)
			local text = fi and fi:read("*a")
			if fi then fi:close() end
			local rtcls = class .. "_rt"
			os.execute("mkdir -p 'TestVessels/" .. rtcls .. "'")
			local fo = io.open("TestVessels/" .. rtcls .. "/vessel.def", "w")
			if fo and text then fo:write(text); fo:close() end
			st.rpos = vec.add(st.rpos, vec.mul(up, 150))
			local h2 = oapi.create_vessel(name .. "_RT", rtcls, st)
			check(class, h2 ~= nil, "a vessel of the exported definition is made")
			if h2 then
				local w = vessel.get_interface(h2)
				local notestr = table.concat(notes, "\n")
				local function same(what, a, b, tol)
					local ok = tol and math.abs(a - b) <= tol or a == b
					if not ok then check(class, false, string.format("round trip: %s %s, from its definition %s", what, tostring(a), tostring(b))) end
					return ok
				end
				local function streams(x)
					local n = 0
					for k = 0, x:get_particlestreamcount() - 1 do if x:get_particlestreaminfo(k).kind == 0 then n = n + 1 end end
					return n
				end
				local good = true
				good = same("thrusters", v:get_thrustercount(), w:get_thrustercount()) and good
				good = same("tanks", v:get_propellantcount(), w:get_propellantcount()) and good
				good = same("docks", v:get_dockcount(), w:get_dockcount()) and good
				good = same("parent attachments", v:get_attachmentcount(true), w:get_attachmentcount(true)) and good
				good = same("child attachments", v:get_attachmentcount(false), w:get_attachmentcount(false)) and good
				good = same("lights", v:get_lightemittercount(), w:get_lightemittercount()) and good
				good = same("control surfaces", v:get_controlsurfacecount(), w:get_controlsurfacecount()) and good
				good = same("drag elements", v:get_dragelementcount(), w:get_dragelementcount()) and good
				good = same("touchdown points", v:get_touchdownpointcount(), w:get_touchdownpointcount()) and good
				good = same("empty mass", v:get_emptymass(), w:get_emptymass(), 1e-9 * v:get_emptymass()) and good
				good = same("size", v:get_size(), w:get_size(), 1e-12) and good
				local p1, p2 = v:get_pmi(), w:get_pmi()
				good = same("inertia", vec.length(vec.sub(p1, p2)), 0, 1e-9 * vec.length(p1)) and good
				if not notestr:find("made in code") then good = same("meshes", v:get_meshcount(), w:get_meshcount()) and good end
				if not notestr:find("exhaust %d+: not tied") then good = same("exhausts", v:get_exhaustcount(), w:get_exhaustcount()) and good end
				good = same("thruster particle streams", streams(v), streams(w)) and good
				if not notestr:find("not sampled") and not notestr:find("could not be sampled") and not notestr:find("force%-and%-moment") then
					good = same("airfoils", v:get_airfoil_count(), w:get_airfoil_count()) and good
				end
				check(class, good, "round trip: the definition's vessel has the same elements, mass, size and inertia")
				oapi.del_vessel(h2)
				proc.wait_frames(2)
			end
			oapi.del_vessel(h)
			proc.wait_frames(2)
		end
	end
	local f = io.open(outdir .. "/NOT_CAPTURED.md", "w")
	if f then
		f:write("# What the exporter could not capture, per class\n\n" .. table.concat(report, "\n") .. "\n")
		f:close()
	end
end

local ok, err = xpcall(main, debug.traceback)
if not ok then log("ERROR " .. tostring(err)); failed = true end
oapi.exit(failed and 1 or 0)
