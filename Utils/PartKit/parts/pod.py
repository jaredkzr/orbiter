# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Crew pod: a three-seat conical capsule on the 2.0 m ring, with a 0.9 m
ring forward (for a docking port or a parachute pack).

An original, generic design in the manner of current crew capsules, new
from the factory: a dark ablator heat shield of blocks with fine filled
joints and compression pads, carried round a shallow shoulder in gores; a
white 30 degree conical backshell of a few large coated thermal panels of unequal
sizes, their joints taped (the tape is the shell's own surface: the panels
lie on it in the bake), a flush plug inside each corner; a band of
reflective tape at the backshell's edge and at the forward bay's step; the
forward bay's four light covers with two flush mortar covers; five windows
with thin dark frames, flush, and recessed glass; a flush side hatch
outlined by its joint, with a small window, latch points and a grab
recess; four attitude thruster pods (three scarfed nozzles each in the
floor of a shallow metal-lined pocket, heat-tinted lips); a thin umbilical
plate, flush vents, antenna patches, two optical sensors, a hatch lamp.

Everything except the joint rings, the glass and the decals is baked into
the family sheet 'pod' (2048 px). The panels, plugs, tape, shield blocks
and latch points exist only in the bake; frames, hatch, pockets, nozzles
and fittings are real geometry.

The surface is modelled flat and laid on the cone: Surf develops the cone
into a plane (an isometry), Patch gives local metres about a point of it,
region () triangulates an outline with holes in that plane.
"""

import math, os, random
import bmesh
from mathutils import Vector, Matrix
from mathutils.geometry import delaunay_2d_cdt
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'pod', 'title': 'Crew pod', 'category': 'Command', 'class': 'hero',
	'makes': {
		'camera': {'view': 'pilot'},
		'panel': {'panel': 'main', 'layout': 'default'},
		'lights': [{'light': 'hatch', 'kind': 'spot', 'colour': [1.0, 0.95, 0.85], 'range': 8.0, 'cone': 80.0}],
		'crew': 3,
	},
}

# what the construction and the surface finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Orion crew module in processing: white backshell panels, taped joints, thin black window frames', 'https://images.nasa.gov/details/KSC-20240223-PH-RNS01_0003'),
	('Orion crew modules in the checkout building: proportions, shoulder, the new heat shield\'s edge', 'https://images.nasa.gov/details/KSC-20230623-PH-MBR01_0001'),
	('Orion heat shield, new, on its stand: an even surface, a clean rim', 'https://images.nasa.gov/details/KSC-20220120-PH-FMX01_0063'),
	('Crew capsule on its launcher at the pad: a white capsule at ship distance', 'https://images.nasa.gov/details/NHQ202005210010'),
	('Crew capsule lifted at the port after its flight: the cone\'s shape, panel layout, windows, thruster pods', 'https://images.nasa.gov/details/KSC-20190309-PH_ILW01_0179'),
	('Orion heat shield: ablator blocks, shoulder, compression pads', 'https://images.nasa.gov/details/jsc2022e044405'),
	('Artemis II Orion after recovery: backshell panels, plugs, window frames', 'https://images.nasa.gov/details/KSC-20260418-KED03-0002'),
]

def sizes ():
	return [{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': 1.40}]

NOBAKE = bool (os.environ.get ('POD_NOBAKE'))

# ----------------------------------------------------------------------
# materials

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
# (the thermal panels: white, each batch of coating a hair different)
TPS = [pl.zone ('base_paint', t, 'tps%d' % i, rough=0.06) for i, t in enumerate (((0.93, 0.93, 0.92), (0.905, 0.91, 0.91), (0.945, 0.94, 0.93), (0.92, 0.92, 0.925)))]
SEAM = pl.zone ('base_paint', (0.69, 0.70, 0.72), 'seam', rough=-0.15)         # satin tape over the panel joints (not metal: the sheet's metal map is too coarse for a line this fine)
FOIL = pl.zone ('base_paint', (0.95, 0.95, 0.97), 'foil', rough=-0.3, metal=0.35)   # reflective tape: smooth (brushed metal read as streaks)
PLUG = pl.zone ('base_paint', (0.80, 0.80, 0.80), 'plug')
DOOR = pl.zone ('base_paint', (0.935, 0.935, 0.93), 'door', rough=0.04)
SEAL = pl.zone ('base_rubber', (0.6, 0.6, 0.6), 'seal')
WFR = pl.zone ('base_metal', (0.13, 0.13, 0.14), 'frame', rough=0.05)          # black anodised
REV = pl.zone ('base_paint', (0.10, 0.10, 0.11), 'reveal')
INT = pl.zone ('base_rubber', (0.7, 0.75, 0.9), 'inside')
PODM = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'pod_metal', rough=0.10, metal=0.5)   # satin machined metal
POCK = pl.zone ('base_paint', (0.89, 0.89, 0.885), 'pocket', rough=0.06)        # the thruster pockets' coated liner
LATCH = pl.zone ('base_metal', (0.30, 0.30, 0.32), 'latch')
LIP = pl.zone ('base_steel', (1.30, 1.12, 0.85), 'lip')                        # heat tint: straw
NOZ = pl.zone ('base_steel', (0.66, 0.58, 0.64), 'nozzle', rough=0.15)         # ... to a dull blue-brown inside
CONN = pl.zone ('base_metal', (0.92, 0.92, 0.94), 'connector')
ANT = pl.zone ('base_cloth', (0.86, 0.85, 0.80), 'antenna')
OPT = pl.zone ('base_paint', (0.03, 0.035, 0.05), 'optic', rough=-0.45)
ABL = pl.zone ('base_ablator', (0.25, 0.275, 0.31), 'ablator')                 # new ablator: an even dark grey
ABL2 = pl.zone ('base_ablator', (0.22, 0.245, 0.28), 'ablator2')
SGAP = pl.zone ('base_rubber', (2.2, 2.2, 2.2), 'shield_joint')                # the filler in the shield's joints
PAD = pl.zone ('base_composite', (1.6, 1.6, 1.6), 'pad')
DECK = pl.zone ('base_metal', (0.62, 0.63, 0.65), 'deck', rough=0.2)
GLASS = pl.plain ('glass', (0.03, 0.04, 0.055), alpha=0.6, power=90.0)
LENS = pl.plain ('lens', (0.95, 0.93, 0.85), power=80.0, emissive=(0.35, 0.33, 0.28))


# ----------------------------------------------------------------------
# a cone laid out flat

class Surf:
	"""a cone (or cylinder) about z: radius r0 at z0, r1 at z1. Developed into a plane about a reference
	azimuth: x to the right as seen from outside with +z up (towards decreasing azimuth), y up the slant
	from the lower ring; lengths are kept."""
	def __init__ (s, r0, z0, r1, z1):
		s.r0, s.z0, s.r1, s.z1 = r0, z0, r1, z1
		s.sl = math.hypot (r0 - r1, z1 - z0)
		s.sa, s.ca = (r0 - r1) / s.sl, (z1 - z0) / s.sl
		s.S0 = r0 / s.sa if s.sa > 1e-6 else None
	def r (s, z): return s.r0 + (s.r1 - s.r0) * (z - s.z0) / (s.z1 - s.z0)
	def P (s, az, z, h=0.0):
		a = math.radians (az); r = s.r (z) + s.ca * h
		return Vector ((r * math.cos (a), r * math.sin (a), z + s.sa * h))
	def N (s, az):
		a = math.radians (az)
		return Vector ((math.cos (a) * s.ca, math.sin (a) * s.ca, s.sa))
	def dev (s, az, z, ref):
		if s.S0 is None: return (-s.r0 * math.radians (az - ref), z - s.z0)
		d = s.r (z) / s.sa; phi = math.radians (az - ref) * s.sa
		return (-d * math.sin (phi), s.S0 - d * math.cos (phi))
	def und (s, x, y, ref):
		if s.S0 is None: return (ref - math.degrees (x / s.r0), s.z0 + y)
		X, Y = -x, s.S0 - y
		d = math.hypot (X, Y)
		return (ref + math.degrees (math.atan2 (X, Y) / s.sa), s.z0 + (s.S0 - d) * s.ca)
	def at (s, ref):
		return lambda x, y, h=0.0: s.P (*s.und (x, y, ref), h)

class Patch:
	"""local metres about a point of a Surf: x right, y up the slant, h off the surface"""
	def __init__ (p, surf, az, z):
		p.s, p.az, p.z = surf, az, z
		p.y0 = surf.dev (az, z, az)[1]
	def azz (p, x, y): return p.s.und (x, p.y0 + y, p.az)
	def __call__ (p, x, y, h=0.0): return p.s.P (*p.azz (x, y), h)
	def to (p, outline, ref):
		"""an outline of this patch in the surface's plane about ref"""
		out = []
		for x, y in outline:
			az, z = p.azz (x, y)
			out.append (p.s.dev (ref + ((az - ref + 180.0) % 360.0 - 180.0), z, ref))   # (the nearer way round)
		return out
	def frame (p, x=0.0, y=0.0, h=0.0, turn=0.0):
		"""the matrix placing a rigid shape built in (x right, y up, z out) at a point; turn [deg] about z first"""
		e = 1e-3
		o = p (x, y, h)
		az, z = p.azz (x, y)
		n = p.s.N (az)
		rt = (p (x + e, y) - p (x - e, y)).normalized ()
		up = (p (x, y + e) - p (x, y - e)).normalized ()
		M = Matrix ((rt, up, n)).transposed ().to_4x4 ()
		M.translation = o
		return M @ Matrix.Rotation (math.radians (turn), 4, 'Z')
	def dir (p, x, y, v):
		"""a local direction (x, y, out) as a part-frame vector"""
		M = p.frame (x, y).to_3x3 ()
		return (M @ Vector (v)).normalized ()

def place (bm, patch, x=0.0, y=0.0, h=0.0, turn=0.0):
	return pl.transform (bm, patch.frame (x, y, h, turn))

def drape (bm, f):
	"""a shape built flat (x, y, height) laid on the surface point by point"""
	for v in bm.verts: v.co = f (v.co.x, v.co.y, v.co.z)
	bmesh.ops.reverse_faces (bm, faces=bm.faces[:])
	return bm

def weld (bm, dist=2e-5):
	bmesh.ops.remove_doubles (bm, verts=bm.verts[:], dist=dist)
	return bm

def setdens (bm, d):
	dnl = bm.faces.layers.float['dens']
	for f in bm.faces: f[dnl] = d
	return bm

# outlines (counter-clockwise lists of (x, y))

def rrect (w, h, r, seg=5, nx=4, ny=4, cx=0.0, cy=0.0):
	"""a rounded rectangle; nx, ny: steps along the straight sides (an outline grown by t has the same points)"""
	hw, hh = w / 2 - r, h / 2 - r
	sides = [((-hw, -h / 2), (hw, -h / 2), nx), ((w / 2, -hh), (w / 2, hh), ny), ((hw, h / 2), (-hw, h / 2), nx), ((-w / 2, hh), (-w / 2, -hh), ny)]
	corners = [(hw, -hh, -90), (hw, hh, 0), (-hw, hh, 90), (-hw, -hh, 180)]
	pts = []
	for (a, b, n), (ccx, ccy, a0) in zip (sides, corners):
		for i in range (n): pts.append ((a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n))
		for i in range (seg):
			ang = math.radians (a0 + 90.0 * i / seg)
			pts.append ((ccx + r * math.cos (ang), ccy + r * math.sin (ang)))
	return [(x + cx, y + cy) for x, y in pts]

def oval (a, b, n=20, cx=0.0, cy=0.0, turn=0.0):
	c, s = math.cos (math.radians (turn)), math.sin (math.radians (turn))
	out = []
	for i in range (n):
		t = 2 * math.pi * i / n
		x, y = a * math.cos (t), b * math.sin (t)
		out.append ((cx + x * c - y * s, cy + x * s + y * c))
	return out

def shift (outline, dx, dy): return [(x + dx, y + dy) for x, y in outline]

def inside (p, poly):
	x, y = p[0], p[1]
	c = False
	n = len (poly)
	j = n - 1
	for i in range (n):
		xi, yi = poly[i][0], poly[i][1]; xj, yj = poly[j][0], poly[j][1]
		if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi: c = not c
		j = i
	return c

def bbox (poly):
	return (min (p[0] for p in poly), min (p[1] for p in poly), max (p[0] for p in poly), max (p[1] for p in poly))

def grid (x0, y0, x1, y1, step):
	out = []
	ny = max (1, int ((y1 - y0) / step)); nx = max (1, int ((x1 - x0) / step))
	for j in range (ny + 1):
		for i in range (nx + 1):
			out.append ((x0 + (x1 - x0) * (i + (0.5 if j % 2 else 0.0)) / nx, y0 + (y1 - y0) * j / ny))
	return out

def region (f, outer, holes=(), pts=(), h=0.0, skirt=0.0, lines=(), tol=0.02, uvf=None, uvoff=(0.0, 0.0), dens=1.0, wall_dens=None):
	"""the part of the plane inside the outline and outside the holes, triangulated (through the given
	inner points, for a curved surface) and laid on the surface by f (x, y, h); skirt: walls down from
	every edge by that much. UVs: the plane's metres (a chart)."""
	V, E = [], []
	def loop (poly, closed=True):
		n0, n = len (V), len (poly)
		V.extend (Vector ((p[0], p[1])) for p in poly)
		E.extend ((n0 + i, n0 + (i + 1) % n) for i in range (n if closed else n - 1))
	loop (outer)
	ob = bbox (outer)
	hs = []
	for hl in holes:
		b = bbox (hl)
		if b[0] > ob[2] or b[2] < ob[0] or b[1] > ob[3] or b[3] < ob[1]: continue
		hs.append ((b, hl)); loop (hl)
	for ln in lines: loop (ln, False)
	nb = len (V)
	t2 = tol * tol
	for p in pts:
		if not inside (p, outer): continue
		if any (b[0] <= p[0] <= b[2] and b[1] <= p[1] <= b[3] and inside (p, hl) for b, hl in hs): continue
		if any ((p[0] - q.x) ** 2 + (p[1] - q.y) ** 2 < t2 for q in V[:nb]): continue
		V.append (Vector ((p[0], p[1])))
	vo, eo, fo = delaunay_2d_cdt (V, E, [], 0, 1e-7)[:3]
	bm = pl.new_bm ()
	uvl, chl, dnl = pl._layers (bm)
	tris = []
	for t in fo:
		c = (vo[t[0]] + vo[t[1]] + vo[t[2]]) / 3
		if not inside (c, outer): continue
		if any (b[0] <= c.x <= b[2] and b[1] <= c.y <= b[3] and inside (c, hl) for b, hl in hs): continue
		if abs ((vo[t[1]] - vo[t[0]]).cross (vo[t[2]] - vo[t[0]])) < 1e-10: continue
		tris.append (tuple (t))
	if not tris: return bm
	top, bot = {}, {}
	def vert (i, d, hh):
		if i not in d: d[i] = bm.verts.new (f (vo[i].x, vo[i].y, hh))
		return d[i]
	# (which way round is outward: the surface's handedness)
	t = tris[0]
	c = (vo[t[0]] + vo[t[1]] + vo[t[2]]) / 3
	a, b, cc = [f (vo[i].x, vo[i].y, h) for i in t]
	flip = (b - a).cross (cc - a).dot (f (c.x, c.y, h + 0.01) - f (c.x, c.y, h)) < 0
	edges = set ()
	for t in tris:
		for k in range (3): edges.add ((t[k], t[(k + 1) % 3]))
		order = t[::-1] if flip else t
		try: face = bm.faces.new ([vert (i, top, h) for i in order])
		except ValueError: continue
		face[chl] = 1; face[dnl] = dens
		c = (vo[t[0]] + vo[t[1]] + vo[t[2]]) / 3
		for loop_, i in zip (face.loops, order):
			loop_[uvl].uv = uvf (vo[i].x, vo[i].y, c.x, c.y) if uvf else (vo[i].x + uvoff[0], vo[i].y + uvoff[1])
	if skirt:
		for (i, j) in edges:
			if (j, i) in edges: continue
			q = [vert (j, top, h), vert (i, top, h), vert (i, bot, h - skirt), vert (j, bot, h - skirt)]
			if flip: q.reverse ()
			try: face = bm.faces.new (q)
			except ValueError: continue
			face[dnl] = dens if wall_dens is None else wall_dens
	bm.normal_update ()
	return bm

def loft (f, A, ha, B, hb, face='out', closed=True, dens=1.0):
	"""a strip between the outlines A at height ha and B at hb (numbers, or functions of x, y); its faces
	turned 'out' of the outline, 'in', or 'up' (off the surface)"""
	bm = pl.new_bm ()
	dnl = bm.faces.layers.float['dens']
	H = lambda hh, p: hh (p[0], p[1]) if callable (hh) else hh
	va = [bm.verts.new (f (p[0], p[1], H (ha, p))) for p in A]
	vb = [bm.verts.new (f (p[0], p[1], H (hb, p))) for p in B]
	n = len (A)
	cx, cy = sum (p[0] for p in A) / n, sum (p[1] for p in A) / n
	for i in range (n if closed else n - 1):
		j = (i + 1) % n
		q = [va[i], va[j], vb[j], vb[i]]
		nrm = (q[1].co - q[0].co).cross (q[3].co - q[0].co) + (q[2].co - q[1].co).cross (q[3].co - q[1].co)
		if nrm.length < 1e-12: continue
		mx, my = (A[i][0] + A[j][0] + B[i][0] + B[j][0]) / 4, (A[i][1] + A[j][1] + B[i][1] + B[j][1]) / 4
		hm = (H (ha, A[i]) + H (hb, B[i])) / 2
		if face == 'up': want = f (mx, my, hm + 0.01) - f (mx, my, hm)
		else:
			ex, ey = A[j][0] - A[i][0], A[j][1] - A[i][1]
			l = math.hypot (ex, ey) or 1.0
			ox, oy = ey / l, -ex / l            # (the outline runs counter-clockwise: its outside is to the right)
			if (mx - cx) * ox + (my - cy) * oy < 0 and False: ox, oy = -ox, -oy
			want = f (mx + ox * 0.01, my + oy * 0.01, hm) - f (mx, my, hm)
			if face == 'in': want = -want
		if nrm.dot (want) < 0: q.reverse ()
		try: fc = bm.faces.new (q)
		except ValueError: continue
		fc[dnl] = dens
	bm.normal_update ()
	return bm

def band (f, inner, outer, top, base=0.0, inner_base=None, dens=1.0):
	"""a raised frame between two outlines: its top, its outer wall down to base, its inner wall down to inner_base"""
	return weld (pl.join (loft (f, inner, top, outer, top, 'up', dens=dens), loft (f, outer, top, outer, base, 'out', dens=dens),
		loft (f, inner, top, inner, base if inner_base is None else inner_base, 'in', dens=dens)))

def plate (f, outline, top, base=0.0, holes=(), pts=(), dens=1.0):
	"""a raised plate: its top and its wall"""
	return region (f, outline, holes, pts, h=top, skirt=top - base, dens=dens)

def studs (f, pts, r=0.007, hgt=0.003, h0=0.0, n=8, washer=False):
	"""bolt heads standing on the surface at the points (at height h0)"""
	out = []
	for x, y in pts:
		b = pl.bolt (r, hgt, n, washer)
		out.append (pl.move (b, (x, y, h0)))
	return drape (pl.join (*out), f)

def along_outline (outline, pitch, phase=0.5):
	"""points along a closed outline every pitch (a whole number of them)"""
	n = len (outline)
	seg = [math.hypot (outline[(i + 1) % n][0] - outline[i][0], outline[(i + 1) % n][1] - outline[i][1]) for i in range (n)]
	L = sum (seg)
	k = max (3, round (L / pitch))
	out = []
	i, acc = 0, 0.0
	for m in range (k):
		d = (m + phase) * L / k
		while acc + seg[i] < d: acc += seg[i]; i += 1
		t = (d - acc) / seg[i]
		a, b = outline[i], outline[(i + 1) % n]
		out.append ((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
	return out

def decal (f, name, cx, cy, width, height=None, turn=0.0, lift=0.006, nx=4, ny=2, mirror=False):
	"""a mark from the decal sheet on the surface: centred, reading along local +x (turned by turn [deg])"""
	x, y, w, h = kd.DECALS[name]
	if height is None: height = width * h / w
	u0, v0, u1, v1 = kd.decal_uv (name)
	c, s = math.cos (math.radians (turn)), math.sin (math.radians (turn))
	bm = pl.new_bm ()
	uvl, chl, _ = pl._layers (bm)
	V = {}
	def vert (i, j):
		if (i, j) not in V:
			lx, ly = (i / nx - 0.5) * width, (j / ny - 0.5) * height
			V[(i, j)] = bm.verts.new (f (cx + lx * c - ly * s, cy + lx * s + ly * c, lift))
		return V[(i, j)]
	for j in range (ny):
		for i in range (nx):
			ids = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
			q = [vert (*k) for k in ids]
			nrm = (q[1].co - q[0].co).cross (q[3].co - q[0].co)
			out = f (cx, cy, lift + 0.01) - f (cx, cy, lift)
			if nrm.dot (out) < 0: q.reverse (); ids.reverse ()
			face = bm.faces.new (q)
			face[chl] = 2
			for lp, (a, b) in zip (face.loops, ids):
				fu = a / nx
				if mirror: fu = 1 - fu
				lp[uvl].uv = (u0 + fu * (u1 - u0), 1.0 - (v1 + (b / ny) * (v0 - v1)))   # (the scene's v runs up: the exporter writes 1 - v)
	return bm

def decal_ring (surf, name, z0, z1, reps, lift=0.004, n=64):
	"""a tileable mark all round the cone between two stations"""
	u0, v0, u1, v1 = kd.decal_uv (name)
	bm = pl.new_bm ()
	uvl, chl, _ = pl._layers (bm)
	per = n // reps
	for i in range (n):
		# (left to right as read from outside runs towards decreasing azimuth)
		a0, a1 = -360.0 * (i + 0.5) / n, -360.0 * (i + 1.5) / n
		q = [bm.verts.new (surf.P (a0, z0, lift)), bm.verts.new (surf.P (a1, z0, lift)), bm.verts.new (surf.P (a1, z1, lift)), bm.verts.new (surf.P (a0, z1, lift))]
		uv = [((i % per) / per, 1), ((i % per + 1) / per, 1), ((i % per + 1) / per, 0), ((i % per) / per, 0)]
		nrm = (q[1].co - q[0].co).cross (q[3].co - q[0].co)
		if nrm.dot (surf.N (a0)) < 0: q.reverse (); uv.reverse ()
		face = bm.faces.new (q)
		face[chl] = 2
		for lp, (a, b) in zip (face.loops, uv): lp[uvl].uv = (u0 + a * (u1 - u0), 1.0 - (v0 + b * (v1 - v0)))
	return bm

def planar_uv (bm, off=(0.0, 0.0)):
	uvl, chl, _ = pl._layers (bm)
	for f in bm.faces:
		f[chl] = 1
		for l in f.loops: l[uvl].uv = (l.vert.co.x + off[0], l.vert.co.y + off[1])
	return bm


# ----------------------------------------------------------------------
# the pod

Z_CONE0, R_CONE0 = 0.27, 1.026       # the backshell: a 30 degree cone (a station z lies 1.155 (z - 0.27) m up the slant) ...
Z_CONE1, R_CONE1 = 1.008, 0.600
Z_FWD0, R_FWD0 = 1.032, 0.585        # ... and the forward bay's covers, a little steeper, up to the 0.9 m ring
Z_FWD1, R_FWD1 = 1.33, 0.45
LEN = 1.40
PANEL_H = 0.0012     # the thermal panels' height over the shell (in the bake)
SEAMW = 0.008        # the taped joint between panels
SGAPW = 0.006        # the joint between the shield's blocks

def azrect (surf, ref, a0, a1, z0, z1, da=2.8125):
	"""the outline of a station band between two azimuths, in the plane about ref"""
	n = max (1, round ((a1 - a0) / da))
	nz = max (1, round ((z1 - z0) / 0.08))
	out = [surf.dev (a0 + (a1 - a0) * i / n, z0, ref) for i in range (n + 1)]
	out += [surf.dev (a1, z0 + (z1 - z0) * j / nz, ref) for j in range (1, nz)]
	out += [surf.dev (a1 - (a1 - a0) * i / n, z1, ref) for i in range (n + 1)]
	out += [surf.dev (a0, z1 - (z1 - z0) * j / nz, ref) for j in range (1, nz)]
	return out

def azgrid (surf, ref, a0, a1, z0, z1, da=2.8125, dz=0.06):
	n = max (1, round ((a1 - a0) / da)); nz = max (1, round ((z1 - z0) / dz))
	return [surf.dev (a0 + (a1 - a0) * i / n, z0 + (z1 - z0) * j / nz, ref) for j in range (1, nz) for i in range (1, n)]

def slab (surf, a0, a1, z0, z1, h, holes=(), da=2.8125, base=-0.001):
	"""a bake-only panel on a station band: holes are (patch, outline) pairs"""
	ref = (a0 + a1) / 2
	hs = [p.to (o, ref) for p, o in holes if p.s is surf and abs ((p.az - ref + 180.0) % 360.0 - 180.0) < (a1 - a0) / 2 + 60.0]
	return region (surf.at (ref), azrect (surf, ref, a0, a1, z0, z1, da), hs, azgrid (surf, ref, a0, a1, z0, z1, da), h=h, skirt=h - base, tol=0.012)

class Sub:
	"""a patch about another point of itself"""
	def __init__ (s, p, dx, dy): s.p, s.dx, s.dy = p, dx, dy
	def __call__ (s, x, y, h=0.0): return s.p (x + s.dx, y + s.dy, h)

class Off:
	"""a patch seen from a floor sunk by d under the surface"""
	def __init__ (s, p, d): s.p, s.d = p, d
	def __call__ (s, x, y, h=0.0): return s.p (x, y, h - s.d)
	def dir (s, x, y, v): return s.p.dir (x, y, v)

def build (part, sz, look):
	cone = Surf (R_CONE0, Z_CONE0, R_CONE1, Z_CONE1)
	fwd = Surf (R_FWD0, Z_FWD0, R_FWD1, Z_FWD1)
	keep = []      # (patch, outline): where the thermal panels are cut away
	holes = []     # (patch, outline): openings in the shell
	highs = []     # (bmesh, material): bake-only detail

	# ---- the joint rings
	for d, z, up in ((2.0, 0.0, True), (0.9, LEN, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)

	# ---- the heat shield: a spherical cap inside the aft ring, blocks of new ablator with fine filled
	# joints, six compression pads; its rim comes up to the ring's flange
	RC, ZS = 2.775, -0.17
	def capz (r): return ZS + RC - math.sqrt (RC * RC - r * r)
	def fsh (x, y, h=0.0):
		r = math.hypot (x, y)
		n = Vector ((x / RC, y / RC, -math.sqrt (max (0.0, 1 - (r / RC) ** 2))))
		return Vector ((x, y, capz (r))) + n * h
	prof = [(0.0, ZS)] + [(r, capz (r)) for r in (0.12, 0.25, 0.38, 0.50, 0.62, 0.72, 0.81, 0.88)]
	sh = planar_uv (pl.lathe (prof, 64))
	part.add (setdens (sh, 0.75), SGAP, 'shield', smooth=60)
	z88 = capz (0.88)
	rim = [(0.88, z88), (0.905, z88 + 0.008), (0.925, z88 + 0.025), (0.936, z88 + 0.05), (0.939, 0.024)]
	part.add (setdens (pl.lathe (rim, 64, sectors=2), 0.75), ABL2, 'shield', smooth=60, bevel=0.003)
	pads = [(0.74 * math.cos (math.radians (a)), 0.74 * math.sin (math.radians (a))) for a in range (30, 390, 60)]
	padholes = [oval (0.062, 0.062, 20, x, y) for x, y in pads]
	def block (r0, r1, a0, a1, mat, hh=0.004):
		g = SGAPW / 2
		da0, da1 = math.degrees (g / max (r0, 0.05)), math.degrees (g / r1)
		n = max (2, round ((a1 - a0) / 3.0))
		out = [((r1 - g) * math.cos (math.radians (a0 + da1 + (a1 - a0 - 2 * da1) * i / n)), (r1 - g) * math.sin (math.radians (a0 + da1 + (a1 - a0 - 2 * da1) * i / n))) for i in range (n + 1)]
		if r0 > 0: out += [((r0 + g) * math.cos (math.radians (a1 - da0 - (a1 - a0 - 2 * da0) * i / n)), (r0 + g) * math.sin (math.radians (a1 - da0 - (a1 - a0 - 2 * da0) * i / n))) for i in range (n + 1)]
		b = bbox (out)
		highs.append ((region (fsh, out, padholes, grid (b[0], b[1], b[2], b[3], 0.06), h=hh, skirt=hh + 0.001, tol=0.015), mat))
	block (0.0, 0.19, 0.0, 360.0, ABL)
	for r0, r1, cnt, off in ((0.19, 0.45, 6, 0.0), (0.45, 0.68, 10, 11.0), (0.68, 0.875, 14, 4.0)):
		for i in range (cnt):
			block (r0, r1, off + 360.0 * i / cnt, off + 360.0 * (i + 1) / cnt, ABL if (i * 7 + cnt) % 3 else ABL2)
	for x, y in pads:
		p = pl.lathe ([(0.055, -0.002), (0.055, 0.003), (0.040, 0.003), (0.040, 0.0015), (0.012, 0.0015), (0.012, 0.003), (0.0, 0.003)], 20)
		highs.append ((drape (pl.move (p, (x, y, 0)), fsh), PAD))

	# ---- the shoulder: the shield's ablator carried round a shallow curve from the ring's lip to the
	# backshell's edge, in twelve gores
	sho = [(1.0, 0.07), (1.014, 0.088), (1.028, 0.118), (1.037, 0.155), (1.040, 0.195), (1.037, 0.235), (1.031, 0.255), (R_CONE0, Z_CONE0)]
	part.add (pl.lathe (sho, 64, sectors=4), SGAP, 'shoulder', smooth=50)
	def fsho (a0, a1, lift):
		"""a shoulder gore (bake only)"""
		g = math.degrees (SGAPW / 2 / 1.03)
		pr = [(r + lift * 0.97, z + lift * 0.2) for r, z in sho[:-1]]
		pr = [(pr[0][0] - lift - 0.001, pr[0][1] + 0.004)] + [(pr[0][0], pr[0][1] + 0.004)] + pr[1:-1] + [(pr[-1][0], pr[-1][1] - 0.003), (pr[-1][0] - lift - 0.001, pr[-1][1] - 0.003)]
		b = pl.lathe (pr, max (2, round ((a1 - a0) / 2.8125)), a0=a0 + g, a1=a1 - g)
		ends = []
		for a in (a0 + g, a1 - g):
			c, s = math.cos (math.radians (a)), math.sin (math.radians (a))
			e = pl.new_bm ()
			vs = [e.verts.new ((r * c, r * s, z)) for r, z in pr]
			try: e.faces.new (vs)
			except ValueError: pass
			ends.append (e)
		bmesh.ops.reverse_faces (ends[1], faces=ends[1].faces[:])
		return weld (pl.join (b, *ends))
	for i in range (12):
		highs.append ((fsho (7.5 + 30.0 * i, 7.5 + 30.0 * (i + 1), 0.004), ABL if i % 4 else ABL2))

	# ---- features of the backshell (patches)
	hatch = Patch (cone, 90.0, 0.651)
	DW, DH, DR = 0.60, 0.68, 0.15
	door_o = rrect (DW, DH, DR, 6, 6, 8)
	seat_o = rrect (DW + 0.012, DH + 0.012, DR + 0.006, 6, 6, 8)
	holes.append ((hatch, seat_o))
	keep.append ((hatch, rrect (DW + 0.024, DH + 0.024, DR + 0.012, 6, 6, 8)))

	# windows: (patch, glass (width, height, corner), kind)
	FW = 0.012     # a window frame's width
	windows = []
	for az in (15.0, 165.0):
		windows.append ((Patch (cone, az, 0.703), (0.25, 0.25, 0.085), 'side'))
	for az in (50.0, 130.0):
		windows.append ((Patch (cone, az, 0.824), (0.24, 0.31, 0.09), 'fwd'))
	for wp, (w, h, r), kind in windows:
		holes.append ((wp, rrect (w + 0.006, h + 0.006, r + 0.003, 5, 3, 3)))
		keep.append ((wp, rrect (w + 2 * FW + 0.006, h + 2 * FW + 0.006, r + FW + 0.003, 5, 3, 3)))

	# thruster pods: three scarfed nozzles each in the floor of a shallow pocket
	RE, RT, NL = 0.042, 0.014, 0.13      # exit radius, throat radius, nozzle length
	PKW, PKH, DP = 0.47, 0.25, 0.018     # the pocket's mouth and depth
	pk_o = rrect (PKW, PKH, 0.07, 5, 6, 3)
	fl_o = rrect (PKW - 0.044, PKH - 0.044, 0.05, 5, 6, 3)
	trim_o = rrect (PKW + 0.010, PKH + 0.010, 0.075, 5, 6, 3)
	clusters = []
	for k, az in enumerate ((45.0, 135.0, 225.0, 315.0)):
		cp = Patch (cone, az, 0.464)
		ports = [(-0.118, 0.014, 180.0, 42.0), (0.118, 0.014, 0.0, 42.0), (0.0, -0.045, 270.0, 28.0)]   # x, y, cant direction [deg from +x], cant
		clusters.append ((k, cp, ports))
		holes.append ((cp, pk_o))
		keep.append ((cp, rrect (PKW + 0.016, PKH + 0.016, 0.078, 5, 6, 3)))

	# the umbilical plate, vents, antenna patches, optical sensors, the hatch lamp
	umb = Patch (cone, 270.0, 0.478)
	umb_o = rrect (0.30, 0.18, 0.03, 3, 5, 3)
	keep.append ((umb, rrect (0.308, 0.188, 0.034, 3, 5, 3)))
	vents = [Patch (cone, 196.0, 0.911), Patch (cone, 344.0, 0.894), Patch (cone, 238.0, 0.660), Patch (cone, 304.0, 0.677)]
	for vp in vents:
		holes.append ((vp, oval (0.022, 0.022, 16)))
		keep.append ((vp, oval (0.035, 0.035, 20)))
	ants = [(Patch (cone, 0.0, 0.911), (0.20, 0.13)), (Patch (cone, 184.0, 0.755), (0.14, 0.20)), (Patch (cone, 266.0, 0.902), (0.16, 0.16))]
	for ap, (w, h) in ants: keep.append ((ap, rrect (w + 0.008, h + 0.008, 0.029, 3, 3, 3)))
	optics = [Patch (cone, 322.5, 0.911), Patch (cone, 314.0, 0.911)]
	for op in optics: keep.append ((op, oval (0.043, 0.043, 20)))
	lamp = Patch (fwd, 90.0, 1.125)      # (on the forward bay, over the hatch: the hatch reaches the cone's edge)
	# (flush service panels: a fine joint, a plug inside each corner)
	access = [(Patch (cone, 224.0, 0.703), (0.24, 0.17)), (Patch (cone, 300.0, 0.876), (0.15, 0.20)), (Patch (cone, 186.0, 0.521), (0.20, 0.13)), (Patch (cone, 2.0, 0.530), (0.16, 0.18))]
	for sp, (w, h) in access: keep.append ((sp, rrect (w + 0.008, h + 0.008, 0.024, 3, 3, 3)))

	# ---- the backshell's shell: one triangulation of the developed cone, the openings cut out. Its
	# surface is the joints' tape: the panels lie on it (bake only)
	REF = 112.5
	NZ = 16
	zs = [Z_CONE0 + (Z_CONE1 - Z_CONE0) * k / NZ for k in range (NZ + 1)]
	azs = [REF - 180.0 + 5.625 * i for i in range (65)]
	outer = [cone.dev (a, zs[0], REF) for a in azs] + [cone.dev (azs[-1], z, REF) for z in zs[1:-1]] + \
		[cone.dev (a, zs[-1], REF) for a in reversed (azs)] + [cone.dev (azs[0], z, REF) for z in reversed (zs[1:-1])]
	pts = [cone.dev (a, z, REF) for z in zs[1:-1] for a in azs[1:-1]]
	lines = [[cone.dev (REF - 180.0 + 90.0 * s, z, REF) for z in zs] for s in (1, 2, 3)]
	def shell_uv (x, y, cx, cy):
		az, z = cone.und (x, y, REF)
		azc, _ = cone.und (cx, cy, REF)
		s = min (3, max (0, int ((azc - (REF - 180.0)) // 90.0)))
		u, v = cone.dev (az, z, REF - 135.0 + 90.0 * s)
		return (u + 10.0 * s, v)
	shell = region (cone.at (REF), outer, [p.to (o, REF) for p, o in holes], pts, lines=lines, uvf=shell_uv, tol=0.022)
	weld (shell)
	part.add (shell, SEAM, 'shell', smooth=40)

	# ---- the thermal panels (bake only): a few large coated panels of unequal sizes, their joints taped;
	# a flush fastener plug inside each corner
	ZB, ZT = 0.331, Z_CONE1 - 0.004
	layout = [   # a sector's azimuths, then its rows: (z0, z1, [azimuth breaks])
		(30.0, 150.0, [(ZB, 0.56, [30.0, 90.0, 150.0]), (0.56, ZT, [30.0, 64.0, 116.0, 150.0])]),
		(150.0, 210.0, [(ZB, 0.60, [150.0, 210.0]), (0.60, ZT, [150.0, 210.0])]),
		(210.0, 330.0, [(ZB, 0.58, [210.0, 246.0, 294.0, 330.0]), (0.58, 0.80, [210.0, 262.0, 330.0]), (0.80, ZT, [210.0, 286.0, 330.0])]),
		(330.0, 390.0, [(ZB, 0.64, [330.0, 390.0]), (0.64, ZT, [330.0, 390.0])]),
	]
	plugs = []
	def panel (surf, b0, b1, z0, z1, mat, kp, m=0.045):
		g0 = math.degrees (SEAMW / 2 / surf.r ((z0 + z1) / 2))
		highs.append ((slab (surf, b0 + g0, b1 - g0, z0 + SEAMW / 2, z1 - SEAMW / 2, PANEL_H, kp), mat))
		ref = (b0 + b1) / 2
		kh = [p.to (o, ref) for p, o in kp if p.s is surf and abs ((p.az - ref + 180.0) % 360.0 - 180.0) < 100.0]
		cand = []
		for zz in (z0 + m, z1 - m):
			ma = math.degrees (m / surf.r (zz))
			cand += [(b0 + ma, zz), (b1 - ma, zz)]
			if math.radians (b1 - b0) * surf.r (zz) > 0.75: cand.append (((b0 + b1) / 2, zz))
		if z1 - z0 > 0.75:
			ma = math.degrees (m / surf.r ((z0 + z1) / 2))
			cand += [(b0 + ma, (z0 + z1) / 2), (b1 - ma, (z0 + z1) / 2)]
		for aa, zz in cand:
			d = surf.dev (aa, zz, ref)
			if any (inside (d, o) or min ((d[0] - q[0]) ** 2 + (d[1] - q[1]) ** 2 for q in o) < 0.02 ** 2 for o in kh): continue
			plugs.append ((surf, aa, zz))
	n = 0
	for s0, s1, rows in layout:
		for z0, z1, br in rows:
			for b0, b1 in zip (br[:-1], br[1:]):
				panel (cone, b0, b1, z0, z1, TPS[(n * 3 + n // 4) % len (TPS)], keep)
				n += 1
	# a band of reflective tape at the backshell's edge above the shoulder, in lengths that overlap
	for i in range (5):
		highs.append ((slab (cone, 72.0 * i + 20.0, 72.0 * i + 92.3, Z_CONE0 + 0.003, ZB - 0.004 + 0.001 * (i % 2), PANEL_H + 0.0003 * (i % 2), base=-0.001), FOIL))

	# ---- the hatch: a flush door outlined by its joint; a small window, latch points, a grab recess
	f = hatch
	part.add (weld (pl.join (loft (f, seat_o, 0.0, seat_o, -0.030, 'in', dens=0.6), loft (f, seat_o, -0.030, rrect (DW - 0.05, DH - 0.05, DR - 0.025, 6, 6, 8), -0.030, 'up', dens=0.6))),
		SEAL, 'hatch_seat', smooth=40)
	hw = (0.0, 0.13)                          # the hatch window's centre
	WR = 0.080                                # its glass radius
	gc = (0.17, -0.20)                        # the grab recess
	win_o = oval (WR + 0.004, WR + 0.004, 28, *hw)
	grab_o = rrect (0.13, 0.055, 0.022, 3, 3, 2, *gc)
	grab_i = rrect (0.112, 0.037, 0.013, 3, 3, 2, *gc)
	b = bbox (door_o)
	door = region (f, door_o, [win_o, grab_o], grid (b[0], b[1], b[2], b[3], 0.07), h=PANEL_H, skirt=0.030, wall_dens=0.6)
	part.add (weld (door), DOOR, 'hatch', smooth=40, bevel=0.0012)
	part.add (weld (pl.join (loft (f, grab_o, PANEL_H, grab_i, -0.022, 'in'), region (f, grab_i, h=-0.022))), LATCH, 'hatch', smooth=40)
	for lx, ly, tn in ((-0.19, 0.30, 0), (0.19, 0.30, 0), (0.262, 0.03, 1), (-0.262, 0.03, 1), (-0.19, -0.30, 0), (0.05, -0.305, 0)):
		o = rrect (0.016, 0.036, 0.006, 2, 2, 2, lx, ly) if tn else rrect (0.036, 0.016, 0.006, 2, 2, 2, lx, ly)
		highs.append ((plate (f, o, PANEL_H + 0.0004, PANEL_H - 0.0004), LATCH))
	# (a pressure equalisation valve)
	highs.append ((drape (pl.move (pl.lathe ([(0.017, 0.0), (0.017, 0.0012), (0.011, 0.0012), (0.011, 0.0004), (0.0, 0.0004)], 16), (-0.17, -0.21, PANEL_H)), f), PODM))

	# ---- windows: a thin dark frame, flush; the glass set back in its reveal, a dark pocket behind it
	def window (wp, glass_o, frame_o, depth, top, base=0.0, retainer=0.90):
		D, D2, Dg, Dr = -depth, -depth - 0.16, -depth + 0.003, -depth + 0.006
		n = len (glass_o)
		cx, cy = sum (p[0] for p in glass_o) / n, sum (p[1] for p in glass_o) / n
		sc = lambda o, k: [(cx + (x - cx) * k, cy + (y - cy) * k) for x, y in o]
		part.add (band (wp, glass_o, frame_o, top, base, None), WFR, 'frames', smooth=40, bevel=0.001)
		# (the reveal down to the glass, and the retainer on it)
		part.add (weld (pl.join (loft (wp, glass_o, base, glass_o, D, 'in'), loft (wp, glass_o, Dr, sc (glass_o, retainer), Dr, 'up'),
			loft (wp, sc (glass_o, retainer), Dr, sc (glass_o, retainer), D, 'in'))), REV, 'reveals', smooth=40, bevel=0.001)
		lean = lambda hh: (lambda x, y, h=0.0: wp (x, y, hh + h))
		part.add (region (lean (Dg), glass_o), GLASS, 'glass', smooth=None)
		pocket = pl.join (loft (wp, sc (glass_o, 0.99), D, sc (glass_o, 0.75), D2, 'in', dens=0.25), region (lean (D2), sc (glass_o, 0.75), dens=0.25))
		part.add (pocket, INT, 'inside', smooth=40, lod=False)
	for wp, (w, h, r), kind in windows:
		window (wp, rrect (w, h, r, 5, 3, 3), rrect (w + 2 * FW, h + 2 * FW, r + FW, 5, 3, 3), 0.016, PANEL_H + 0.002)
	# the hatch's window: its frame lies on the door
	window (Sub (hatch, *hw), oval (WR, WR, 28), oval (WR + 0.010, WR + 0.010, 28), 0.016, PANEL_H + 0.002, base=0.0)

	# ---- thruster pods
	thr = []
	for k, cp, ports in clusters:
		cf = Off (cp, DP)
		part.add (band (cp, pk_o, trim_o, PANEL_H + 0.001, 0.0, -0.002), PODM, 'ports', smooth=40, bevel=0.001)
		ph = []
		for x, y, cd, cant in ports:
			a = RE / math.cos (math.radians (cant))
			c, s = math.cos (math.radians (cd)), math.sin (math.radians (cd))
			ex_o = oval (a, RE, 20, x, y, cd)
			lip_o = oval (a + 0.007, RE + 0.007, 20, x, y, cd)
			ph.append (oval (a + 0.003, RE + 0.003, 20, x, y, cd))
			part.add (band (cf, ex_o, lip_o, 0.003, 0.0, -0.004), LIP, 'ports', smooth=40, bevel=0.001)
			# the nozzle: a bell lying back along its axis under the floor, cut off flush (scarfed)
			sn, cs = math.sin (math.radians (cant)), math.cos (math.radians (cant))
			def ring_at (t, rr):
				"""the bell's section at the fraction t of its length"""
				d = NL * t
				return oval (rr / cs, rr, 20, x - c * sn * d, y - s * sn * d, cd), -0.004 - cs * d
			r1, h1 = ring_at (0.45, RE * 0.62)
			r2, h2 = ring_at (1.0, RT)
			nz = pl.join (loft (cf, ex_o, -0.004, r1, h1, 'in', dens=0.6), loft (cf, r1, h1, r2, h2, 'in', dens=0.6), region (cf, r2, h=h2, dens=0.6))
			part.add (weld (nz), NOZ, 'ports', smooth=50)
			e = cp.dir (x, y, (c * sn, s * sn, cs))
			# (the jet's point: on its axis where the bell's wall, within 4 cm of the axis, ends)
			back = 0.45 * NL - 0.62 * RE * math.tan (math.radians (cant))
			thr.append (('r%d%s' % (k + 1, 'abc'[len (thr) % 3]), cf (x, y, -0.004) - e * back, e))
		b = bbox (fl_o)
		pocket = pl.join (loft (cp, pk_o, 0.0, fl_o, -DP, 'in'), region (cf, fl_o, ph, grid (b[0], b[1], b[2], b[3], 0.05), tol=0.012))
		part.add (weld (pocket), POCK, 'ports', smooth=40, bevel=0.001)
		highs.append ((studs (cf, [(sx * 0.178, sy * 0.078) for sx in (-1, 1) for sy in (-1, 1)], 0.0045, 0.0012, 0.0, 6), LATCH))
	for tid, pos, e in thr: part.thruster (tid, pos, e, group='rcs', radius=0.033)

	# ---- the umbilical plate: a thin machined plate, flush, with capped electrical and fluid connectors
	f = umb
	b = bbox (umb_o)
	part.add (weld (plate (f, umb_o, 0.004, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.09))), PODM, 'frames', smooth=40, bevel=0.001)
	conns = [(-0.09, 0.036, 0.022), (-0.03, 0.036, 0.022), (0.03, 0.036, 0.022), (-0.09, -0.04, 0.016), (-0.04, -0.04, 0.016), (0.09, -0.004, 0.034)]
	for x, y, r in conns:
		cb = pl.lathe ([(r, 0.0), (r, 0.007), (r * 0.8, 0.009), (r * 0.8, 0.003), (0.0, 0.003)], 14)
		part.add (place (cb, f, x, y, 0.004), CONN, 'fittings', smooth=40, bevel=0.001, lod=False)
		highs.append ((place (pl.ring_of (4, lambda i, a, r=r: pl.move (pl.bolt (r * 0.10, 0.004, 6), (r * 0.45, 0, 0.003))), f, x, y, 0.004), LATCH))
	highs.append ((studs (f, [(sx * 0.132, sy * 0.072) for sx in (-1, 1) for sy in (-1, 1)], 0.0045, 0.0012, 0.004, 6), LATCH))

	# ---- vents: a thin ring, flush, round a short dark duct
	for vp in vents:
		part.add (band (vp, oval (0.021, 0.021, 16), oval (0.031, 0.031, 16), PANEL_H + 0.001, 0.0, -0.002), PODM, 'ports', smooth=40, bevel=0.001)
		part.add (weld (pl.join (loft (vp, oval (0.021, 0.021, 16), -0.002, oval (0.017, 0.017, 16), -0.05, 'in', dens=0.5), region (vp, oval (0.017, 0.017, 16), h=-0.05, dens=0.5))),
			REV, 'ports', smooth=50, lod=False)

	# ---- antenna patches: a flush dielectric cover, screwed down at its corners
	for ap, (w, h) in ants:
		o = rrect (w, h, 0.025, 3, 3, 3)
		b = bbox (o)
		part.add (weld (plate (ap, o, 0.003, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.08))), ANT, 'frames', smooth=40, bevel=0.001)
		highs.append ((studs (ap, [(sx * (w / 2 - 0.02), sy * (h / 2 - 0.02)) for sx in (-1, 1) for sy in (-1, 1)], 0.004, 0.0008, 0.003, 6), PLUG))

	# ---- service panels (bake only)
	for i, (sp, (w, h)) in enumerate (access):
		highs.append ((plate (sp, rrect (w, h, 0.02, 3, 3, 3), PANEL_H, -0.001, pts=grid (-w / 2, -h / 2, w / 2, h / 2, 0.035)), TPS[(i + 2) % len (TPS)]))
		for sx in (-1, 1):
			for sy in (-1, 1): plugs.append ((sp, sx * (w / 2 - 0.022), sy * (h / 2 - 0.022)))

	# ---- optical sensors: a dark window in a thin ring (bake only)
	for op in optics:
		highs.append ((drape (pl.lathe ([(0.039, 0.0), (0.039, 0.0028), (0.030, 0.0028), (0.030, 0.0)], 24), op), PODM))
		highs.append ((drape (pl.lathe ([(0.030, 0.0), (0.030, 0.0012), (0.0, 0.0012)], 24), op), OPT))

	# ---- the hatch lamp: a small flush housing
	part.add (place (pl.box (0.07, 0.04, 0.010, (0, 0, 0.005), bevel=0.003), lamp), DOOR, 'fittings', smooth=40, bevel=0.001)
	part.add (place (pl.box (0.048, 0.020, 0.003, (0, -0.002, 0.0105)), lamp), LENS, 'lamp', smooth=None)
	lpos = lamp (0.0, -0.002, 0.016)
	part.light ('hatch', lpos, tuple (lamp.dir (0, 0, (0.0, -0.5, 0.86))), kind='spot', colour=[1.0, 0.95, 0.85], range=8.0, cone=80.0)

	# ---- the forward bay: a small step taped in reflective foil, then four light covers up to the ring
	col = [(R_CONE1, Z_CONE1), (R_CONE1 + 0.001, Z_CONE1 + 0.007), (R_CONE1 - 0.002, Z_CONE1 + 0.016), (R_CONE1 - 0.008, Z_FWD0), (R_FWD0 - 0.001, Z_FWD0)]
	part.add (pl.lathe (col, 64, sectors=2), FOIL, 'collar', smooth=40, bevel=0.002)
	part.add (pl.lathe ([(R_FWD0, Z_FWD0), (R_FWD1, Z_FWD1)], 64, sectors=2), SEAM, 'tunnel', smooth=40)
	keepf = []
	mortars = [Patch (fwd, 160.0, 1.185), Patch (fwd, 340.0, 1.185)]
	for mp in mortars: keepf.append ((mp, oval (0.079, 0.079, 24)))
	keepf.append ((lamp, rrect (0.078, 0.048, 0.012, 2, 2, 2)))
	for i, (a0, a1) in enumerate (((25.0, 115.0), (115.0, 205.0), (205.0, 295.0), (295.0, 385.0))):
		panel (fwd, a0, a1, Z_FWD0 + 0.010, Z_FWD1 - 0.004, TPS[(i * 2 + 1) % len (TPS)], keepf, m=0.04)
	# (parachute mortar covers: flush discs, six plugs each)
	for mp in mortars:
		highs.append ((plate (mp, oval (0.074, 0.074, 24), PANEL_H + 0.0004, -0.001, pts=grid (-0.074, -0.074, 0.074, 0.074, 0.03)), TPS[1]))
		for q in range (6): plugs.append ((mp, 0.058 * math.cos (math.radians (60 * q)), 0.058 * math.sin (math.radians (60 * q))))
	pb = []
	for pg in plugs:
		b = pl.lathe ([(0.006, 0.0), (0.006, 0.0006), (0.0035, 0.0006), (0.0035, 0.0002), (0.0, 0.0002)], 8)
		if isinstance (pg[0], Surf): M = Patch (pg[0], pg[1], pg[2]).frame (0, 0, PANEL_H)
		else: M = pg[0].frame (pg[1], pg[2], PANEL_H + 0.0004)
		pb.append (pl.transform (b, M))
	highs.append ((pl.join (*pb), PLUG))
	# (the forward deck inside the ring: a bolted cover with the tunnel's hatch ring)
	deck = [(0.39, LEN - 0.025), (0.39, LEN - 0.050), (0.31, LEN - 0.050), (0.31, LEN - 0.034), (0.27, LEN - 0.034), (0.27, LEN - 0.046), (0.0, LEN - 0.046)]
	part.add (planar_uv (pl.lathe (deck, 48), (40.0, 0.0)), DECK, 'deck', smooth=40, bevel=0.003)
	highs.append ((pl.bolts_on_circle (0.35, 24, LEN - 0.050, r=0.007, h=0.004), PODM))
	highs.append ((pl.bolts_on_circle (0.29, 18, LEN - 0.034, r=0.006, h=0.003), PODM))
	highs.append ((pl.lathe ([(0.20, LEN - 0.047), (0.20, LEN - 0.042), (0.185, LEN - 0.042), (0.185, LEN - 0.047)], 36), PODM))
	highs.append ((pl.bolts_on_circle (0.14, 6, LEN - 0.046, r=0.012, h=0.004), PODM))

	for bm_, mat in highs:
		if len (bm_.faces): part.add_high (bm_, mat, bevel=0.0007 if mat in TPS or mat in (ABL, ABL2, FOIL) else 0.0)

	# ---- markings (decal quads): a flag, the rescue arrow at the hatch, a few stencils
	if not os.environ.get ('POD_NODECALS'):
		D = lambda bm_: part.add (bm_, pl.DECAL, 'decals')
		# (no flag: a ship's own choice later)
		D (decal (hatch, 'txt_rescue', -0.40, -0.02, 0.16, lift=0.004, nx=5))
		D (decal (hatch, 'txt_hatch', 0.0, -0.02, 0.12, lift=0.004, nx=3))
		for k, cp, ports in clusters:
			D (decal (cp, 'txt_caution', 0.0, 0.165, 0.12, lift=0.004, nx=3))
		D (decal (vents[0], 'txt_vent', 0.0, 0.06, 0.08, lift=0.004))
		D (decal (vents[1], 'txt_vent', 0.0, 0.06, 0.08, lift=0.004))
		# (the side away from the hatch: its vents and the umbilical's fill and drain connectors are named)
		D (decal (vents[2], 'txt_vent', 0.0, 0.06, 0.08, lift=0.004))
		D (decal (vents[3], 'txt_vent', 0.0, 0.06, 0.08, lift=0.004))
		D (decal (umb, 'txt_fill', -0.09, 0.125, 0.07, lift=0.004))
		D (decal (umb, 'txt_drain', 0.09, 0.125, 0.09, lift=0.004))
		D (decal (Patch (fwd, 40.0, 1.17), 'txt_dock', 0.0, 0.07, 0.11, lift=0.004, nx=3))
		D (decal (Patch (fwd, 40.0, 1.17), 'arrow', 0.0, 0.0, 0.09, turn=90.0, lift=0.004))

	# ---- the bake
	if not NOBAKE:
		fast = bool (os.environ.get ('POD_FAST'))     # (a quick look while modelling: a quarter of the texels, fewer samples)
		# (the bake's rays stop at anything that renders: the decals and the glass are put away meanwhile)
		away = [o for o in part.col.objects if o.type == 'MESH' and o.get ('orb_kind') in ('decal', 'plain')]
		for o in away: o.hide_render = True
		pl.bake (part, 'pod', 1024 if fast else 2048, pl._work, samples=6 if fast else 24, extrusion=0.02, ray=0.06)
		for o in away: o.hide_render = False

	# ---- nodes, elements, hulls
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), 2.0, up=(0, 1, 0))
	part.node ('fwd', 'stack', (0, 0, LEN), (0, 0, 1), 0.9, up=(0, 1, 0))
	part.view ('pilot', (0.0, 0.16, 0.62), (0.0, 0.50, 0.866))
	part.panel ('main', (0.0, 0.0, 0.95), (0.0, -0.26, -0.966), (0.0, 0.966, -0.26), 0.80, 0.40)
	cab = pl.lathe ([(0.0, 0.10), (0.88, 0.10), (0.93, 0.28), (0.54, 1.02), (0.40, 1.32), (0.0, 1.32)], 32)
	part.volume ('cabin', cab)
	part.hull_lathe ([(1.014, 0.0), (1.040, 0.15), (1.040, 0.22), (R_CONE1 + 0.004, Z_CONE1)], 20)
	part.hull_lathe ([(R_CONE1 + 0.004, Z_CONE1), (0.464, LEN - 0.05), (0.464, LEN)], 20)
	part.hull_lathe ([(0.94, 0.03), (0.90, capz (0.90)), (0.62, capz (0.62)), (0.32, capz (0.32)), (0.0, ZS)], 20)
	# pressure vessel and backshell 1150 kg + heat shield 380 kg + systems (life support, avionics, attitude
	# system, recovery gear) 1100 kg + crew allowance 3 x 90 kg
	return {
		'mass': 2900, 'massRule': 'structure 1150 + heat shield 380 + systems 1100 + crew allowance 3 x 90 kg',
		'cg': [0, 0, 0.6], 'inertia': 'auto',
		'drag': {'cw': 0.9, 'area': pl.rnd (math.pi * 1.0 * 1.0, 3)},
		'structure': {'loadFactor': 10, 'maxTemp': 3000},
		'crew': 3,
	}
