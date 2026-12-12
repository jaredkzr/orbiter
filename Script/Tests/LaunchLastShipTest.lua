-- [basebuilder] M6 the last ship lost (Src/Orbiter/Orbiter.h, LastShipLost):
-- the world's ships deleted: the focus one stays (the session goes on), the
-- others go, and a new ship is asked for; one launched then takes the focus and the old one goes; the
-- new one destroyed (a crash, with the damage model on) asks again, the
-- wreck kept in focus. Asked for by itself only in a world (spec section 2:
-- a world is never without a ship); in a plain scenario the loss is the
-- same but nothing opens (Esc's flight menu offers the launch).
-- (LAUNCH_WORLD: set by Script/Tests/LaunchLastShipWorldTest.lua, run in the
-- test world WLaunch)
local WORLD = LAUNCH_WORLD == true
local B = dofile("Script/Tests/BaseEditCommon.lua")
local T = B.new(WORLD and "LaunchLastShipWorldTest" or "LaunchLastShipTest")

T.run(function()
	proc.wait_frames(10)
	local M = B.moon()
	-- two ships, both deleted in one frame: the focus (the later one) is kept, the other goes
	local first = vessel.get_focushandle()
	local firstname = oapi.get_objname(first)
	local old = oapi.launch_pad(M, "Brighton Beach", 3, "DeltaGlider", "Last")
	local oldname = "Last"
	proc.wait_frames(5)
	oapi.del_vessel(first)
	oapi.del_vessel(old)
	proc.wait_frames(10)
	local s = oapi.launch_state()
	T.check("deleted", s.lost and s.requested == WORLD and oapi.get_objhandle(oldname) ~= nil and oapi.get_objhandle(firstname) == nil,
		string.format("lost %s, requested %s, %s %s, %s %s", tostring(s.lost), tostring(s.requested), oldname, oapi.get_objhandle(oldname) and "kept" or "gone",
			firstname, oapi.get_objhandle(firstname) and "kept" or "gone"))

	local h, err = oapi.launch_pad(M, "Brighton Beach", 2, "DeltaGlider")
	proc.wait_frames(5)
	s = oapi.launch_state()
	T.check("relaunch", h ~= nil and vessel.get_focushandle() == h and oapi.get_objhandle(oldname) == nil and not s.lost,
		string.format("err %s, focus new %s, %s %s, lost %s", tostring(err), tostring(h ~= nil and vessel.get_focushandle() == h),
			oldname, oapi.get_objhandle(oldname) and "kept" or "gone", tostring(s.lost)))

	-- crash it: 40 m up, falling at 300 m/s
	local v = vessel.get_interface(h)
	local st = v:get_status(2)
	local r = math.sqrt(st.rpos.x^2 + st.rpos.y^2 + st.rpos.z^2)
	local up = { x = st.rpos.x / r, y = st.rpos.y / r, z = st.rpos.z / r }
	st.status = 0
	st.rpos = { x = st.rpos.x + up.x * 40, y = st.rpos.y + up.y * 40, z = st.rpos.z + up.z * 40 }
	st.rvel = { x = st.rvel.x - up.x * 300, y = st.rvel.y - up.y * 300, z = st.rvel.z - up.z * 300 }
	v:defset_status(st)
	proc.wait_frames(30)
	s = oapi.launch_state()
	T.check("destroyed", s.requested == WORLD and s.lost and vessel.get_focushandle() == h,
		string.format("requested %s, lost %s, wreck in focus %s", tostring(s.requested), tostring(s.lost), tostring(vessel.get_focushandle() == h)))
end)
