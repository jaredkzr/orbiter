-- The Hubble Space Telescope's logic: Orbitersdk/samples/Lua/HST/HST.lua.cfg
-- ported to a vessel definition (vessel.def beside this file). The
-- definition holds what the sample's clbk_setclasscaps built (mesh, mass,
-- the three animations); this script keeps the sample's behaviour: the
-- hi-gain antenna, the telescope hatch and the solar arrays open and close
-- on Ctrl+1, Ctrl+2 and Ctrl+3 at the sample's speeds. Their status and
-- position are the definition's declared state (state:<id> channels), saved as
-- STATE lines instead of the sample's ANT, HATCH and FOLD lines, which are
-- still read (loadstate).

local ANTENNA_OPERATING_SPEED = 0.025
local HATCH_OPERATING_SPEED = 0.022
local ARRAY_OPERATING_SPEED = 0.02

local DOOR_CLOSED = 0
local DOOR_OPEN = 1
local DOOR_CLOSING = 2
local DOOR_OPENING = 3

-- the moving parts: animation id, state ids, speed
local parts = {
	{ anim = "antenna", status = "ant_status", proc = "ant_proc", speed = ANTENNA_OPERATING_SPEED, key = OAPI_KEY.KEY1, line = "ANT" },
	{ anim = "hatch", status = "hatch_status", proc = "hatch_proc", speed = HATCH_OPERATING_SPEED, key = OAPI_KEY.KEY2, line = "HATCH" },
	{ anim = "array", status = "array_status", proc = "array_proc", speed = ARRAY_OPERATING_SPEED, key = OAPI_KEY.KEY3, line = "FOLD" },
}

local function revert_status(status)
	if status == DOOR_CLOSED or status == DOOR_CLOSING then
		return DOOR_OPENING
	else
		return DOOR_CLOSING
	end
end

-- the animations as the state says (after a scenario's lines are read)
function postcreation()
	for _, p in ipairs(parts) do
		vi:set_animation(ids.anims[p.anim], state[p.proc])
	end
end

-- the sample's own scenario lines (ANT <status> <proc>, ...), for scenarios
-- written for HST.lua
function loadstate(line)
	local kw, status, proc = line:match("^%s*(%S+) (%d) (%S+)")
	for _, p in ipairs(parts) do
		if kw == p.line then
			state[p.status] = tonumber(status)
			state[p.proc] = tonumber(proc)
			return true
		end
	end
	return false
end

function consumebufferedkey(key, down, kstate)
	if not down then return false end -- only process keydown events
	if KEYMOD_CONTROL(kstate) then
		for _, p in ipairs(parts) do
			if key == p.key then
				state[p.status] = revert_status(state[p.status])
				return true
			end
		end
	end
	return false
end

function poststep(simt, simdt, mjd)
	for _, p in ipairs(parts) do
		local status = state[p.status]
		if status >= DOOR_CLOSING then
			local da = simdt * p.speed
			local proc = state[p.proc]
			if status == DOOR_CLOSING then
				if proc > 0.0 then
					state[p.proc] = math.max(0.0, proc - da)
				else
					state[p.status] = DOOR_CLOSED
				end
			else
				if proc < 1.0 then
					state[p.proc] = math.min(1.0, proc + da)
				else
					state[p.status] = DOOR_OPEN
				end
			end
			vi:set_animation(ids.anims[p.anim], state[p.proc])
		end
	end
end
