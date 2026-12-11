-- [basebuilder] Shared helpers of the world session tests (Tests/Worlds/Templates).
local M = {}
function M.new(test)
	local T = { failed = false }
	function T.log(s) oapi.write_log(test .. ": " .. s) end
	function T.check(name, cond, msg)
		if cond then T.log("PASS " .. name .. " " .. msg)
		else T.log("FAIL " .. name .. " " .. msg); T.failed = true end
	end
	function T.run(main)
		local ok, err = xpcall(main, debug.traceback)
		if not ok then T.log("ERROR " .. tostring(err)); T.failed = true end
		oapi.exit(T.failed and 1 or 0)
	end
	return T
end
function M.read(fn)
	local f = io.open(fn, "r")
	if not f then return nil end
	local s = f:read("*a")
	f:close()
	return s
end
function M.exists(fn) local f = io.open(fn, "r"); if f then f:close(); return true end return false end
-- the autosave files of a world's Saves folder, by number
function M.autosaves(dir)
	local found = {}
	for i = 1, 200 do
		local fn = string.format("%s/Saves/autosave-%04d.scn", dir, i)
		if M.exists(fn) then found[#found + 1] = i end
	end
	return found
end
return M
