-- written by Utils/PartKit/pilotdef.py with Tests/Kit/KitPilot/vessel.def: do not edit
return {
	nparts = 8,
	emptymass = 6250,
	thrust = 1100000, nthrusters = 13,
	footz = -6.775, nozzlez = -6.275,   -- from the centre of gravity (the empty ship's: the origin)
	thrusterpos = {   -- in the vessel's frame (from its centre of gravity)
		{ id = "main", index = 0, pos = {x = 0.00000, y = -0.00000, z = -6.27498}, dir = {x = 0.000000, y = 0.000000, z = 1.000000} },
		{ id = "r1a", index = 1, pos = {x = 0.54676, y = 0.67270, z = 3.18512}, dir = {x = 0.123781, y = -0.934445, z = -0.333902} },
		{ id = "r4c", index = 12, pos = {x = 0.61719, y = -0.61719, z = 3.14749}, dir = {x = -0.706678, y = 0.706678, z = -0.034820} },
	},
	parts = {
		tank = { nhull = 2, mass = 1140 },
		engine = { nhull = 16, mass = 1150 },
		decoupler = { nhull = 1, mass = 80 },
		pod = { nhull = 3, mass = 2900 },
		leg1 = { nhull = 7, mass = 245 },
		leg2 = { nhull = 7, mass = 245 },
		leg3 = { nhull = 7, mass = 245 },
		leg4 = { nhull = 7, mass = 245 },
	},
}
