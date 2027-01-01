-- [basebuilder] A world session (TestWorlds/WTest, from Tests/Worlds/Templates):
-- the session knows its world, quicksaves into it with BEGIN_WORLD and a
-- snapshot of the Creator ship's design, autosaves on a timer keeping the
-- newest 5, and a save that cannot be written fails cleanly.
local C = dofile("Script/Tests/WorldChecks.lua")
local T = C.new("WorldSessionTest")

T.run(function()
	proc.wait_frames(2)
	local dir = oapi.world_dir()
	T.check("InWorld", dir:find("TestWorlds/WTest$") ~= nil, "world dir " .. dir)

	local q = oapi.world_save("quick")
	T.check("QuickPath", q ~= nil and q:find("Saves/quick%-0001%.scn$") ~= nil, "quicksave " .. tostring(q))
	local s = q and C.read(q) or ""
	local hash = s:match("SHIP WorldShip (%x+)")
	T.check("QuickInWorld", s:find("BEGIN_WORLD") and s:find("KIND quick") and s:find("BEGIN_SHIPDEFS") and hash ~= nil,
		"world and shipdefs sections (hash " .. tostring(hash) .. ")")
	T.check("Snapshot", hash ~= nil and C.exists(dir .. "/ShipDefs/WorldShip@" .. hash .. "/vessel.def"), "the design copied into the world")
	T.check("NoStockSnapshot", s:find("SHIP DeltaGlider") == nil, "stock classes are not copied")

	-- a save that cannot be written
	local moved = os.rename(dir .. "/Saves", dir .. "/Saves.away")
	local bad = oapi.world_save("quick")
	-- (the timed autosaves fail too, and say why: the player is told)
	local tw = os.time()
	while os.time() - tw < 2 do proc.wait_frames(1) end
	local why = oapi.world_save_error()
	os.rename(dir .. "/Saves.away", dir .. "/Saves")
	T.check("SaveFailsCleanly", moved and bad == nil, "no save without the Saves folder (" .. tostring(bad) .. ")")
	T.check("SaveErrorSaid", why ~= nil and why:find("save folder missing") ~= nil, "why: " .. tostring(why))

	-- autosaves every 0.01 min (ORBITER_WORLD_AUTOSAVE_MIN): the newest 5 kept
	local t0 = os.time()
	while os.time() - t0 < 8 do proc.wait_frames(1) end
	local a = C.autosaves(dir)
	T.check("AutosaveRotates", #a == 5 and a[5] >= 7, "autosaves kept: " .. #a .. ", newest " .. tostring(a[#a]))
	T.check("StartKept", C.exists(dir .. "/Saves/start.scn") and C.exists(dir .. "/Saves/quick-0001.scn"), "start and quicksave kept")
	local auto = C.read(string.format("%s/Saves/autosave-%04d.scn", dir, a[#a] or 0)) or ""
	T.check("AutosaveKind", auto:find("KIND autosave") ~= nil, "autosave marked")
	T.check("SaveErrorCleared", oapi.world_save_error() == nil, "saving again clears it: " .. tostring(oapi.world_save_error()))
end)
