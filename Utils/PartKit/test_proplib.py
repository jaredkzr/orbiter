# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""proplib's engine table and mass rule, without Blender: python3 -m unittest Utils/PartKit/test_proplib.py"""

import os, sys, types, unittest

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, HERE)
# proplib runs inside Blender beside partlib; the table and the mass rule need neither
for name in ('mathutils', 'partlib'):
	if name not in sys.modules:
		m = types.ModuleType (name); m.Vector = m.Matrix = object
		sys.modules[name] = m
import proplib


class EngineMass (unittest.TestCase):
	def test_engine_mass_small_twr (self):
		e = proplib.ENGINES['engine_hall']
		self.assertEqual (e['family'], 'electric')
		self.assertEqual (e['thrust'], 1.0)
		kg, rule = proplib.engine_mass ('engine_hall', frame=False)
		self.assertIn (kg, (100.0, 105.0))     # 1 / (0.001 x 9.80665) = 102 kg, to 5 kg
		self.assertIn ('0.001', rule)

	def test_engine_mass_large_twr_unchanged (self):
		kg, rule = proplib.engine_mass ('engine_fusion', frame=False)
		self.assertIn ('(25 x g0)', rule)


if __name__ == '__main__':
	unittest.main ()
