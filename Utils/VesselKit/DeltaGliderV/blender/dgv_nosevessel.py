# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The shape of the airlock in the nose, shared by the hull (dgv_build, dgv_mech, dgv_struct) and its inside (dgv_nose): a pressure
vessel from the cabin's front wall to the docking collar. Vessel frame, metres (x right, y up, z ahead)."""

import math

# its inside at stations along z: floor, roof, half width, corner radius (straight between them)
PROF = [(6.90, -.50, .62, .55, .24), (6.98, -.50, .65, .55, .24), (7.09, -.78, .655, .55, .26), (7.22, -.88, .64, .55, .28), (7.36, -.90, .585, .55, .30), (7.60, -.91, .53, .55, .32),
	(7.74, -.92, .46, .55, .36), (7.86, -.935, .29, .555, .42), (8.12, -.945, .27, .56, .50), (8.24, -.95, .21, .565, .55), (8.30, -.95, .20, .565, .565)]
WALL = .035          # how thick it is
Z0, Z1 = PROF[0][0], PROF[-1][0]
DOCK_Y = -.385; MOUTH = .497          # the collar's axis, and the opening in the front wall it slides in
HATCH_Y, HATCH_R = .165, .40          # the inner hatch's opening

def at (z):
	z = min (max (z, Z0), Z1)
	for a, b in zip (PROF, PROF[1:]):
		if z <= b[0]: t = (z - a[0]) / (b[0] - a[0]); return [a[i] + (b[i] - a[i]) * t for i in range (1, 5)]
	return list (PROF[-1][1:])
def section (z, g=0.0, n=10):
	"""its outline at z, g further out: points (x, y), counter-clockwise from the right"""
	f, r, hw, c = at (z); hw += g; f -= g; r += g; c = min (c + g, (r - f) / 2 - 1e-4, hw - 1e-4); P = []
	for cx, cy, a0 in ((hw - c, r - c, 0), (-hw + c, r - c, 90), (-hw + c, f + c, 180), (hw - c, f + c, 270)):
		for i in range (n + 1): a = math.radians (a0 + 90 * i / n); P.append ((cx + c * math.cos (a), cy + c * math.sin (a)))
	return P
def floor (z, g=0.0): return at (z)[0] - g
def inside (p, g=0.0):
	"""is a point within its outline, g further out"""
	if p[2] < Z0 - g or p[2] > Z1 + 1e-6: return False
	f, r, hw, c = at (p[2]); hw += g; f -= g; r += g; c = min (c + g, (r - f) / 2, hw); x, y = abs (p[0]), p[1]
	if x > hw or y < f or y > r: return False
	dx, dy = x - (hw - c), max (y - (r - c), (f + c) - y); return dx < 0 or dy < 0 or dx * dx + dy * dy < c * c
def wall (z, cy, cr, g=0.0):
	"""an end wall: (outline point, the opening's point beside it) all round"""
	out = []
	for x, y in section (z, g): a = math.atan2 (y - cy, x); out.append (((x, y), (cr * math.cos (a), cy + cr * math.sin (a))))
	return out
