# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Crew pod: a three-seat conical capsule on the 2.0 m ring, with a 0.9 m
ring forward (for a docking port or a parachute pack).

An original, generic design, built as capsules are: an ablator heat shield
of blocks with compression pads, nested in the aft ring frame; a charred
shoulder; a conical pressure-vessel backshell under thermal protection
panels (rows of coated panels with gap filler between them, plugged
fasteners, tape over the main joints); a forward tunnel section; five
framed windows with recessed glass (two forward-looking rendezvous windows
in wedge recesses, two side windows, one in the hatch); a side hatch with
its frame, hinges, latches and handle; four clusters of recessed, scarfed
attitude thruster ports in heat-stained steel panels; an umbilical plate,
vents, antenna patches, grab handles, a hatch lamp.

Everything except the joint rings, the glass and the decals is baked into
the family sheet 'pod' (2048 px). The panels, fasteners, tape, shield
blocks and bolt heads exist only in the bake; frames, hatch, ports,
recesses and fittings are real geometry.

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
	('Apollo 11 command module lowered to the recovery ship\'s deck: flown backshell, windows, hatch, thruster ports', 'https://images.nasa.gov/details/S69-21294'),
	('Apollo 9 command module in orbit: taped backshell, open hatch, window frames, handrails', 'https://images.nasa.gov/details/as09-20-3064'),
	('Artemis II Orion after recovery: backshell panels, plugs, shoulder, window covers', 'https://images.nasa.gov/details/KSC-20260418-KED03-0002'),
	('Gemini 12 during EVA: shingles, window recess, hatch edge, handrail', 'https://images.nasa.gov/details/s66-62920'),
	('Orion heat shield: ablator, shoulder, compression pads', 'https://images.nasa.gov/details/jsc2022e044405'),
]

def sizes ():
	return [{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': 2.45}]

NOBAKE = bool (os.environ.get ('POD_NOBAKE'))

# ----------------------------------------------------------------------
# materials

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
SOOT = (0.60, 0.55, 0.49)
def _tps (i, t):
	return pl.zone ('base_paint', t, 'tps%d' % i, wear=0.55, wear_col=(0.33, 0.31, 0.28), wear_metal=0.0, dirt=0.7, rough=0.10,
		grad=(1.05, 0.28, tuple (a * b for a, b in zip (t, SOOT))))
# (the thermal panels: each a shade of its own, as coated tiles and blankets differ batch to batch)
TPS = [_tps (i, t) for i, t in enumerate (((0.80, 0.80, 0.78), (0.74, 0.73, 0.70), (0.68, 0.69, 0.70), (0.84, 0.83, 0.80), (0.76, 0.74, 0.68),
	(0.62, 0.62, 0.61), (0.71, 0.70, 0.66), (0.78, 0.79, 0.80), (0.52, 0.52, 0.52)))]
PATCH = pl.zone ('base_cloth', (0.92, 0.91, 0.88), 'patch', dirt=0.6)
GAP = pl.zone ('base_rubber', (4.2, 3.9, 3.5), 'gap', dirt=0.6)
PLUG = pl.zone ('base_paint', (0.56, 0.56, 0.55), 'plug', dirt=0.5, grad=(1.05, 0.28, (0.36, 0.33, 0.30)))
TAPE = pl.zone ('base_metal', (0.93, 0.93, 0.95), 'tape', rough=0.10, dirt=0.35)
FRAME = pl.zone ('base_metal', (0.60, 0.61, 0.64), 'frame', wear=0.5, dirt=0.7, rough=0.12)
STEEL = pl.zone ('base_steel', (1.05, 0.92, 0.80), 'thruster_plate', dirt=0.8, wear=0.3)
LIP = pl.zone ('base_steel', (0.75, 0.62, 0.55), 'lip', dirt=0.8, wear=0.5)
NOZ = pl.zone ('base_steel', (0.30, 0.26, 0.24), 'nozzle', dirt=0.9, rough=0.3)
ABL = pl.zone ('base_ablator', (0.66, 0.63, 0.60), 'ablator', dirt=0.6)
ABL2 = pl.zone ('base_ablator', (0.52, 0.50, 0.49), 'ablator2', dirt=0.6)
SHO = pl.zone ('base_ablator', (0.74, 0.66, 0.60), 'shoulder', dirt=0.7, grad=(0.07, 0.25, (0.58, 0.54, 0.52)))
PAD = pl.zone ('base_composite', (2.2, 2.2, 2.2), 'pad', dirt=0.6)
DOOR = pl.zone ('base_paint', (0.84, 0.84, 0.83), 'door', wear=0.5, dirt=0.7, rough=0.04)
DOOR2 = pl.zone ('base_paint', (0.77, 0.77, 0.77), 'door2', wear=0.5, dirt=0.7, rough=0.04)
SEAL = pl.zone ('base_rubber', (1.0, 1.0, 1.0), 'seal', dirt=0.4)
INT = pl.zone ('base_rubber', (0.7, 0.75, 0.9), 'inside', dirt=0.0)
HANDLE = pl.shared ('kit_metal', (0.86, 0.72, 0.40), 'handle')    # (shared: thin detail the hulls need not cover keeps its flag only outside the bake)
ANT = pl.zone ('base_cloth', (0.84, 0.75, 0.58), 'antenna', dirt=0.6)
TUN = pl.zone ('base_paint', (0.44, 0.45, 0.47), 'tunnel', wear=0.6, dirt=0.7, rough=0.08)
TUN2 = pl.zone ('base_paint', (0.30, 0.31, 0.33), 'tunnel2', wear=0.6, dirt=0.7, rough=0.08)
DECK = pl.zone ('base_metal', (0.45, 0.46, 0.48), 'deck', dirt=0.7, rough=0.2, wear=0.3)
CONN = pl.zone ('base_metal', (0.80, 0.76, 0.62), 'connector', dirt=0.8, wear=0.3)
RED = pl.zone ('base_paint', (0.62, 0.10, 0.07), 'red', wear=0.5, dirt=0.5)
GLASS = pl.plain ('glass', (0.045, 0.06, 0.075), alpha=0.55, power=90.0)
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
		return [p.s.dev (*p.azz (x, y), ref) for x, y in outline]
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

Z_CONE0, R_CONE0 = 0.25, 1.022
Z_CONE1, R_CONE1 = 1.80, 0.50
R_TUN, Z_TUN0, Z_TUN1 = 0.45, 1.845, 2.38
LEN = 2.45
PANEL_H = 0.004      # the thermal panels' height over the shell (in the bake)
GAPW = 0.009         # the joint between panels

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
	hs = [p.to (o, ref) for p, o in holes if abs ((p.az - ref + 180.0) % 360.0 - 180.0) < (a1 - a0) / 2 + 60.0]
	return region (surf.at (ref), azrect (surf, ref, a0, a1, z0, z1, da), hs, azgrid (surf, ref, a0, a1, z0, z1, da), h=h, skirt=h - base, tol=0.012)

def build (part, sz, look):
	rng = random.Random (20)
	cone = Surf (R_CONE0, Z_CONE0, R_CONE1, Z_CONE1)
	tun = Surf (R_TUN, Z_TUN0, R_TUN, Z_TUN1)
	keep = []      # (patch, outline): where the thermal panels are cut away
	holes = []     # (patch, outline): openings in the shell
	highs = []     # (bmesh, material): bake-only detail

	# ---- the joint rings
	for d, z, up in ((2.0, 0.0, True), (0.9, LEN, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)

	# ---- the heat shield: a spherical cap inside the aft ring, blocks of ablator with gap filler between
	# them, six compression pads; its shoulder comes up to the ring's flange
	RC, ZS = 2.775, -0.17
	def capz (r): return ZS + RC - math.sqrt (RC * RC - r * r)
	def fsh (x, y, h=0.0):
		r = math.hypot (x, y)
		n = Vector ((x / RC, y / RC, -math.sqrt (max (0.0, 1 - (r / RC) ** 2))))
		return Vector ((x, y, capz (r))) + n * h
	prof = [(0.0, ZS)] + [(r, capz (r)) for r in (0.12, 0.25, 0.38, 0.50, 0.62, 0.72, 0.81, 0.88)]
	sh = planar_uv (pl.lathe (prof, 64))
	part.add (setdens (sh, 0.75), GAP, 'shield', smooth=60)
	# (the shoulder: a tight turn up to the flange's inner edge)
	z88 = capz (0.88)
	rim = [(0.88, z88), (0.905, z88 + 0.008), (0.925, z88 + 0.025), (0.936, z88 + 0.05), (0.939, 0.024)]
	part.add (setdens (pl.lathe (rim, 64, sectors=2), 0.75), ABL2, 'shield', smooth=60, bevel=0.003)
	pads = [(0.74 * math.cos (math.radians (a)), 0.74 * math.sin (math.radians (a))) for a in range (30, 390, 60)]
	padholes = [oval (0.062, 0.062, 20, x, y) for x, y in pads]
	def block (r0, r1, a0, a1, mat, hh=0.005):
		g = GAPW / 2
		da0, da1 = math.degrees (g / max (r0, 0.05)), math.degrees (g / r1)
		n = max (2, round ((a1 - a0) / 3.0))
		out = [((r1 - g) * math.cos (math.radians (a0 + da1 + (a1 - a0 - 2 * da1) * i / n)), (r1 - g) * math.sin (math.radians (a0 + da1 + (a1 - a0 - 2 * da1) * i / n))) for i in range (n + 1)]
		if r0 > 0: out += [((r0 + g) * math.cos (math.radians (a1 - da0 - (a1 - a0 - 2 * da0) * i / n)), (r0 + g) * math.sin (math.radians (a1 - da0 - (a1 - a0 - 2 * da0) * i / n))) for i in range (n + 1)]
		b = bbox (out)
		highs.append ((region (fsh, out, padholes, grid (b[0], b[1], b[2], b[3], 0.06), h=hh, skirt=hh + 0.001, tol=0.015), mat))
	block (0.0, 0.17, 0.0, 360.0, ABL)
	for r0, r1, cnt, off in ((0.17, 0.42, 8, 0.0), (0.42, 0.66, 14, 9.0), (0.66, 0.875, 20, 3.0)):
		for i in range (cnt):
			block (r0, r1, off + 360.0 * i / cnt, off + 360.0 * (i + 1) / cnt, ABL if rng.random () < 0.6 else ABL2)
	for x, y in pads:
		p = pl.lathe ([(0.055, -0.002), (0.055, 0.004), (0.040, 0.004), (0.040, 0.0015), (0.012, 0.0015), (0.012, 0.004), (0.0, 0.004)], 20)
		highs.append ((drape (pl.move (p, (x, y, 0)), fsh), PAD))

	# ---- the shoulder: charred ablator from the ring's lip to the backshell's edge
	sho = [(1.0, 0.07), (1.016, 0.095), (1.032, 0.14), (1.040, 0.19), (1.037, 0.232), (1.034, 0.25), (R_CONE0, Z_CONE0)]
	part.add (pl.lathe (sho, 64, sectors=4), GAP, 'shoulder', smooth=50)
	def fsho (a0, a1, lift):
		"""a shoulder segment (bake only)"""
		g = math.degrees (GAPW / 2 / 1.03)
		pr = [(r + lift * 0.97, z + lift * 0.2) for r, z in sho[:6]]
		pr = [(pr[0][0] - lift - 0.001, pr[0][1] + 0.004)] + [(pr[0][0], pr[0][1] + 0.004)] + pr[1:-1] + [(pr[-1][0], pr[-1][1] - 0.004), (pr[-1][0] - lift - 0.001, pr[-1][1] - 0.004)]
		b = pl.lathe (pr, max (2, round ((a1 - a0) / 2.8125)), a0=a0 + g, a1=a1 - g)
		# (its two ends)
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
	for i in range (16):
		highs.append ((fsho (11.25 + 22.5 * i, 11.25 + 22.5 * (i + 1), 0.005), SHO))
	# (plugs over the shield's tie bolts)
	highs.append ((pl.ring_of (16, lambda i, a: pl.move (pl.rot (pl.lathe ([(0.022, 0.0), (0.022, 0.0085), (0.016, 0.0085), (0.016, 0.006), (0.0, 0.006)], 12), 'y', 90), (1.036, 0, 0.165)), a0=0.0), PAD))

	# ---- features of the backshell (patches)
	hatch = Patch (cone, 90.0, 0.94)
	DW, DH, DR = 0.62, 0.70, 0.12
	door_o = rrect (DW, DH, DR, 5, 6, 8)
	seat_o = rrect (DW + 0.030, DH + 0.030, DR + 0.015, 5, 6, 8)
	hframe_o = rrect (DW + 0.128, DH + 0.128, DR + 0.064, 5, 6, 8)
	holes.append ((hatch, seat_o))
	keep.append ((hatch, rrect (DW + 0.136, DH + 0.136, DR + 0.068, 5, 6, 8)))

	# windows: (patch, glass outline, kind)
	FW = 0.045     # a window frame's width
	windows = []
	for az in (22.5, 157.5):
		windows.append ((Patch (cone, az, 1.02), (0.24, 0.24, 0.07), 'side'))
	for az in (60.0, 120.0):
		windows.append ((Patch (cone, az, 1.56), (0.21, 0.28, 0.06), 'fwd'))
	for wp, (w, h, r), kind in windows:
		holes.append ((wp, rrect (w + 0.03, h + 0.03, r + 0.015, 4, 3, 3)))
		keep.append ((wp, rrect (w + 2 * FW + 0.008, h + 2 * FW + 0.008, r + FW + 0.004, 4, 3, 3)))

	# thruster clusters: three scarfed ports each in a steel panel
	RE, RT, NL = 0.050, 0.016, 0.15      # exit radius, throat radius, nozzle length
	clusters = []
	for k, az in enumerate ((45.0, 135.0, 225.0, 315.0)):
		cp = Patch (cone, az, 0.485)
		ports = [(-0.125, 0.015, 180.0, 42.0), (0.125, 0.015, 0.0, 42.0), (0.0, -0.055, 270.0, 28.0)]   # x, y, cant direction [deg from +x], cant
		clusters.append ((k, cp, ports))
		plate_o = rrect (0.50, 0.29, 0.07, 5, 6, 3)
		keep.append ((cp, rrect (0.510, 0.300, 0.075, 5, 6, 3)))
		for x, y, cd, cant in ports:
			a = RE / math.cos (math.radians (cant))
			holes.append ((cp, oval (a + 0.008, RE + 0.008, 20, x, y, cd)))

	# the umbilical plate, vents, antenna patches
	umb = Patch (cone, 270.0, 0.50)
	umb_o = rrect (0.34, 0.22, 0.03, 3, 5, 3)
	keep.append ((umb, rrect (0.348, 0.228, 0.034, 3, 5, 3)))
	vents = [Patch (cone, 200.0, 1.40), Patch (cone, 340.0, 1.40), Patch (cone, 247.5, 0.98), Patch (cone, 292.5, 0.98)]
	for vp in vents:
		holes.append ((vp, oval (0.034, 0.034, 16)))
		keep.append ((vp, oval (0.058, 0.058, 20)))
	ants = [Patch (cone, 0.0, 1.50), Patch (cone, 180.0, 1.50), Patch (cone, 270.0, 1.47)]
	for ap in ants: keep.append ((ap, rrect (0.228, 0.228, 0.034, 3, 3, 3)))
	lamp = Patch (cone, 90.0, 1.405)
	keep.append ((lamp, rrect (0.108, 0.068, 0.012, 2, 2, 2)))

	# ---- the backshell's shell: one triangulation of the developed cone, the openings cut out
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
	part.add (shell, GAP, 'shell', smooth=40)

	# ---- the thermal panels (bake only): three rows, each panel a tint of its own, plugged fasteners
	zr = [0.292, 0.50, 0.70, 0.93, 1.16, 1.38, 1.59, 1.795]
	rows = [(zr[i], zr[i + 1], cnt, off) for i, (cnt, off) in enumerate (((20, 0.0), (18, 7.0), (16, 11.25), (14, 3.0), (12, 15.0), (12, 0.0), (10, 12.0)))]
	plugs, patches = [], []
	for ri, (z0, z1, cnt, a00) in enumerate (rows):
		for i in range (cnt):
			b0, b1 = a00 + 360.0 * i / cnt, a00 + 360.0 * (i + 1) / cnt
			g0 = math.degrees (GAPW / 2 / cone.r ((z0 + z1) / 2))
			zz0, zz1 = z0 + GAPW / 2, z1 - GAPW / 2
			# (most panels are of the common shades; a few are darker or newer)
			mat = TPS[rng.randrange (5)] if rng.random () < 0.78 else TPS[5 + rng.randrange (4)]
			highs.append ((slab (cone, b0 + g0, b1 - g0, zz0, zz1, PANEL_H, keep), mat))
			# fasteners: plugged holes inside the corners and at mid-length
			ref = (b0 + b1) / 2
			kh = [p.to (o, ref) for p, o in keep if abs ((p.az - ref + 180.0) % 360.0 - 180.0) < 90.0]
			m = 0.035
			ma = math.degrees (m / cone.r ((z0 + z1) / 2))
			cand = [(aa, zz) for zz in (z0 + m, z1 - m) for aa in (b0 + ma, (b0 + b1) / 2, b1 - ma)]
			for aa, zz in cand:
				d = cone.dev (aa, zz, ref)
				if any (inside (d, o) or min ((d[0] - q[0]) ** 2 + (d[1] - q[1]) ** 2 for q in o) < 0.012 ** 2 for o in kh): continue
				plugs.append ((aa, zz))
			# (a repair patch on some)
			if rng.random () < 0.16:
				pa, pz = b0 + (b1 - b0) * rng.uniform (0.3, 0.7), z0 + (z1 - z0) * rng.uniform (0.35, 0.65)
				pp = Patch (cone, pa, pz)
				o = rrect (rng.uniform (0.06, 0.12), rng.uniform (0.05, 0.09), 0.008, 2, 2, 2)
				d = [pp.to (o, ref)]
				if not any (inside (q, k_) for q in d[0] for k_ in kh) and not any (inside (q, d[0]) for k_ in kh for q in k_):
					highs.append ((plate (pp, o, PANEL_H + 0.0012, PANEL_H - 0.0005), PATCH))
	pb = []
	for aa, zz in plugs:
		b = pl.lathe ([(0.0085, 0.0), (0.0085, 0.0016), (0.0050, 0.0016), (0.0050, 0.0006), (0.0, 0.0006)], 8)
		M = Patch (cone, aa, zz).frame (0, 0, PANEL_H)
		pb.append (pl.transform (b, M))
	highs.append ((pl.join (*pb), PLUG))
	# tape over two of the row joints, in lengths that overlap (cut away round the hatch and the windows)
	for zt in (0.70, 1.16):
		n = 6
		for i in range (n):
			b0, b1 = 360.0 * i / n + 17.0, 360.0 * (i + 1) / n + 17.6
			highs.append ((slab (cone, b0, b1, zt - 0.024 - 0.002 * (i % 2), zt + 0.024 + 0.003 * (i % 2), PANEL_H + 0.0012 + 0.0006 * (i % 2), keep, base=PANEL_H - 0.001), TAPE))
	# ... and at the backshell's edge above the shoulder
	for i in range (6):
		highs.append ((slab (cone, 60.0 * i, 60.0 * i + 60.4, 0.252, 0.288 + 0.002 * (i % 2), PANEL_H + 0.0012 + 0.0006 * (i % 2), base=-0.001), TAPE))

	# ---- the hatch
	f = hatch
	part.add (weld (pl.join (loft (f, seat_o, 0.0, seat_o, -0.036, 'in', dens=0.6), loft (f, seat_o, -0.036, rrect (DW - 0.06, DH - 0.06, DR - 0.03, 5, 6, 8), -0.036, 'up', dens=0.6))),
		SEAL, 'hatch_seat', smooth=40)
	hw = (0.0, 0.135)                         # the hatch window's centre
	WR = 0.092                                # its glass radius
	hd = (0.17, -0.13)                        # the handle's dish
	win_o = oval (WR + 0.012, WR + 0.012, 28, *hw)
	dish_o = oval (0.068, 0.068, 20, *hd)
	b = bbox (door_o)
	door = region (f, door_o, [win_o, dish_o], grid (b[0], b[1], b[2], b[3], 0.07), h=0.006, skirt=0.040, wall_dens=0.6)
	part.add (weld (door), DOOR, 'hatch', smooth=40, bevel=0.004)
	# (the door's face panel, its edge fasteners, latch covers: bake only)
	face_o = rrect (DW - 0.07, DH - 0.07, DR - 0.035, 5, 6, 8)
	highs.append ((region (f, face_o, [oval (WR + 0.052, WR + 0.052, 28, *hw), oval (0.085, 0.085, 20, *hd)], grid (b[0], b[1], b[2], b[3], 0.05), h=0.0085, skirt=0.003), DOOR2))
	highs.append ((studs (f, along_outline (rrect (DW - 0.035, DH - 0.035, DR - 0.0175, 5, 6, 8), 0.075), 0.006, 0.0022, 0.006), FRAME))
	for lx, ly in ((-0.20, 0.26), (0.20, 0.26), (0.245, 0.05), (-0.20, -0.26), (0.06, -0.285), (-0.245, -0.08)):
		o = rrect (0.07, 0.04, 0.008, 2, 2, 2, lx, ly)
		highs.append ((plate (f, o, 0.0115, 0.008), FRAME))
		highs.append ((studs (f, [(lx - 0.024, ly), (lx + 0.024, ly)], 0.0045, 0.002, 0.0115, 6), FRAME))
	# (a pressure equalisation valve)
	highs.append ((drape (pl.move (pl.lathe ([(0.024, 0.0), (0.024, 0.004), (0.016, 0.004), (0.016, 0.002), (0.006, 0.002), (0.006, 0.005), (0.0, 0.005)], 14), (-0.17, -0.20, 0.0085)), f), RED))
	# the frame round the opening
	part.add (band (f, seat_o, hframe_o, 0.010, 0.0, -0.002), FRAME, 'frames', smooth=40, bevel=0.003)
	highs.append ((studs (f, along_outline (rrect (DW + 0.080, DH + 0.080, DR + 0.040, 5, 6, 8), 0.062), 0.0078, 0.0030, 0.010), FRAME))
	# hinges on the left: a leaf on the frame, a leaf on the door, the barrel over the gap
	for hy in (-0.19, 0.19):
		hx = -DW / 2 - 0.0075
		hb = pl.join (pl.box (0.060, 0.105, 0.007, (-0.036, 0, 0.0135), bevel=0.002), pl.box (0.070, 0.105, 0.007, (0.040, 0, 0.0115), bevel=0.002),
			pl.rod ((0, -0.058, 0.021), (0, 0.058, 0.021), 0.0115, n=10))
		part.add (place (hb, f, hx, hy), FRAME, 'fittings', smooth=40, bevel=0.0015, lod=False)
		highs.append ((studs (f, [(hx + dx, hy + dy) for dx in (-0.045, 0.052) for dy in (-0.035, 0.0, 0.035)], 0.0045, 0.002, 0.0165 if True else 0, 6), FRAME))
	# the handle in its dish
	dish = pl.join (loft (f, dish_o, 0.006, oval (0.050, 0.050, 20, *hd), -0.026, 'in'), region (f, oval (0.050, 0.050, 20, *hd), h=-0.026))
	part.add (weld (dish), FRAME, 'hatch', smooth=40)
	hdl = pl.join (pl.rod ((-0.046, 0, -0.012), (0.046, 0, -0.012), 0.0085, n=8), pl.lathe ([(0.018, -0.026), (0.018, -0.004), (0.0, -0.004)], 10),
		pl.box (0.03, 0.012, 0.006, (0.04, 0, -0.004)))
	part.add (place (hdl, f, hd[0], hd[1], turn=35.0), RED, 'fittings', smooth=40, lod=False)

	# ---- windows: a bolted frame, the glass set back, a dark pocket behind it
	def window (wp, glass_o, frame_o, depth, top, label='frames', retainer=0.86, base=0.0):
		"""depth: how far the glass lies under the surface (a number, or a function of x, y)"""
		D = (lambda x, y: -depth (x, y)) if callable (depth) else -depth
		D2 = (lambda x, y: -depth (x, y) - 0.16) if callable (depth) else -depth - 0.16
		Dg = (lambda x, y: -depth (x, y) + 0.004) if callable (depth) else -depth + 0.004
		Dr = (lambda x, y: -depth (x, y) + 0.010) if callable (depth) else -depth + 0.010
		n = len (glass_o)
		cx, cy = sum (p[0] for p in glass_o) / n, sum (p[1] for p in glass_o) / n
		sc = lambda o, k: [(cx + (x - cx) * k, cy + (y - cy) * k) for x, y in o]
		part.add (band (wp, glass_o, frame_o, top, base, None), FRAME, label, smooth=40, bevel=0.003)
		# (the reveal down to the glass, and the retainer on it)
		part.add (weld (pl.join (loft (wp, glass_o, base, glass_o, D, 'in'), loft (wp, glass_o, Dr, sc (glass_o, retainer), Dr, 'up'),
			loft (wp, sc (glass_o, retainer), Dr, sc (glass_o, retainer), D, 'in'))), TUN, 'reveals', smooth=40, bevel=0.002)
		highs.append ((studs (wp, along_outline (sc (glass_o, (1 + retainer) / 2), 0.05), 0.0035, 0.0015, 0.0, 6) if not callable (depth) else pl.new_bm (), FRAME))
		lean = lambda hh: (lambda x, y, h=0.0: wp (x, y, (hh (x, y) if callable (hh) else hh) + h))
		part.add (region (lean (Dg), glass_o), GLASS, 'glass', smooth=None)
		pocket = pl.join (loft (wp, sc (glass_o, 0.99), D, sc (glass_o, 0.75), D2, 'in', dens=0.25), region (lean (D2), sc (glass_o, 0.75), dens=0.25))
		part.add (pocket, INT, 'inside', smooth=40, lod=False)
		highs.append ((studs (wp, along_outline ([((a[0] + b[0]) / 2, (a[1] + b[1]) / 2) for a, b in zip (glass_o, frame_o)], 0.052), 0.0068, 0.0028, top), FRAME))
	for wp, (w, h, r), kind in windows:
		go, fo = rrect (w, h, r, 4, 3, 3), rrect (w + 2 * FW, h + 2 * FW, r + FW, 4, 3, 3)
		if kind == 'side': window (wp, go, fo, 0.026, 0.011)
		else:
			# (a wedge recess: the glass leans forward, deepest at its upper edge)
			window (wp, go, fo, lambda x, y, h=h: 0.022 + (y + h / 2) / h * 0.075, 0.011)
	# the hatch's window: its frame stands on the door
	class Sub:
		def __init__ (s, p, dx, dy): s.p, s.dx, s.dy = p, dx, dy
		def __call__ (s, x, y, h=0.0): return s.p (x + s.dx, y + s.dy, h)
	window (Sub (hatch, *hw), oval (WR, WR, 28), oval (WR + 0.042, WR + 0.042, 28), 0.020, 0.0145, base=0.004)

	# ---- thruster clusters
	thr = []
	for k, cp, ports in clusters:
		plate_o = rrect (0.50, 0.29, 0.07, 5, 6, 3)
		ph = []
		for x, y, cd, cant in ports:
			a = RE / math.cos (math.radians (cant))
			c, s = math.cos (math.radians (cd)), math.sin (math.radians (cd))
			ex_o = oval (a, RE, 20, x, y, cd)
			lip_o = oval (a + 0.022, RE + 0.022, 20, x, y, cd)
			ph.append (oval (a + 0.018, RE + 0.018, 20, x, y, cd))
			part.add (band (cp, ex_o, lip_o, 0.0095, 0.0, -0.004), LIP, 'ports', smooth=40, bevel=0.003)
			# the nozzle: a bell lying back along its axis under the skin, cut off flush (scarfed)
			sn, cs = math.sin (math.radians (cant)), math.cos (math.radians (cant))
			def ring_at (t, rr):
				"""the bell's section at the fraction t of its length"""
				d = NL * t
				return oval (rr / cs, rr, 20, x - c * sn * d, y - s * sn * d, cd), -0.004 - cs * d
			r1, h1 = ring_at (0.45, RE * 0.62)
			r2, h2 = ring_at (1.0, RT)
			nz = pl.join (loft (cp, ex_o, -0.004, r1, h1, 'in', dens=0.6), loft (cp, r1, h1, r2, h2, 'in', dens=0.6), region (cp, r2, h=h2, dens=0.6))
			part.add (weld (nz), NOZ, 'ports', smooth=50)
			e = cp.dir (x, y, (c * sn, s * sn, cs))
			# (the jet's point: on its axis where the bell's wall, within 4 cm of the axis, ends)
			back = 0.45 * NL - 0.62 * RE * math.tan (math.radians (cant))
			thr.append (('r%d%s' % (k + 1, 'abc'[len (thr) % 3]), cp (x, y, -0.004) - e * back, e))
		b = bbox (plate_o)
		highs.append ((region (cp, plate_o, ph, grid (b[0], b[1], b[2], b[3], 0.05), h=0.0065, skirt=0.0075, tol=0.012), STEEL))
		highs.append ((studs (cp, along_outline (rrect (0.455, 0.245, 0.05, 5, 6, 3), 0.058), 0.0055, 0.0025, 0.0065), LIP))
		for x, y, cd, cant in ports:
			a = RE / math.cos (math.radians (cant))
			highs.append ((studs (cp, along_outline (oval (a + 0.0125, RE + 0.0125, 20, x, y, cd), 0.045), 0.0035, 0.0018, 0.0095, 6), FRAME))
	for tid, pos, e in thr: part.thruster (tid, pos, e, group='rcs', radius=0.04)

	# ---- the umbilical plate: a machined plate with electrical and fluid connectors
	f = umb
	b = bbox (umb_o)
	part.add (weld (plate (f, umb_o, 0.012, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.09))), FRAME, 'frames', smooth=40, bevel=0.003)
	conns = [(-0.105, 0.045, 0.026), (-0.035, 0.045, 0.026), (0.035, 0.045, 0.026), (-0.105, -0.04, 0.020), (-0.045, -0.04, 0.020), (0.105, 0.0, 0.040)]
	for x, y, r in conns:
		cb = pl.lathe ([(r, 0.0), (r, 0.011), (r * 0.78, 0.014), (r * 0.78, 0.004), (0.0, 0.004)], 14)
		part.add (place (cb, f, x, y, 0.012), CONN, 'fittings', smooth=40, bevel=0.0015, lod=False)
		highs.append ((place (pl.ring_of (6, lambda i, a, r=r: pl.move (pl.bolt (r * 0.11, 0.006, 6), (r * 0.45, 0, 0.004))), f, x, y, 0.012), DECK))
	highs.append ((studs (f, along_outline (rrect (0.31, 0.19, 0.02, 3, 5, 3), 0.06), 0.006, 0.003, 0.012), DECK))

	# ---- vents: a ring round a short dark duct
	for vp in vents:
		part.add (band (vp, oval (0.030, 0.030, 16), oval (0.054, 0.054, 16), 0.0085, 0.0, -0.002), FRAME, 'ports', smooth=40, bevel=0.002)
		part.add (weld (pl.join (loft (vp, oval (0.030, 0.030, 16), -0.002, oval (0.024, 0.024, 16), -0.07, 'in', dens=0.5), region (vp, oval (0.024, 0.024, 16), h=-0.07, dens=0.5))),
			NOZ, 'ports', smooth=50, lod=False)
		highs.append ((studs (vp, oval (0.042, 0.042, 6), 0.0035, 0.002, 0.0085, 6), FRAME))

	# ---- antenna patches: a flush dielectric cover, screwed down
	for ap in ants:
		o = rrect (0.22, 0.22, 0.03, 3, 3, 3)
		b = bbox (o)
		part.add (weld (plate (ap, o, 0.009, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.08))), ANT, 'frames', smooth=40, bevel=0.003)
		highs.append ((studs (ap, along_outline (rrect (0.19, 0.19, 0.02, 3, 3, 3), 0.062), 0.0045, 0.0018, 0.009, 6), FRAME))

	# ---- the hatch lamp
	lb = pl.join (pl.box (0.10, 0.06, 0.024, (0, 0, 0.012), bevel=0.004))
	part.add (place (lb, lamp), FRAME, 'fittings', smooth=40, bevel=0.002)
	part.add (place (pl.box (0.066, 0.034, 0.004, (0, -0.004, 0.0255)), lamp), LENS, 'lamp', smooth=None)
	lpos = lamp (0.0, -0.004, 0.03)
	part.light ('hatch', lpos, tuple (lamp.dir (0, 0, (0.0, -0.5, 0.86))), kind='spot', colour=[1.0, 0.95, 0.85], range=8.0, cone=80.0)

	# ---- grab handles: a bent tube on two feet
	def handle (p, x, y, L, turn):
		t = pl.tube ([(-L / 2, 0, 0.004), (-L / 2, 0, 0.058), (L / 2, 0, 0.058), (L / 2, 0, 0.004)], 0.0105, n=8, bend=0.022)
		feet = pl.join (pl.box (0.05, 0.036, 0.007, (-L / 2, 0, 0.0075), bevel=0.002), pl.box (0.05, 0.036, 0.007, (L / 2, 0, 0.0075), bevel=0.002))
		part.add (pl.uv_box (place (pl.join (t, feet), p, x, y, 0.0, turn)), HANDLE, 'handles', smooth=40, detail=True, lod=False)
	handle (hatch, 0.435, 0.06, 0.34, 90.0)
	handle (hatch, -0.455, 0.06, 0.34, 90.0)
	handle (Patch (cone, 90.0, 1.60), 0.0, 0.0, 0.26, 0.0)

	# ---- the collar and the tunnel
	col = [(R_CONE1, Z_CONE1), (0.503, 1.812), (0.500, 1.832), (0.486, 1.850), (0.462, 1.857), (0.449, 1.857)]
	part.add (pl.lathe (col, 64, sectors=2), FRAME, 'collar', smooth=40, bevel=0.003)
	highs.append ((pl.bolts_on_circle (0.5035, 48, 1.822, r=0.0055, h=0.003, outward=True), DECK))
	part.add (pl.lathe ([(R_TUN, Z_TUN0), (R_TUN, Z_TUN1)], 48, sectors=2), GAP, 'tunnel', smooth=40)
	# (the tunnel's covers: parachute bays and access panels, bake only)
	tk = []
	for a0, a1, mat in ((0, 70, TUN), (70, 110, TPS[0]), (110, 180, TUN2), (180, 250, TUN), (250, 290, TPS[2]), (290, 360, TUN2)):
		g = math.degrees (GAPW / 2 / R_TUN)
		highs.append ((slab (tun, a0 + g, a1 - g, 1.868, 2.372, PANEL_H, da=3.75), mat))
		m = math.degrees (0.03 / R_TUN)
		n = max (2, round (math.radians (a1 - a0) * R_TUN / 0.09))
		for q in range (n + 1):
			for zz in (1.898, 2.342): tk.append ((a0 + m + (a1 - a0 - 2 * m) * q / n, zz))
		for q in range (1, 5):
			for aa in (a0 + m, a1 - m): tk.append ((aa, 1.898 + (2.342 - 1.898) * q / 5))
	# (parachute mortar covers and a pair of vent grilles)
	for aa in (20.0, 160.0, 215.0, 325.0):
		mp = Patch (tun, aa, 2.13)
		highs.append ((drape (pl.lathe ([(0.085, 0.0), (0.085, 0.004), (0.070, 0.004), (0.070, 0.0025), (0.0, 0.0025)], 24), lambda x, y, h, mp=mp: mp (x, y, h + PANEL_H)), FRAME))
		highs.append ((studs (mp, oval (0.0775, 0.0775, 10), 0.0045, 0.002, PANEL_H + 0.004, 6), DECK))
	for aa in (270.0,):
		mp = Patch (tun, aa, 2.13)
		for k in range (5):
			highs.append ((plate (mp, rrect (0.10, 0.012, 0.004, 2, 2, 2, 0.0, -0.05 + 0.025 * k), PANEL_H + 0.003, PANEL_H), DECK))
	tb = []
	for aa, zz in tk:
		tb.append (pl.transform (pl.bolt (0.0055, 0.0022, 8), Patch (tun, aa, zz).frame (0, 0, PANEL_H)))
	highs.append ((pl.join (*tb), FRAME))
	for i in range (4):
		highs.append ((slab (tun, 90.0 * i, 90.0 * i + 90.5, 1.858, 1.886 + 0.002 * (i % 2), PANEL_H + 0.0012 + 0.0005 * (i % 2), da=3.75), TAPE))
	handle (Patch (tun, 55.0, 2.12), 0.0, 0.0, 0.26, 90.0)
	handle (Patch (tun, 125.0, 2.12), 0.0, 0.0, 0.26, 90.0)
	# (the forward deck inside the ring: a bolted cover with the tunnel's hatch ring)
	deck = [(0.39, LEN - 0.025), (0.39, LEN - 0.050), (0.31, LEN - 0.050), (0.31, LEN - 0.034), (0.27, LEN - 0.034), (0.27, LEN - 0.046), (0.0, LEN - 0.046)]
	part.add (planar_uv (pl.lathe (deck, 48), (40.0, 0.0)), DECK, 'deck', smooth=40, bevel=0.003)
	highs.append ((pl.bolts_on_circle (0.35, 24, LEN - 0.050, r=0.007, h=0.004), FRAME))
	highs.append ((pl.bolts_on_circle (0.29, 18, LEN - 0.034, r=0.006, h=0.003), FRAME))
	highs.append ((pl.lathe ([(0.20, LEN - 0.047), (0.20, LEN - 0.042), (0.185, LEN - 0.042), (0.185, LEN - 0.047)], 36), TUN))
	highs.append ((pl.bolts_on_circle (0.14, 6, LEN - 0.046, r=0.012, h=0.004), FRAME))

	for bm_, mat in highs:
		if len (bm_.faces): part.add_high (bm_, mat, bevel=0.0012 if mat in TPS or mat in (ABL, ABL2, SHO, STEEL, DOOR2, TUN, TUN2) else 0.0)

	# ---- markings (decal quads) and soot
	if not os.environ.get ('POD_NODECALS'):
		D = lambda bm_: part.add (bm_, pl.DECAL, 'decals')
		D (decal_ring (cone, 'soot_band', 0.256, 0.44, 4, lift=0.0045))
		D (decal (hatch, 'txt_rescue', -0.61, -0.12, 0.30, lift=0.0065, nx=5))
		D (decal (hatch, 'flag_us', 0.60, -0.12, 0.26, lift=0.0065, nx=5))
		D (decal (hatch, 'txt_hatch', 0.0, -0.075, 0.17, lift=0.0105, nx=3))
		for k, cp, ports in clusters:
			D (decal (cp, 'scorch', -0.385, 0.02, 0.20, 0.30, turn=-90.0, lift=0.0075, nx=3, ny=4))
			D (decal (cp, 'scorch', 0.385, 0.02, 0.20, 0.30, turn=90.0, lift=0.0075, nx=3, ny=4))
			D (decal (cp, 'scorch', 0.0, -0.215, 0.16, 0.10, turn=0.0, lift=0.0075, nx=3, ny=2))
			D (decal (cp, 'txt_caution', 0.0, 0.185, 0.16, lift=0.0065, nx=3))
		D (decal (vents[0], 'txt_vent', 0.0, 0.085, 0.10, lift=0.0065))
		D (decal (vents[1], 'txt_vent', 0.0, 0.085, 0.10, lift=0.0065))
		D (decal (vents[2], 'stain', 0.0, -0.11, 0.16, 0.20, lift=0.0055))
		D (decal (vents[3], 'soot_streak', 0.0, -0.17, 0.10, 0.30, turn=180.0, lift=0.0055, ny=4))
		D (decal (umb, 'hazard', 0.0, 0.135, 0.34, 0.022, lift=0.0065, nx=5))
		D (decal (umb, 'txt_nostep', -0.02, -0.15, 0.16, lift=0.0065, nx=3))
		D (decal (Patch (tun, 90.0, 2.12), 'txt_dock', 0.0, 0.10, 0.13, lift=0.0065, nx=3))
		D (decal (Patch (tun, 90.0, 2.12), 'arrow', 0.0, 0.03, 0.10, turn=90.0, lift=0.0065))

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
	part.view ('pilot', (0.0, 0.16, 1.02), (0.0, 0.50, 0.866))
	part.panel ('main', (0.0, 0.0, 1.50), (0.0, -0.26, -0.966), (0.0, 0.966, -0.26), 0.80, 0.40)
	cab = pl.lathe ([(0.0, 0.10), (0.88, 0.10), (0.93, 0.28), (0.44, 1.78), (0.39, 2.38), (0.0, 2.38)], 32)
	part.volume ('cabin', cab)
	part.hull_lathe ([(1.014, 0.0), (1.040, 0.15), (1.040, 0.22), (R_CONE1 + 0.004, Z_CONE1)], 20)
	part.hull_lathe ([(R_CONE1 + 0.004, Z_CONE1), (0.464, 1.86), (0.464, LEN)], 20)
	part.hull_lathe ([(0.94, 0.03), (0.90, capz (0.90)), (0.62, capz (0.62)), (0.32, capz (0.32)), (0.0, ZS)], 20)
	# pressure vessel and backshell 1150 kg + heat shield 380 kg + systems (life support, avionics, attitude
	# system, recovery gear) 1100 kg + crew allowance 3 x 90 kg
	return {
		'mass': 2900, 'massRule': 'structure 1150 + heat shield 380 + systems 1100 + crew allowance 3 x 90 kg',
		'cg': [0, 0, 0.9], 'inertia': 'auto',
		'drag': {'cw': 0.9, 'area': pl.rnd (math.pi * 1.0 * 1.0, 3)},
		'structure': {'loadFactor': 10, 'maxTemp': 3000},
		'crew': 3,
	}
