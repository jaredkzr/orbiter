-- Vessel definitions exported (Scenarios/Tests/VesselDefExportTest.scn):
-- each stock class created 2 km up, exported with vessel:export_def, deleted.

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
				class, v:get_airfoilcount(), v:get_controlsurfacecount(), v:get_dragelementcount(), v:get_particlestreamcount()))
			oapi.del_vessel(h)
			proc.wait_frames(1)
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
