-- where everything of SD is, as one line: aboard or on the ground, in the ship's frame (DGVSetDown*Test)
local function state(v)
	local t = {string.format("%d payloads, %.0f kg", v:get_channel("dgv:payloads"), v:get_channel("dgv:payload"))}
	for i = 0, vessel.get_count() - 1 do
		local p = vessel.get_interface(i)
		if p:get_name() ~= "SD" then
			local q = v:global2local(oapi.get_globalpos(p:get_handle()))
			t[#t + 1] = string.format("%s %.2f %.2f %.2f", p:get_name(), q.x, q.y, q.z)
		end
	end
	table.sort(t)
	return table.concat(t, "; ")
end
-- the same but for some centimetres (rounding, the springs of the gear)
local function same(a, b)
	if a:gsub("%-?%d+%.%d+", "#") ~= b:gsub("%-?%d+%.%d+", "#") then return false end
	local x, y = {}, {}
	for n in a:gmatch("%-?%d+%.%d+") do x[#x + 1] = tonumber(n) end
	for n in b:gmatch("%-?%d+%.%d+") do y[#y + 1] = tonumber(n) end
	for i = 1, #x do if math.abs(x[i] - y[i]) > 0.06 then return false end end
	return #x == #y
end
return state, same
