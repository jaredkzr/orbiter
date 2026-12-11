-- [basebuilder] Live base edits seen in the Vulkan client (Tests/Vulkan/BaseEditView.cmake):
-- a base made beside the ship, a large pad and a hangar added, the hangar
-- moved; a frame saved before the edits, after them and after the move
-- (BaseEditView-<n>.jpg in the build tree). The frame that makes an edit
-- takes < 50 ms with rendering. The CMake script checks the client's log.
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new("BaseEditView")

T.run(function()
	local hM = B.moon()
	proc.wait_frames(400) -- (the terrain in)
	oapi.save_frame("BaseEditView-1.jpg", 960, 540)
	proc.wait_frames(5)
	local function edit_frame()
		local t0 = oapi.get_systime()
		proc.wait_frames(1)
		return oapi.get_systime() - t0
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
	local hb = B.base("Edit View")
	T.check("Made", hb ~= nil and oapi.get_basepadcount(hb) == 1 and #oapi.base_objects(hM, "Edit View") == 2, "the base, a pad and the hangar")
	T.check("EditFrames", math.max(dt1, dt2, dt3) < 0.05, string.format("the edits' frames took %.1f, %.1f, %.1f ms (one without: %.1f ms)", dt1 * 1000, dt2 * 1000, dt3 * 1000, dt0 * 1000))
	if not T.failed then T.log("passed") end
end)
