# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""part_check's engine rules, without Blender: python3 -m unittest Utils/PartKit/test_part_check.py"""

import os, sys, unittest

sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
import part_check as pc


class TwrRange (unittest.TestCase):
	def test_chemical_and_fusion_keep_20_to_200 (self):
		for fam in ('kerosene', 'hydrogen', 'fusion'): self.assertEqual (pc.twr_range (fam), (20, 200))

	def test_electric_is_about_its_family (self):
		lo, hi = pc.twr_range ('electric')
		self.assertTrue (lo <= 0.001 <= hi)
		self.assertFalse (lo <= 0.1 <= hi)          # (a Hall thruster at a chemical engine's mass ratio is a mistake)
		self.assertFalse (lo <= 0.0001 <= hi)


if __name__ == '__main__':
	unittest.main ()
