-- written by Utils/PartKit/pilotdef.py with Tests/Kit/KitPilot/vessel.def: do not edit
return {
	nparts = 8,
	emptymass = 6250,
	thrust = 1100000, nthrusters = 13,
	footz = -6.9142, nozzlez = -6.4142,   -- from the centre of gravity (the empty ship's: the origin)
	thrusterpos = {   -- in the vessel's frame (from its centre of gravity)
		{ id = "main", index = 0, pos = {x = 0.00000, y = -0.00000, z = -6.41418}, dir = {x = 0.000000, y = 0.000000, z = 1.000000} },
		{ id = "r1a", index = 1, pos = {x = 0.58067, y = 0.70622, z = 3.07972}, dir = {x = 0.084320, y = -0.979139, z = -0.184870} },
		{ id = "r4c", index = 12, pos = {x = 0.64445, y = -0.64445, z = 3.04064}, dir = {x = -0.692067, y = 0.692067, z = 0.205149} },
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
