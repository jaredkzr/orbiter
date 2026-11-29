# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Main wheel gear: a retractable braked wheel on an oleo strut, surface-
mounted under a hull or a wing root. Built by the nose wheel gear's code
(gear_nose.py: the tray, the trunnion, the oleo and its fork, the folding
drag brace, the mechanism) with a larger wheel, a stouter strut and a disc
brake; no taxi light. It retracts forward. A baked part: the family sheet
gear_main.
"""

import gear_nose as gn

TYPE = {
	'type': 'gear_main', 'title': 'Main wheel gear', 'category': 'Ground', 'class': 'hero',
	'surface': 'attach',
	'makes': {
		'touchdown': {'point': 'wheel', 'when': 'anim:deploy >= 1', 'wheel': True, 'wheelBrake': 40000.0, 'wheelBrakeRule': '0.8 g on the 5 t the wheel carries'},
		'animation': {'id': 'deploy', 'initial': 1, 'start': 1, 'duration': 6.0, 'sound': 'gear'},
		'action': {'id': 'gear', 'label': 'Landing gear up/down', 'key': 'G', 'do': {'toggle': 'deploy'}, 'event': 'GEAR', 'once': True},
	},
}

REFS = [
	('Orbiter main landing gear in the hangar (KSC-05pd-1090): oleo strut, brace, wheels and brakes', 'https://images.nasa.gov/details/05pd1090'),
	('Orbiter main landing gear in the hangar (KSC-2009-6534): oleo strut, brace, wheels and brakes', 'https://images.nasa.gov/details/KSC-2009-6534'),
	('Orbiter main landing gear in the hangar (KSC-2011-1195): oleo strut, brace, wheels and brakes', 'https://images.nasa.gov/details/KSC-2011-1195'),
	('Orbiter main landing gear in the hangar (KSC-2011-1199): oleo strut, brace, wheels and brakes', 'https://images.nasa.gov/details/KSC-2011-1199'),
	('Orbiter main landing gear in the hangar (KSC-2012-4917): oleo strut, brace, wheels and brakes', 'https://images.nasa.gov/details/KSC-2012-4917'),
]

MAIN = dict (rw=0.375, tw=0.26, ro=0.064, rp=0.045, Uy=0.14, c=0.30, H=(0.09, 0.52), xb=0.115, tray=(0.24, -0.30, 0.74), ystow=0.80,
	mload=5000.0, mass=106.0, rule='strut, brace and tray 66 kg + wheel and brake 40 kg', light=False, brake=True, sheet='gear_main', cw_area=0.34)

def sizes ():
	return [{'id': 'm', 'title': 'Standard', '_p': MAIN}]

def build (part, sz, look):
	return gn.build_gear (part, sz['_p'])
