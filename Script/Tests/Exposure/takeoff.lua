-- Camera exposure reference scene 16: a glider's take-off at night, lit by its own flames: main and
-- hover engines at full thrust from 3 s on, held level
proc.wait_simdt(3)
local v = vessel.get_interface("GL-01")
while true do
	v:set_thrustergrouplevel(THGROUP.MAIN, 1)
	v:set_thrustergrouplevel(THGROUP.HOVER, 1)
	v:set_angvel({x=0, y=0, z=0})
	proc.wait_frames(1)
end
