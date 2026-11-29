-- benchmark (design 5, M2a, 2.3.2): the 60-part kit ship's frame time, with its parts' full meshes
-- (Tests/Bench/KitSixty.scn), with their _lod1 meshes (KitSixtyLod1) and without the ship
-- (KitSixtyNone: a single light of the same size, the camera on the same path). The camera circles
-- the ship near (2.5 sizes) for BENCH_PHASE seconds, then far (12 sizes) as long: where a pick by
-- screen size would draw the _lod1 meshes. Phases are logged for analyze.py -p.
local tphase = tonumber(os.getenv("BENCH_PHASE") or "20")
local function circle(reldist, t0, tend, name)
	oapi.write_log(string.format("KITSIXTY: %s %.3f", name, oapi.get_simtime()))
	while oapi.get_simtime() < tend do
		local u = oapi.get_simtime() - t0
		oapi.set_cameramode({mode='track', trackmode='locked', reldist=reldist, phi=3.0 + 0.25 * u, tht=0.25})
		proc.wait_frames(1)
	end
end
oapi.set_cameraaperture(math.rad(50) / 2)
oapi.set_cameramode({mode='track', trackmode='locked', reldist=2.5, phi=3.0, tht=0.25})
proc.wait_simdt(5) -- (loading, the first frames)
local t0 = oapi.get_simtime()
oapi.write_log(string.format("bench: measure at %.3f", t0))
circle(2.5, t0, t0 + tphase, "near")
circle(12, t0 + tphase, t0 + 2 * tphase, "far")
oapi.write_log(string.format("bench: done at %.3f", oapi.get_simtime()))
oapi.exit(0)
