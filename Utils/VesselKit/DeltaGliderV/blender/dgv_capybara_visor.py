# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The clear bubble of the mascot's helmet: a moulded acrylic one that has been handled. Outside Blender, with the asset environment
(Utils/BlenderMsh/ddsenc.py): python dgv_capybara_visor.py, after dgv_capybara_game.py. It replaces the group `Visor` of
Meshes/DeltaGliderV/loose_capybara.msh and writes Textures/DeltaGliderV/dgvl_visor*.dds.

An outer and an inner wall with a lip between them. Its opacity is in the texture: a thin haze, more in the thick edge, scratches,
fingerprints, dust; the gloss map dulls these, the relief is the waviness of the moulding. The group's flag 0x04000000
(VkMesh::GRP_GLASS) makes it close up towards its outline, where the eye looks along the wall."""

import math, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
HERE = os.path.dirname (os.path.abspath (__file__)); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..')); sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om

# the helmet as in dgv_capybara.py [cm, z up, face to -y], and the game mesh's frame (dgv_capybara_game.py)
C, R, Z0, CUT = np.array ((0, -.95, 9.05)), 4.75, 5.95, -.05
FN = np.array ((0, -.93, .37)); FN = FN / np.linalg.norm (FN)
MID, SCALE = np.array ((0, -.75, 6.3)), .0080
OUT, THICK = R + .02, .30
X = np.array ((1., 0, 0)); Y = np.cross (X, FN); Y = Y if Y[2] > 0 else -Y
TMAX = math.acos (CUT / R) + .02                    # from the middle to the rim [rad]
N = 1024; MAPR = .485                               # the sheet: the outer wall left, the inner right; a disc each, angle from the middle

def direction (t, p): return FN * math.cos (t) + (X * math.cos (p) + Y * math.sin (p)) * math.sin (t)
def uv (t, p, inner): s = MAPR * t / TMAX; return ((.5 + s * math.cos (p) + inner) / 2, .5 - s * math.sin (p))

# ---------------------------------------------------------------- the mesh
RINGS, SEG = 22, 64
def edge (p, r):
	"""how far the wall goes in this direction: to the rim, or to the neck"""
	lo, hi = 0.0, TMAX
	if C[2] + r * direction (hi, p)[2] >= Z0: return hi
	for _ in range (30): m = (lo + hi) / 2; lo, hi = (m, hi) if C[2] + r * direction (m, p)[2] >= Z0 else (lo, m)
	return lo
def wall (g, r, inner):
	first = len (g.vtx); sign = -1 if inner else 1
	def put (t, p):
		d = direction (t, p); c = (C + d * r - MID) * SCALE; n = d * sign; u = uv (t, p, inner); g.vtx.append (tuple (round (float (a), 6) + 0.0 for a in (c[0], c[2], c[1], n[0], n[2], n[1], *u)))
	put (0, 0); E = [edge (2 * math.pi * k / SEG, r) for k in range (SEG)]
	for i in range (1, RINGS + 1):
		for k in range (SEG): put (E[k] * i / RINGS, 2 * math.pi * k / SEG)
	at = lambda i, k: first if i == 0 else first + 1 + (i - 1) * SEG + k % SEG
	for i in range (RINGS):
		for k in range (SEG):
			for t in ((at (i, k), at (i + 1, k), at (i + 1, k + 1)), (at (i, k), at (i + 1, k + 1), at (i, k + 1))):
				if len (set (t)) == 3: face (g, t)
	return [at (RINGS, k) for k in range (SEG)]
def face (g, t):
	a, b, c = (np.array (g.vtx[i][:3]) for i in t); n = np.mean ([g.vtx[i][3:6] for i in t], 0)
	g.tri.append (t if np.dot (np.cross (b - a, c - a), n) > 0 else (t[0], t[2], t[1]))          # (turned as the toy's: see check)
g = om.Group (); g.label = 'Visor'; g.flag = 0x0C000000
a = wall (g, OUT - THICK, 1); b = wall (g, OUT, 0)          # (the inner one first: it is drawn first)
lip = len (g.vtx)
for q in (a, b):
	for k in range (SEG): p = 2 * math.pi * k / SEG; d = -FN if edge (p, OUT) >= TMAX - 1e-6 else np.array ((0, 0, -1.)); v = g.vtx[q[k]]; g.vtx.append ((*v[:3], *(round (float (x), 6) + 0.0 for x in (d[0], d[2], d[1])), *g.vtx[b[k]][6:8]))
for k in range (SEG):
	j = (k + 1) % SEG; face (g, (lip + k, lip + SEG + k, lip + SEG + j)); face (g, (lip + k, lip + SEG + j, lip + j))
path = os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'loose_capybara.msh'); m = om.read_msh (path)
toy = m.groups[0]; s = [np.sign (np.dot (np.cross (np.subtract (toy.vtx[y][:3], toy.vtx[x][:3]), np.subtract (toy.vtx[z][:3], toy.vtx[x][:3])), toy.vtx[x][3:6])) for x, y, z in toy.tri[::37]]
if np.mean (s) < 0: g.tri = [(x, z, y) for x, y, z in g.tri]
def shut (toy, x0=.037, tol=.0006):
	"""the discs at the helmet's pivots have no backs, seen past the bubble's edge: a fan over each open rim there"""
	key = lambda i: tuple (round (float (c) / 2e-5) for c in toy.vtx[i][:3]); E = {}
	for t in toy.tri:
		for a_, b_ in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])): E.setdefault (frozenset ((key (a_), key (b_))), []).append ((a_, b_))
	rim = [e[0] for e in E.values () if len (e) == 1 and all (abs (abs (toy.vtx[i][0]) - x0) < tol for i in e[0])]; n = 0
	for s_ in (1, -1):
		r_ = [e for e in rim if toy.vtx[e[0]][0] * s_ > 0]
		if len (r_) < 8: continue
		v = np.array ([toy.vtx[i] for e in r_ for i in e], float); q_ = toy.vtx[r_[0][0]]; nrm = (-s_, 0, 0); first = len (toy.vtx); toy.vtx.append ((*(float (c) for c in v[:, :3].mean (0)), *nrm, *q_[6:8]))
		for a_, b_ in r_: k = len (toy.vtx); toy.vtx += [(*toy.vtx[i][:3], *nrm, *q_[6:8]) for i in (b_, a_)]; toy.tri.append ((first, k, k + 1)); n += 1
	return n
print ('pivots shut with', shut (toy), 'triangles')
g.mat, g.tex = 1, 1
q = om.Material ('visor'); q.diffuse = q.ambient = [1, 1, 1, .99]; q.specular = [1, 1, 1, 1]; q.power = 80; q.emissive = [0, 0, 0, 1]
m.materials = [m.materials[0], q]; m.textures = [m.textures[0], ('DeltaGliderV/dgvl_visor.dds', '')]; m.groups = [toy, g]; om.write_msh (path, m)
print ('Visor: %d corners, %d triangles' % (len (g.vtx), len (g.tri)))

# ---------------------------------------------------------------- the sheet
rnd = np.random.default_rng (7)
yy, xx = np.mgrid[0:N, 0:N]; dx, dy = (xx + .5) / N - .5, .5 - (yy + .5) / N
T = np.hypot (dx, dy) / MAPR * TMAX; P = np.arctan2 (dy, dx); ct, st = np.cos (T), np.sin (T)
D = FN * ct[..., None] + (X * np.cos (P)[..., None] + Y * np.sin (P)[..., None]) * st[..., None]
border = np.minimum ((TMAX - T) * R, (C[2] + R * D[..., 2] - Z0))          # [cm] from the edge
def soft (size, seed):
	"""a smooth noise, 0..1"""
	k = max (int (N / size), 2); i = Image.fromarray (np.random.default_rng (seed).random ((k + 3, k + 3)).astype (np.float32)); a = np.asarray (i.resize ((N, N), Image.BICUBIC)); return np.clip ((a - .2) / .6, 0, 1)
def strokes (n, length, seed, width=(1, 2), bend=.5):
	r = np.random.default_rng (seed); i = Image.new ('L', (N * 2, N * 2)); d = ImageDraw.Draw (i)
	for _ in range (n):
		x, y = r.uniform (.1, .9, 2) * N * 2; h = r.uniform (0, 2 * math.pi); L = r.uniform (.3, 1) * length * 2; k = r.normal (0, bend) / L; pts = []
		for _ in range (24): pts.append ((x, y)); x += math.cos (h) * L / 24; y += math.sin (h) * L / 24; h += k * L / 24
		d.line (pts, fill=int (r.uniform (70, 255)), width=int (r.integers (width[0], width[1] + 1)))
	return np.asarray (i.resize ((N, N), Image.BOX), np.float32) / 255
def smudges (seed, spots):
	"""fingerprints: ridges about a bent middle, pressed unevenly"""
	a = np.zeros ((N, N), np.float32)
	for x, y, size, turn in spots:
		u = (xx / N - x) / size; v = (yy / N - y) / size; u, v = u * math.cos (turn) + v * math.sin (turn), (v * math.cos (turn) - u * math.sin (turn)) / 1.4
		r = np.hypot (u, v); ridge = .5 + .5 * np.sin (34 * np.hypot (u, v + .25 + .12 * np.sin (3 * u)))
		a = np.maximum (a, np.clip ((1 - r) * 3, 0, 1) * (.45 + .55 * ridge) * (.35 + .65 * soft (60, seed)))
	return a
def sheet (inner):
	lip = np.clip (1 - border / .34, 0, 1); near = np.clip (1 - border / 1.5, 0, 1) ** 2; line = np.exp (-((border - .40) / .05) ** 2)
	scratch = strokes (8 if inner else 46, 150, 3 + inner) * .8 + strokes (5 if inner else 36, 45, 13 + inner, (2, 3), .2) * .6
	print_ = np.zeros ((N, N), np.float32) if inner else smudges (5, [(.70, .33, .055, .5), (.775, .40, .05, .8), (.27, .60, .055, -.6), (.36, .22, .045, 1.3)])
	wipe = soft (190, 31 + inner) * soft (40, 33 + inner)          # (where a cloth went over it)
	r = np.random.default_rng (41 + inner); dust = np.zeros ((N, N), np.float32); k = 160 if inner else 420; dust[r.integers (0, N, k), r.integers (0, N, k)] = r.uniform (.3, 1, k); i = Image.fromarray ((dust * 255).astype (np.uint8)).filter (ImageFilter.GaussianBlur (.8)); dust = np.clip (np.asarray (i, np.float32) / 255 * 3.5, 0, 1)
	alpha = HAZE + .04 * wipe + .16 * near + .42 * lip + .22 * line + .27 * np.clip (scratch, 0, 1) + .15 * print_ + .32 * dust
	rough = .06 + .10 * wipe + .30 * np.clip (scratch, 0, 1) + .35 * print_ + .5 * dust + .12 * lip
	h = 2.2 * soft (230, 51 + inner) + .5 * soft (90, 53 + inner) - .10 * scratch + 1.2 * lip          # [texels] the moulding's waves
	gy, gx = np.gradient (h); n = np.stack ([-gx, -gy, np.ones_like (gx)], -1); n /= np.linalg.norm (n, axis=-1, keepdims=True)
	col = np.ones ((N, N, 3)) * (.80, .86, .90); col = col * (1 - .3 * lip[..., None]) + .06 * dust[..., None]
	return np.concatenate ([col, np.clip (alpha, 0, .9)[..., None]], -1), 1 - np.clip (rough, 0, 1), n * .5 + .5
HAZE = .03
S = [sheet (i) for i in (0, 1)]; col, gloss, norm = (np.concatenate ([s[k] for s in S], 1) for k in range (3))
work = tempfile.mkdtemp ()
for name, a, kind in (('dgvl_visor', col, 'color'), ('dgvl_visor_rghn', np.stack ([gloss] * 3, -1), 'gray'), ('dgvl_visor_norm', norm, 'normal')):
	i = Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8)); p = os.path.join (work, name + '.png'); i.save (p)
	subprocess.check_call ([sys.executable, os.path.join (ROOT, 'Utils', 'BlenderMsh', 'ddsenc.py'), p, os.path.join (ROOT, 'Textures', 'DeltaGliderV', name + '.dds'), kind])
print ('pictures in', work)
