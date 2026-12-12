-- [basebuilder] Live base edits seen in the Vulkan client (Tests/Vulkan/BaseEditView.cmake):
-- a base made beside the ship, a large pad and a hangar added, the hangar
-- moved; a frame saved before the edits, after them and after the move
-- (BaseEditView-<n>.jpg in the build tree). No frame from an edit's to 30
-- after it takes 50 ms or more with rendering. The CMake script checks the client's log.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditView")

T.run(function()
	local hM = B.moon()
	proc.wait_frames(400) -- (the terrain in)
	oapi.save_frame("BaseEditView-1.jpg", 960, 540)
	proc.wait_frames(5)
	-- (the worst of the edit's frame and the 30 after it: the edit is made at the end of
	-- its frame, the client makes the base's visual again in the next - acceptance found
	-- 60 ms there, the base's meshes read again, while the edit's own frame took 6 ms)
	local function edit_frame()
		local worst = 0
		for _ = 1, 31 do
			local t0 = oapi.get_systime()
			proc.wait_frames(1)
			worst = math.max(worst, oapi.get_systime() - t0)
		end
		return worst
	end
	local dt0 = edit_frame() -- (a frame without an edit)
	oapi.base_create(hM, "Edit View", B.SITE_LNG, B.SITE_LAT)
	local dt1 = edit_frame()
	B.settle()
	oapi.base_add_pad(hM, "Edit View", "large", -60, 0, 0)
	oapi.base_add_mesh(hM, "Edit View", "BaseKit\\hangar", 40, 70, 0)
	local dt2 = edit_frame()
	B.settle()
	proc.wait_frames(300)
	oapi.save_frame("BaseEditView-2.jpg", 960, 540)
	proc.wait_frames(5)
	oapi.base_move_object(hM, "Edit View", 1, -40, 160, 0.6)
	local dt3 = edit_frame()
	B.settle()
	proc.wait_frames(300)
	oapi.save_frame("BaseEditView-3.jpg", 960, 540)
	proc.wait_frames(5)
	-- a base of 20 pieces (habs, garages, ISRU, a dome): a piece moved there
	local n = 0
	for row = 0, 2 do
		for col = 0, 3 do
			if oapi.base_add_mesh(hM, "Edit View", "BaseKit\\space_hab_moon", 150 + row * 60, -60 + col * 33.4, 0) then n = n + 1 end
		end
	end
	for _, p in ipairs({ { "space_garage", 330, -60 }, { "space_garage", 330, 0 }, { "space_isru_moon", 330, 60 },
		{ "space_dome", 150, 120 }, { "space_comms", 210, 120 }, { "space_greenhouse", 270, 120 } }) do
		if oapi.base_add_mesh(hM, "Edit View", "BaseKit\\" .. p[1], p[2], p[3], 0) then n = n + 1 end
	end
	B.settle()
	proc.wait_frames(60)
	oapi.base_move_object(hM, "Edit View", 1, -40, 170, 0.6)
	local dt4 = edit_frame()
	B.settle()
	T.check("BigBase", #oapi.base_objects(hM, "Edit View") >= 20, string.format("%d pieces added (%d objects)", n, #oapi.base_objects(hM, "Edit View")))
	oapi.base_move_object(hM, "Edit View", 1, -40, 160, 0.6) -- (back, as the frames saved)
	B.settle()
	local hb = B.base("Edit View")
	T.check("Made", hb ~= nil and oapi.get_basepadcount(hb) == 1 and #oapi.base_objects(hM, "Edit View") >= 2, "the base, a pad and the hangar")
	T.check("EditFrames", math.max(dt1, dt2, dt3, dt4) < 0.05, string.format("the edits' worst frames took %.1f, %.1f, %.1f ms, %.1f ms on a base of 20 pieces (one without: %.1f ms)", dt1 * 1000, dt2 * 1000, dt3 * 1000, dt4 * 1000, dt0 * 1000))
	if not T.failed then T.log("passed") end
end)
