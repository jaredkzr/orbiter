-- benchmark: a ship made in a running session (Tests/Bench/Spawn.scn), as the world map's launch
-- makes one: SPAWN_CLASS (default DeltaGliderV) beside the ship in focus after 5 s, then taken as
-- the focus. "bench: spawn" lines: the frame's time and what followed (the frame log has the parts).
proc.wait_simdt(tonumber(os.getenv("SPAWN_WAIT") or "5"))
local class = os.getenv("SPAWN_CLASS") or "DeltaGliderV"
local st = vessel.get_focusinterface():get_status(1)
oapi.write_log(string.format("bench: measure at %.3f", oapi.get_simtime()))
st.status = 1
st.vdata = {x = st.vdata.x + 1.5e-5, y = st.vdata.y, z = st.vdata.z} -- (90 m east)
local h = oapi.create_vessel("DV2", class, st)
oapi.write_log(string.format("bench: spawn %s: %s", class, tostring(h ~= nil)))
if h then oapi.set_focusobject(h) end
proc.wait_simdt(6)
oapi.write_log("bench: spawned, played 6 s")
oapi.exit(0)
