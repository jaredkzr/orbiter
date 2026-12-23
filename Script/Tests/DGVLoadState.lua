-- what is in the bay of RL, as one line (DGVLoadRecordTest, DGVLoadPlaybackTest)
local function state(v)
	local t = {string.format("%d payloads, %.0f kg, %d passengers", v:get_channel("dgv:payloads"), v:get_channel("dgv:payload"), v:get_channel("dgv:passengers"))}
	for i = 0, vessel.get_count() - 1 do
		local p = vessel.get_interface(i)
		if p:get_name() ~= "RL" then t[#t + 1] = string.format("%s %.2f", p:get_name(), v:global2local(oapi.get_globalpos(p:get_handle())).z) end
	end
	table.sort(t)
	return table.concat(t, "; ")
end
return state
