-- [basebuilder] Cleared ground seen in the Vulkan client (Tests/Vulkan/BaseClearView.cmake):
-- an office placed among Houston's houses 150 m north of the ship, then
-- removed; a frame saved before, with it and after (BaseClearView-<n>.jpg in
-- the build tree). The client refreshes only the cells near the change (its
-- "refreshed N of M cells" log lines, checked by the CMake script).
local B = dofile("Script/Tests/BaseEditCommon.lua")
local C = dofile("Script/Tests/BaseClearCommon.lua")
local T = B.new("BaseClearView")

T.run(function()
	local h = C.earth()
	local st = vessel.get_focusinterface():get_status(2)
	local lng, lat = C.site(h, st.surf_lng, st.surf_lat, 150)
	T.check("Site", lng ~= nil, "a house 150 m north of the ship")
	if not lng then return end
	local R = oapi.get_size(h)
	oapi.set_cameramode({mode = "ground", ref = "Earth", lng = math.deg(lng), lat = math.deg(lat - 60 / R), alt = 160,
		phi = 0, tht = -1.2}) -- (over the site, looking down at it)
	proc.wait_frames(300) -- (the terrain, scatter and city in; in 120 often under half of the scatter)
	oapi.save_frame("BaseClearView-1.jpg", 960, 540)
	proc.wait_frames(5)
	local function edit_frame()
		local t0 = oapi.get_systime()
		proc.wait_frames(1)
		return oapi.get_systime() - t0
	end
	local dt0 = edit_frame()
	oapi.base_create(h, "Clear View", lng, lat)
	oapi.base_add_mesh(h, "Clear View", "BaseKit\\office", 0, 0, 0)
	local dt1 = edit_frame()
	B.settle()
	proc.wait_frames(60)
	oapi.save_frame("BaseClearView-2.jpg", 960, 540)
	proc.wait_frames(5)
	oapi.base_remove_object(h, "Clear View", 0)
	local dt2 = edit_frame()
	B.settle()
	proc.wait_frames(60)
	oapi.save_frame("BaseClearView-3.jpg", 960, 540)
	proc.wait_frames(5)
	local nb, ns = C.inside(h, lng, lat, C.office_rect(0, 0, 0))
	T.check("Back", nb + ns > 0, string.format("%d buildings, %d scatter objects under the removed office", nb, ns))
	T.log(string.format("edit frames %.1f, %.1f ms (one without: %.1f ms)", dt1 * 1000, dt2 * 1000, dt0 * 1000))
	if not T.failed then T.log("passed") end
end)
