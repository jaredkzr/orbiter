-- [basebuilder] M5: the frames that make the builder's edits (Vulkan.BuilderView,
-- driven by Tests/Vulkan/BuilderView.input): an edit queued in a frame is made
-- in the next one; that frame's wall time is logged ("BuilderView: edit frame
-- N ms") for Tests/Vulkan/BuilderView.cmake to check against the 50 ms budget.
while true do
	local pending = oapi.base_edit_pending()
	local t0 = oapi.get_systime()
	proc.wait_frames(1)
	if pending > 0 then
		oapi.write_log(string.format("BuilderView: edit frame %.1f ms", (oapi.get_systime() - t0) * 1000))
	end
end
