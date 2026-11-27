-- written by Utils/PartKit/pilotdef.py with Tests/Kit/KitPilot/vessel.def: do not edit
return {
	nparts = 8,
	emptymass = 6010,
	thrust = 1100000,
	footz = -7.0148, nozzlez = -6.5148,   -- from the centre of gravity (the empty ship's: the origin)
	parts = {
		tank = { nhull = 2, mass = 1140 },
		engine = { nhull = 16, mass = 1150 },
		decoupler = { nhull = 1, mass = 80 },
		pod = { nhull = 3, mass = 2900 },
		leg1 = { nhull = 5, mass = 185 },
		leg2 = { nhull = 5, mass = 185 },
		leg3 = { nhull = 5, mass = 185 },
		leg4 = { nhull = 5, mass = 185 },
	},
}
