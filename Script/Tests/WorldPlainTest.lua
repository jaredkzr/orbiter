-- [basebuilder] An ordinary scenario with a Creator ship: no world, and its
-- saves carry no world sections.
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldPlainTest")
T.run(function()
	proc.wait_frames(2)
	T.check("NotInWorld", oapi.world_dir() == "", "no world")
	T.check("NoWorldSave", oapi.world_save("quick") == nil, "world_save refused outside a world")
	oapi.savescenario("Tests/WorldPlainRoundtrip", "Saved by WorldPlainTest")
	local s = C.read("Scenarios/Tests/WorldPlainRoundtrip.scn") or ""
	T.check("NoWorldInPlainSave", s:find("BEGIN_SHIPS") and not s:find("BEGIN_WORLD") and not s:find("BEGIN_SHIPDEFS"), "plain save")
end)
