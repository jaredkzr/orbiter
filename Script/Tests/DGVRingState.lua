-- what DGVRingRecordTest writes down at each second and DGVRingPlaybackTest compares: the warp drive, seen from the ship
return function (v)
	local s = {}
	for _, n in ipairs({"state", "way", "field", "energy"}) do s[#s + 1] = v:get_channel("dgv:warp:" .. n) or -1 end
	return s
end
