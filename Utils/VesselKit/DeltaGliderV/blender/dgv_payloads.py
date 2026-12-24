# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The payloads of the DG-V's bay: Meshes/DeltaGliderV/Payloads/*.msh.

    blender -b --factory-startup -P dgv_payloads.py -- <work dir> [<id> ...]

Drawn in the ship's frame as they stand at the bay's front (x right, y up, z ahead; u = 2.9 - z runs aft from there), then moved to
each payload's own origin, its centre of mass. A payload's body keeps to the box its file draws (Config/DeltaGliderV/Payloads); see
check (). The living module has two meshes: its outside, and living_module_in, a cabin's inside with what day and night move.
Textures: dgv_payload_paint.py. Writes DgvPayloadMesh.h: groups and hinges."""

import json, math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_seat as S
from dgv_panel_kit import Grp, CLS, ROOT
from dgv_seat import A3, unit, Fr, loop, slab, solid, turned, tube, smooth, grid, screw, Pad
from dgv_payload_paint import DECAL, SCREEN, DW, DH
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om
S.unplace = lambda q: tuple (float (v) for v in q)          # (dgv_seat draws on the panel's page: here straight into the ship)

FRONT = 2.9
# name: diffuse, specular, power, emission, texture, one repeat of it [m]
MATS = {
	'blanket': ((1, 1, 1), .10, 10, 0, 'dgvl_blanket', .50), 'foil': ((1, 1, 1), .8, 40, 0, 'dgvl_foil', .60), 'solar': ((1, 1, 1), .6, 60, 0, 'dgvl_solar', .48), 'alu': ((1, 1, 1), .5, 30, 0, 'dgvl_alu', .40),
	'white': ((1.32, 1.31, 1.28), .15, 20, 0, 'dgvp_plate', .42), 'grey': ((.62, .63, .65), .15, 20, 0, 'dgvp_plate', .42), 'dark': ((.10, .105, .115), .2, 25, 0, 'dgvp_plate', .42), 'yellow': ((1.15, .80, .10), .2, 25, 0, 'dgvp_plate', .42), 'red': ((.85, .10, .07), .2, 25, 0, 'dgvp_plate', .42),
	'orange': ((1.15, .52, .10), .2, 25, 0, 'dgvp_plate', .42), 'blue': ((.30, .47, .60), .2, 25, 0, 'dgvp_plate', .42), 'olive': ((.42, .46, .36), .15, 20, 0, 'dgvp_plate', .42), 'wall': ((1.18, 1.18, 1.15), .12, 15, 0, 'dgvp_plate', .42), 'wet': ((.62, .80, .90), .15, 25, 0, 'dgvp_plate', .42),
	'locker': ((1.42, 1.42, 1.38), .16, 22, 0, 'dgvp_plate', .42), 'top': ((1.02, 1.04, 1.05), .2, 30, 0, 'dgvp_plate', .42), 'grip': ((.42, .43, .45), .1, 10, 0, 'dgvl_grip', .16), 'case': ((.62, .60, .50), .1, 12, 0, 'dgvl_grip', .16), 'casedark': ((.24, .27, .31), .1, 12, 0, 'dgvl_grip', .16),
	'seat': ((.40, .47, .56), .12, 12, 0, 'dgvp_seat', .22), 'webbing': ((.13, .15, .18), .12, 12, 0, 'dgvp_seat', .22), 'linen': ((.95, .93, .88), .05, 8, 0, 'dgvp_lining', .12), 'bag': ((.62, .76, .88), .05, 8, 0, 'dgvp_lining', .10), 'strap': ((1.3, .85, .35), .05, 8, 0, 'dgvp_lining', .05), 'felt': ((1.05, 1.06, 1.06), .05, 8, 0, 'dgvp_lining', .24),
	'glass': ((.02, .022, .026), .9, 80, 0, None, 1), 'suit': ((1.9, 1.86, 1.78), .08, 10, 0, 'dgvp_lining', .10), 'slate': ((.36, .41, .47), .15, 20, 0, 'dgvp_plate', .42), 'velcro': ((.10, .24, .62), .03, 6, 0, 'dgvp_lining', .05), 'rail': ((.16, .36, .78), .5, 40, 0, 'dgvp_plate', .42), 'pouch': ((.86, .88, .90), .7, 50, 0, None, 1), 'clear': ((.75, .82, .86), .9, 90, 0, None, 1), 'gold': ((.80, .52, .14), 1, 110, 0, None, 1), 'mirror': ((.16, .17, .18), 1, 120, 0, None, 1), 'water': ((.10, .13, .15), .55, 250, 0, None, None), 'foodpack': ((1.75, 1.5, 1.0), .25, 25, 0, 'dgvp_lining', .20), 'redglass': ((.16, .012, .010), .8, 60, 0, None, 1), 'emer': ((.16, .012, .010), 0, 0, (1, .07, .04), None, 1), 'lamp': ((.02, .02, .02), 0, 0, 1, 'dgvp_seat_lamp', None), 'night': ((.02, .02, .02), 0, 0, .35, 'dgvp_seat_lamp', None), 'decal': ((1, 1, 1), .1, 12, 0, 'dgvl_decal', None), 'screen': ((.02, .02, .02), .3, 40, 1, 'dgvl_screen', None),
}
ALPHA = {'decal': .998, 'clear': .16, 'water': .42}          # (the others are opaque)
X, Y, Z = A3 (1, 0, 0), A3 (0, 1, 0), A3 (0, 0, 1)

class Mesh:
	"""a payload: its groups, by name and material"""
	def __init__ (s, id): s.id = id; Grp.all = s.g = {}
	def __call__ (s, mat, part='Body'):
		"""the group of a material in a part that moves as one"""
		n = part + '_' + mat
		if n not in s.g: s.g[n] = Grp (n, mat); s.g[n].part = part
		return s.g[n]
def box (g, lo, hi, r=.012, b=.004, k=3):
	"""a box between two corners with all its edges rounded"""
	lo, hi = np.minimum (lo, hi).astype (float), np.maximum (lo, hi).astype (float); d = hi - lo; c = (lo + hi) / 2; a = int (np.argmin (d)); ax = (X, Y, Z); u, v = [i for i in range (3) if i != a]; m = min (d[u], d[v]) * .49
	slab (g, Fr (c, ax[u], ax[v], ax[a]), d[u], d[v], -d[a] / 2, d[a] / 2, 'plate', min (r, m), min (b, d[a] * .45), 3, k, low=True, caps=(1, 1))
def face (o, n, up=Y): n = np.array (n, float); return Fr (o, np.cross (up, n) if abs (up @ n) < .9 else X, up, n)          # a frame on a wall: x along it, z out of it
def quad (g, fr, w, h, uv, out=.0012):
	"""a flat piece with its own place on a texture (x0, y0, x1, y1; v down), readable from its front"""
	if g.uvq is None: g.uvq = {}
	P = [fr (a, b, out) for a, b in ((-w / 2, h / 2), (w / 2, h / 2), (w / 2, -h / 2), (-w / 2, -h / 2))]; T = [(uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3])]; i = len (g.v); g.v += [tuple (p) for p in P]
	for k, t in enumerate (T): g.uvq[i + k] = t
	n = np.cross (P[1] - P[0], P[2] - P[0]); f = [i, i + 1, i + 2, i + 3]; g.f.append ((f if n @ fr.z < 0 else f[::-1], 1, 0, 0))
def label (M, name, o, n, h, up=Y, part='Body', out=.0012, right=None):
	"""a stencil h high; `right`: the way it reads (else as seen from in front, Orbiter's frame being left-handed)"""
	x, y, w, t = DECAL[name]; n = np.array (n, float); up = np.array (up, float); r = np.cross (n, up) if right is None else np.array (right, float); quad (M ('decal', part), Fr (o, r, up, n), h * w / t, h, (x / DW, y / DH, (x + w) / DW, (y + t) / DH), out)
def screen (M, name, o, n, w, h, part, out=.0012, up=Y, mat='screen'): x, y, a, b = SCREEN[name]; n = np.array (n, float); quad (M (mat, part), Fr (o, np.cross (n, up), up, n), w, h, (x / 512, y / 512, (x + a) / 512, (y + b) / 512), out)
def lamp (M, o, n, w, h, part, up=Z, mat='lamp', out=.001): n = np.array (n, float); quad (M (mat, part), Fr (o, np.cross (n, up), up, n), w, h, (0, 0, 1, 1), out)
def bar (g, a, b, h=.045, r=.011, n=None):
	"""a grab rail from a to b, h off its wall (n: its normal)"""
	a, b, n = np.array (a, float), np.array (b, float), np.array (n, float); d = unit (b - a); tube (g, smooth ([a, a + n * h * .7, a + n * h + d * .025, b + n * h - d * .025, b + n * h * .7, b], 5), r, 'plate', 12)
	for p in (a, b): u = d; turned (g, Fr (p, u, np.cross (n, u), n), [(r * 2.1, 0), (r * 2.1, .004), (r * 1.5, .006)], 'plate', 16)
def bolts (g, P, n, r=.007): [screw (g, p, n, r) for p in P]
def profile (g, pts, z0, z1, b=.0, caps=(1, 1)): solid (g, [[A3 (x, y, z) for x, y in pts] for z in (z0, z1)], 'plate', caps)

# ---------------------------------------------------------------- the living module

MX, MB, MT, CH = .97, -.55, 1.17, .115          # its box: half its width, bottom, top, the roof edges' bevel
IX, IB, IT, IC, ZF, ZA = .90, -.50, 1.105, .09, 2.80, -.030          # inside: walls, floor, ceiling, bevel, front and rear wall
DOOR = dict (y=.305, w=.70, h=1.45, r=.11)          # as dgv_lock.OUT: the airlock's outer door
def hull_loop (x, b, t, c, f=.05): return [(x, t - c), (x - c, t), (-x + c, t), (-x, t - c), (-x, b + f), (-x + f, b), (x - f, b), (x, b + f)]
def wall_open (g, z, side, x, b, t, c, d, grow=.012):
	"""an end wall with the door's opening"""
	from mathutils import Vector
	from mathutils.geometry import tessellate_polygon
	out = [(x, b), (x, t - c), (x - c, t), (-x + c, t), (-x, t - c), (-x, b)]; q = [(a, e + d['y']) for a, e in loop (d['w'] + 2 * grow, d['h'] + 2 * grow, d['r'] + grow, 8) (0)][::-1]; P = out + q; m = {}
	for t3 in tessellate_polygon ([[Vector ((*p, 0)) for p in k] for k in (out, q)]):
		V = [A3 (*P[i], z) for i in t3]; n = np.cross (V[1] - V[0], V[2] - V[0]); S.emit (g, m, V if n[2] * side < 0 else V[::-1], 'plate')
def rim (g, d, prof, inward=True):
	"""a band round the opening: (how far out from its edge, z), facing its middle or away from its own core"""
	R = np.array ([[A3 (a, e + d['y'], z) for a, e in loop (d['w'] + 2 * o, d['h'] + 2 * o, d['r'] + o, 8) (0)] for o, z in prof]); core = R.mean (0); mid = A3 (0, d['y'], 0); m = {}
	for a, b in zip (R, R[1:]):
		for i in range (len (a)):
			j = (i + 1) % len (a); q = [a[i], b[i], b[j], a[j]]; c = sum (q) / 4; to = (mid - c) * (1, 1, 0) if inward else c - core[[i, j]].mean (0); n = np.cross (q[1] - q[0], q[3] - q[0]) + np.cross (q[2] - q[1], q[3] - q[1]); S.emit (g, m, q if n @ to < 0 else q[::-1], 'plate')

def module_out (M):
	w, al, dk, ye = M ('blanket'), M ('alu'), M ('dark'), M ('yellow'); z0, z1 = 2.862, -.048; sh = MX - .022
	profile (w, hull_loop (sh, MB + .03, MT - .022, CH - .009), z1 + .004, z0 - .004, caps=(1, 0)); wall_open (al, z0 - .004, 1, sh, MB + .03, MT - .022, CH - .009, DOOR)
	st = [z0 - .032, 2.13, 1.41, .69, z1 + .032]
	for z in st:          # ring frames, with their cap strips and bolts
		for x, h, c in ((MX - .006, .032, CH), (MX, .012, CH)): solid (al, [[A3 (a, b, z + e) for a, b in hull_loop (*q)] for q, e in (((sh - .02, MB + .05, MT - .044, CH - .01), -h), ((x, MB, MT - (MX - x), c), -h), ((x, MB, MT - (MX - x), c), h), ((sh - .02, MB + .05, MT - .044, CH - .01), h))], 'plate', (0, 0))
		for s in (1, -1): bolts (al, [A3 (s * (MX - .006), y, z + e) for y in np.arange (MB + .11, MT - CH - .02, .118) for e in (-.022, .022)], (s, 0, 0), .0052)
		bolts (al, [A3 (x, MT - .006, z + e) for x in np.arange (-.78, .79, .12) for e in (-.022, .022)], (0, 1, 0), .0052)
	for a, b in zip (st, st[1:]):          # blankets between them, a pad to a field, turned in at the edges
		zc, zl = (a + b) / 2, a - b - .072
		for s in (1, -1):
			for y0, y1 in ((MB + .075, .285), (.300, MT - CH - .012)): slab (w, Fr (A3 (s * (sh - .004), (y0 + y1) / 2, zc), Z * s, Y, X * s), zl, y1 - y0, 0, .019, 'plate', .03, .013, 4, 5)
		for x0, x1 in ((-.83, -.012), (.012, .83)): slab (w, Fr (A3 ((x0 + x1) / 2, MT - .026, zc), X, Z, Y), x1 - x0, zl, 0, .019, 'plate', .03, .013, 4, 5)
	for s in (1, -1):          # keel rails, on the bay's
		box (al, (s * .575, MB, z1 + .01), (s * .665, MB + .034, z0 - .01), .006, .003)
		for z in (2.45, .33):          # trunnions: a fitting on the wall and its pin
			f = Fr (A3 (s * (sh - .004), .80, z), Z, Y, X * s); slab (al, f, .20, .20, 0, .021, 'plate', .03, .004); turned (al, Fr (f (0, 0, .012), f.x, f.y, f.z), [(.050, 0), (.050, .011), (.042, .0135)], 'plate', 28); bolts (al, [f (a, b, .021) for a in (-.08, .08) for b in (-.08, .08)], f.z, .008)
	yl = lambda p, q, n: bar (ye, p, q, .034, .0095, n)          # (rails on the roof, low enough for the doors)
	for s in (1, -1): bar (ye, A3 (s * .60, MT - .036, 2.03), A3 (s * .60, MT - .036, 1.51), .024, .0085, Y); bar (ye, A3 (s * .60, MT - .036, .59), A3 (s * .60, MT - .036, .09), .024, .0085, Y)
	# the front: the ring that meets the airlock's door, its soft seal, a keep-out line
	rim (al, DOOR, [(.012, z0 - .06), (.012, z0 + .014)]); rim (al, DOOR, [(.012, z0 + .014), (.090, z0 + .014), (.094, z0 + .010), (.094, z0 - .006)], False); rim (dk, DOOR, [(.026, z0 + .012), (.028, z0 + .026), (.036, z0 + .033), (.046, z0 + .033), (.054, z0 + .026), (.056, z0 + .012)], False)
	q = [A3 (a, e + DOOR['y'], z0 + .014) for a, e in loop (DOOR['w'] + .150, DOOR['h'] + .150, DOOR['r'] + .07, 8) (0)]; L = np.cumsum ([0] + [np.linalg.norm (q[(i + 1) % len (q)] - q[i]) for i in range (len (q))])
	for t in np.arange (.04, L[-1], .14): i = int (np.searchsorted (L, t, 'right')) - 1; k = (t - L[i]) / (L[i + 1] - L[i]); screw (al, q[i] * (1 - k) + q[(i + 1) % len (q)] * k, Z, .008)
	for s in (1, -1):          # plugs for air, water and power beside the door
		f = Fr (A3 (s * .72, .02, z0 - .004), X, Y, Z); slab (dk, f, .24, .40, 0, .010, 'plate', .02, .004)
		for k, (y, r) in enumerate (((.12, .042), (0, .050), (-.125, .036))): turned (al, Fr (f (0, y, .010), X, Y, Z), [(r, 0), (r, .012), (r * .86, .015), (r * .80, .015), (r * .80, .006)], 'plate', 28); turned (M ('orange' if k == 1 else 'blue'), Fr (f (0, y, .016), X, Y, Z), [(r * .72, 0), (r * .72, .006), (r * .5, .008)], 'plate', 20)
	# the rear: a pressure dome's ribs, a round hatch plate, the exhaust of its air, two lifting eyes
	b = A3 (0, .31, z1 + .004); f = Fr (b, X, Y, -Z); slab (w, f, 1.70, 1.44, 0, .010, 'plate', .10, .008); turned (al, Fr (f (0, .02, .008), X, Y, -Z), [(.40, 0), (.40, .012), (.385, .018), (.35, .018), (.34, .012), (.0, .012)], 'plate', 64, (0, 0)); bolts (al, [f (.367 * math.cos (a), .02 + .367 * math.sin (a), .024) for a in np.arange (24) * math.pi / 12], -Z, .008)
	turned (dk, Fr (f (0, .02, .018), X, Y, -Z), [(.075, 0), (.075, .010), (.060, .014), (.02, .014)], 'plate', 32)
	for s in (1, -1): slab (dk, Fr (f (s * .62, .48, .009), X, Y, -Z), .26, .16, 0, .006, 'plate', .02, .003); [slab (al, Fr (f (s * .62, .43 + .02 * i, .014), X, unit (Y - .6 * Z), unit (-Z - .6 * Y)), .22, .014, 0, .003, 'plate', .003, .001, 1, 1) for i in range (6)]
	label (M, 'module', (MX + .0005 - .006, .62, 1.05), X, .085); label (M, 'module', (-MX - .0005 + .006, .62, 1.05), -X, .085)
	for s in (1, -1): label (M, 'plate', (s * (MX - .006), .14, 1.77), (s, 0, 0), .11); label (M, 'lift', (s * (MX - .006), .97, 2.45), (s, 0, 0), .05); label (M, 'stripes', (s * .46, MT - .006, 2.55), Y, .040, up=Z)
	label (M, 'keepout', (0, 1.085, z0 - .003), Z, .038); label (M, 'module', (0, MT - .006, 1.05), Y, .10, up=-Z)

SEAT, BEDW = -.02, .56          # the benches' top; a bed's width
# What a hand moves: id, the words to open and to shut it, how (0: slides, 1: turns), a point of its axis, the axis, how far [m or deg], how long [s],
# the part it rides on. A part is modelled shut. Turns are v cos a + (axis x v) sin a + .., as DgvPanel.h's.
MOVES, LAMPS, WATER = [], [], []
def move (part, opens, shuts, turn, at, axis, amount, time, on=''): MOVES.append ((part, opens, shuts, turn, A3 (*at), A3 (*axis), math.radians (amount) if turn else amount, time, on)); return part
def hollow (g, lo, hi, t, open_, shelf=None):
	"""a carcass of plates t thick between two corners, without its `open_` side ('-x', '+x', ..)"""
	lo, hi = np.minimum (lo, hi).astype (float), np.maximum (lo, hi).astype (float)
	for i, c in enumerate ('xyz'):
		for sg_, e in (('-', 0), ('+', 1)):
			if sg_ + c == open_: continue
			a, b = lo.copy (), hi.copy (); (b if e == 0 else a)[i] = lo[i] + t if e == 0 else hi[i] - t; box (g, a, b, .003, .0012, 2)
def latch (M, part, f, r=.013):
	"""a quarter-turn latch: a dark cup, a slotted stud in it, the mark that it is shut"""
	turned (M ('dark', part), f, [(r * 1.5, 0), (r * 1.5, .0022), (r * 1.25, .003), (r * 1.1, .0008)], 'plate', 24, (0, 0)); turned (M ('alu', part), f, [(r, 0), (r, .0040), (r * .85, .0050), (0, .0050)], 'plate', 22); slab (M ('dark', part), Fr (f (0, 0, .0049), f.x, f.y, f.z), r * 1.35, r * .30, 0, .0005, 'plate', .001, .0002)
def loops (M, part, f, w, h): slab (M ('velcro', part), f, w, h, 0, .0022, 'plate', .004, .0008)          # a patch of hook and loop
def front (M, part, f, w, h, pull=(0, .1), patches=(), latches=None):
	"""a stowage locker's front: a painted panel with a raised rim, quarter-turn latches at its corners, a finger pull, hook-and-loop patches"""
	slab (M ('locker', part), f, w, h, 0, .012, 'plate', .010, .003, caps=(1, 1)); t = .010
	for x, y, a, b in ((0, h / 2 - t / 2 - .002, w - .006, t), (0, -h / 2 + t / 2 + .002, w - .006, t), (w / 2 - t / 2 - .002, 0, t, h - .024), (-w / 2 + t / 2 + .002, 0, t, h - .024)): slab (M ('locker', part), Fr (f (x, y, .0118), f.x, f.y, f.z), a, b, 0, .0042, 'plate', .002, .0012)
	for x, y in latches or [(sx_ * (w / 2 - .036), h / 2 - .034) for sx_ in (1, -1)]: latch (M, part, Fr (f (x, y, .012), f.x, f.y, f.z))
	x, y = pull; slab (M ('dark', part), Fr (f (x, y, .0119), f.x, f.y, f.z), .108, .030, 0, .0014, 'plate', .012, .0006); slab (M ('dark', part), Fr (f (x, y + .004, .013), f.x, f.y, f.z), .092, .011, 0, .007, 'plate', .005, .002)
	for x, y, a, b in patches: loops (M, part, Fr (f (x, y, .012), f.x, f.y, f.z), a, b)
def pouch (M, part, o, x, y, z, w, h, c):
	"""a drink pouch lying at o (x across, y towards its straw, z up): foil, a label, a clamp and its straw"""
	Pad (Fr (o, x, y, z), w, h, .026, m=4.5, e=2.2).make (M ('pouch', part), None, 13, 13); slab (M (c, part), Fr (o + z * .0255, x, y, z), w * .55, h * .34, 0, .0012, 'plate', .004, .0004); box_ = Fr (o + y * (h / 2) + z * .004, x, y, z); slab (M ('dark', part), box_, w * .72, .014, -.003, .005, 'plate', .003, .001)
	tube (M ('clear' if False else 'white', part), smooth ([o + y * (h / 2) + z * .005, o + y * (h / 2 + .030) + z * .007, o + y * (h / 2 + .055) + z * .022], 5), .0032, 'plate', 10); slab (M ('orange', part), Fr (o + y * (h / 2 + .026) + z * .007, x, y, z), .014, .010, -.005, .006, 'plate', .002, .001)
def rail (M, a, b, n, part='Body'):
	"""a grab rail as in a space station: a flat blue bar on two posts"""
	a, b, n = np.array (a, float), np.array (b, float), np.array (n, float); d = unit (b - a); L = np.linalg.norm (b - a); f = Fr ((a + b) / 2 + n * .040, d, np.cross (n, d), n); slab (M ('rail', part), f, L, .032, -.007, .007, 'plate', .014, .005, caps=(1, 1))
	for p in (a + d * .035, b - d * .035): g = Fr (p, d, np.cross (n, d), n); slab (M ('alu', part), g, .050, .040, 0, .006, 'plate', .008, .002); slab (M ('alu', part), g, .022, .018, .004, .036, 'plate', .006, .002); screw (M ('dark', part), p + d * .017 + n * .006, n, .004); screw (M ('dark', part), p - d * .017 + n * .006, n, .004)
def belt (M, o, x, n, y, w):
	"""a lap belt lying over a seat: two webs from its rear edge, the buckle in the middle"""
	for s in (1, -1): a, b = o + x * (s * w / 2), o + x * (s * .028) + y * .10; d = unit (b - a); q = np.cross (n, d); solid (M ('webbing'), [[p + q * e * .022 + n * t for e, t in ((-1, .002), (1, .002), (1, .005), (-1, .005))] for p in (a, b)], 'plate')
	f = Fr (o + y * .10 + n * .004, x, y, n); slab (M ('alu'), f, .066, .048, 0, .011, 'plate', .008, .003); slab (M ('dark'), Fr (f (0, -.004, .0105), f.x, f.y, f.z), .044, .024, 0, .002, 'plate', .004, .001)
def sleeper (M, part, o, w, l, s, straps=False):
	"""a sleeping bag lying at o, its head ahead: a quilted sack, a zip down its open side, a collar, arm slits; straps that hold the sleeper"""
	Pad (Fr (o, X, Z, Y), w, l, .052, sew=(-.38, -.19, 0, .19, .38), depth=.006, m=4.5, e=3, round=.30).make (M ('bag', part), None, 25, 49); z = o + Y * .0535
	slab (M ('dark', part), Fr (z + (-s * w * .30, -.004, .04), Z, X, Y), l * .80, .014, 0, .004, 'plate', .003, .001); slab (M ('alu', part), Fr (z + (-s * w * .30, 0, .04 + l * .36), Z, X, Y), .030, .012, 0, .004, 'plate', .003, .001)
	Pad (Fr (o + (0, .010, l / 2 - .045), X, Z, Y), w - .09, .085, .058, m=3.0, e=2.4, round=.48).make (M ('webbing', part), None, 13, 9)
	for e in (1, -1): slab (M ('webbing', part), Fr (z + (e * w * .17, -.003, l * .27), X, Z, Y), .10, .014, 0, .003, 'plate', .004, .001)
	if straps:
		for a in (-.22, .14): box (M ('strap', part), o + (-w / 2 - .004, .044, a * l - .022), o + (w / 2 + .004, .0585, a * l + .022), .005, .0015); slab (M ('alu', part), Fr (o + (s * -.06, .0585, a * l), X, Z, Y), .052, .056, 0, .006, 'plate', .006, .002)
def pack (g, o, w, h, d, m=5): Pad (Fr (o, X, Z, Y), w, d, h, m=m, e=2.4).make (g, None, 9, 9)          # a soft bag standing at o
def cushion (g, piping, o, x, y, z, w, l, h, sew=(), hollow=0.0): Pad (Fr (o, x, y, z), w, l, h, sew=sew, depth=.010, hollow=hollow).make (g, piping, 15, 21)
def module_in (M):
	MOVES.clear (); LAMPS.clear ()
	wa, fl, al, dk, st, wo, tp, wet = M ('wall'), M ('grip'), M ('alu'), M ('dark'), M ('grey'), M ('locker'), M ('top'), M ('wet'); sg, sd, li = M ('seat'), M ('webbing'), M ('linen'); zb = 1.930          # (zb: where the living end begins)
	# ---- the shell: walls, ceiling, floor; panels with open joints before a dark backing
	W = [(IX, IB), (IX, IT - IC), (IX - IC, IT), (-IX + IC, IT), (-IX, IT - IC), (-IX, IB)]; m = {}
	for g, i in ((dk, 0), (dk, 1), (dk, 2), (dk, 3), (dk, 4)):
		a, b = W[i], W[i + 1]; o = .008; q = [A3 (*a, ZA), A3 (*b, ZA), A3 (*b, ZF), A3 (*a, ZF)]; n = np.cross (q[1] - q[0], q[2] - q[0]); to = A3 (0, .3, 1.4) - sum (q) / 4; S.emit (g, m, q if n @ to < 0 else q[::-1], 'plate')
	S.emit (dk, {}, [A3 (-IX, IB, ZA), A3 (IX, IB, ZA), A3 (IX, IB, ZF), A3 (-IX, IB, ZF)][::1], 'plate')
	f = dk.f[-1]; P = [np.array (dk.v[i]) for i in f[0]]; dk.f[-1] = (f[0], *f[1:]) if np.cross (P[1] - P[0], P[2] - P[0])[1] < 0 else (f[0][::-1], *f[1:])
	S.emit (dk, {}, [A3 (*p, ZA - .001) for p in W][::-1], 'plate'); wall_open (wa, ZF, -1, IX, IB, IT, IC, DOOR); zs = [ZA + .006, .625, 1.28, zb]
	for a, b in zip (zs, zs[1:]):
		zc, L = (a + b) / 2, b - a - .008
		for s in (1, -1): slab (wa, Fr (A3 (s * IX, .725, zc), Z, Y, -X * s), L, .53, 0, .010, 'plate', .012, .004, 3, 4); slab (wa, Fr (A3 (s * (IX - IC / 2), IT - IC / 2, zc), Z, unit (A3 (-s, 1, 0)), unit (A3 (-s, -1, 0))), L, IC * 1.30, 0, .010, 'plate', .008, .003, 3, 4)
		slab (wa, Fr (A3 (0, IT, zc), X, Z, -Y), 2 * (IX - IC) - .02, L, 0, .010, 'plate', .012, .004, 3, 4)
	slab (wa, Fr (A3 (0, IT, (zb + ZF) / 2), X, Z, -Y), 2 * (IX - IC) - .02, ZF - zb - .01, 0, .010, 'plate', .012, .004, 3, 4)
	for z0, z1 in ((ZA + .004, .66), (.666, 1.31), (1.316, zb), (zb + .006, ZF - .004)): slab (fl, Fr (A3 (0, IB, (z0 + z1) / 2), X, Z, Y), .90 if z1 <= zb else .72, z1 - z0, 0, .010, 'plate', .01, .003, 2, 3); bolts (al, [A3 (s * (.41 if z1 <= zb else .33), IB + .010, z) for s in (1, -1) for z in (z0 + .04, z1 - .04)], Y, .006)
	for s in (1, -1):          # tracks for anything that is bolted down, and loops for the feet
		x = s * .245; slab (al, Fr (A3 (x, IB + .010, (ZA + ZF) / 2), Z, X, Y), ZF - ZA - .10, .034, 0, .003, 'plate', .002, .001); slab (dk, Fr (A3 (x, IB + .0131, (ZA + ZF) / 2), Z, X, Y), ZF - ZA - .12, .010, 0, .0004, 'plate', .001, .0002); [turned (dk, Fr (A3 (x, IB + .0131, .05 + k * .05), X, Z, Y), [(.0095, 0), (0, .0006)], 'plate', 12) for k in range (54)]
	for z in (.42, .98, 1.72, 2.42):
		for s in (1, -1): a = A3 (s * .110, IB + .012, z); tube (M ('velcro'), smooth ([a + (-.070, 0, 0), a + (-.062, .040, 0), a + (0, .058, 0), a + (.062, .040, 0), a + (.070, 0, 0)], 6), .011, 'plate', 10); [slab (al, Fr (a + (e * .070, -.001, 0), X, Z, Y), .034, .044, 0, .004, 'plate', .006, .001) for e in (1, -1)]
	rim (dk, DOOR, [(.012, ZF + .062), (.012, ZF - .014)]); rim (dk, DOOR, [(.012, ZF - .014), (.045, ZF - .014), (.050, ZF - .010), (.052, ZF)], False)
	# the ceiling's lamps between two rails, vents in the bevels
	for s in (1, -1): box (al, (s * .285, IT - .030, ZA + .05), (s * .315, IT - .009, zb - .02), .004, .002); [rail (M, A3 (s * .30, IT - .030, z), A3 (s * .30, IT - .030, z + .38), -Y) for z in (.14, .80, 1.46)]
	for z in EMER:          # the emergency lamps, red
		f = Fr (A3 (0, IT - .010, z), X, Z, -Y); slab (dk, f, .20, .075, 0, .014, 'plate', .015, .004); lamp (M, f (0, 0, .0146), -Y, .165, .045, 'Emer', mat='emer'); lamp (M, f (0, 0, .0143), -Y, .165, .045, 'Off', mat='redglass')
	for z in (.27, .92, 1.57, 2.36):
		f = Fr (A3 (0, IT - .010, z), X, Z, -Y); slab (al, f, .46, .20, 0, .012, 'plate', .03, .004); lamp (M, f (0, 0, .0125), -Y, .40, .14, 'Day', mat='lamp'); lamp (M, f (0, 0, .0122), -Y, .40, .14, 'Off', mat='glass')
	for s in (1, -1):
		for z in (.30, .95, 1.60):
			f = Fr (A3 (s * (IX - IC / 2 - .007), IT - IC / 2 - .007, z), Z, unit (A3 (-s, 1, 0)), unit (A3 (-s, -1, 0))); slab (dk, f, .30, .062, 0, .004, 'plate', .01, .002); [slab (al, Fr (f (-.12 + .03 * i, 0, .003), unit (f.x + .7 * f.z), f.y, unit (f.z - .7 * f.x)), .012, .050, 0, .002, 'plate', .002, .001, 1, 1) for i in range (9)]
	# ---- the rear wall: table's hinge, handrail, vent, intercom
	slab (wa, Fr (A3 (0, .32, ZA), X, Y, Z), 2 * IX - .02, 1.40, 0, .010, 'plate', .02, .004, 3, 4); zr = ZA + .010; rail (M, A3 (-.34, .985, zr), A3 (.34, .985, zr), Z)
	for s in (1, -1): f = Fr (A3 (s * .60, .86, zr), X, Y, Z); slab (st, f, .26, .22, 0, .014, 'plate', .02, .005); slab (dk, Fr (f (0, .025, .0135), X, Y, Z), .20, .12, 0, .002, 'plate', .01, .001); [slab (st, Fr (f (0, -.015 + .02 * i, .014), X, unit (Y + .6 * Z), unit (Z - .6 * Y)), .19, .011, 0, .003, 'plate', .002, .001, 1, 1) for i in range (5)]; bolts (al, [f (a, b, .014) for a in (-.115, .115) for b in (-.095, .095)], Z, .0055)
	# ---- the living end, both sides: benches with lockers, back cushions, reading lamps, nets
	zc, L = (ZA + zb) / 2 + .005, zb - ZA - .02; x1 = IX - .012
	for s in (1, -1):
		xi = s * (IX - .46); xf = xi + s * .03; n = 'R' if s > 0 else 'L'; y0, y1, yc = IB + .012, SEAT - .115, -.262          # (above yc the second half of a bench is put away)
		box (wa, (xf, yc, ZA + .012), (xf + s * .012, y1, zb - .004), .004, .002); hollow (wa, (xf + s * .002, y0, ZA + .012), (s * x1, yc, zb - .004), .010, '-x' if s > 0 else '+x'); box (dk, (xi + s * .055, IB, ZA + .012), (s * x1, IB + .06, zb - .008), .004, .002); box (al, (xi, SEAT - .118, ZA + .012), (s * x1, SEAT - .088, zb - .004), .008, .005)
		for i in range (4): z = ZA + .02 + i * (L / 3); box (wa, (xf, y0, z - .008), (s * x1, yc, z + .012), .004, .002)
		for i in range (3):          # the lockers: a flap that folds down, bags in them
			z0 = ZA + .03 + i * (L / 3); zm = z0 + L / 6 - .01; w = L / 3 - .022; q = move ('Bench%s%d' % (n, i + 1), 'Open the locker', 'Close the locker', 1, (xi + s * .028, -.4225, zm), (0, 0, s), 84, .7)
			f = Fr (A3 (xi + s * .030, -.285, zm), Z, Y, -X * s); front (M, q, f, w, .275, (0, .098), ((-.10, -.045, .055, .055), (.10, -.045, .055, .055), (0, -.045, .080, .030))); label (M, 'stow%d' % (i + 1), f (.13 * (1 if s > 0 else -1), .098, .0128), f.z, .026, part=q)
			c = (('bag', 'olive', 'orange'), ('blue', 'bag', 'case'), ('webbing', 'white', 'casedark'))[(i + (s < 0)) % 3]
			for k in range (3): pack (M (c[k]), A3 (xf + s * .17, y0 + .012, zm + (k - 1) * w * .31), .26, .150 - .02 * ((k + i) % 2), w * .29); box (M ('strap'), (xf + s * .028, y0 + .075, zm + (k - 1) * w * .31 - .012), (xf + s * .034, y0 + .110, zm + (k - 1) * w * .31 + .012), .003, .001)
			cushion (sg, sd, A3 (s * (IX - .235), SEAT - .088, z0 + L / 6 - .012), X, Z, Y, .432, L / 3 - .008, .092, sew=(-.10, .10), hollow=.008); cushion (sg, sd, A3 (s * (IX - .012), .235, z0 + L / 6 - .012), Z, Y, -X * s, L / 3 - .008, .36, .062, sew=(-.06, .06)); belt (M, A3 (s * (IX - .070), SEAT + .004, z0 + L / 6 - .012), Z, Y, -X * s, .40)
		for z in (.62, 1.28):          # a reading lamp on a short neck
			o = A3 (s * (IX - IC / 2 - .007), IT - IC / 2 - .007, z); f = Fr (o, Z, unit (A3 (-s, 1, 0)), unit (A3 (-s, -1, 0))); turned (dk, f, [(.026, 0), (.026, .008), (.018, .012)], 'plate', 20); p = smooth ([f (0, 0, .010), f (0, .004, .022), f (0, .010, .034)], 6); tube (dk, p, .0055, 'plate', 10); q = unit (A3 (-s * .55, -1, 0)); h = Fr (p[-1] - q * .004, Z, np.cross (q, Z), q); turned (al, h, [(.012, -.012), (.024, .006), (.027, .034), (.024, .036), (.022, .028)], 'plate', 24); lamp (M, h (0, 0, .029), q, .030, .030, 'Read%s%d' % ('R' if s > 0 else 'L', 1 if z < 1 else 2), up=Z, mat='lamp'); LAMPS.append (tuple (h (0, 0, .03)) + tuple (q))
	# ---- night and day: the upper beds, folded against the wall by day (as modelled: night); the benches' second half; the table
	hy = .485
	for s, n in ((1, 'R'), (-1, 'L')):
		p = 'Bunk' + n; xh, xo = s * (IX - .014), s * (IX - .014 - BEDW); al_, ba = M ('alu', p), M ('dark', p); z0, z1 = ZA + .045, zb - .020
		box (al_, (xh, hy - .002, z0), (xo, hy + .036, z0 + .034), .008, .004); box (al_, (xh, hy - .002, z1 - .034), (xo, hy + .036, z1), .008, .004); box (al_, (xo, hy - .002, z0), (xo + s * .036, hy + .036, z1), .008, .004); box (al_, (xh, hy - .002, z0), (xh - s * .036, hy + .036, z1), .008, .004); box (ba, (xh - s * .03, hy + .006, z0 + .03), (xo + s * .03, hy + .030, z1 - .03), .004, .002)
		for i in range (3): l = (z1 - z0 - .08) / 3; cushion (M ('seat', p), M ('webbing', p), A3 ((xh + xo) / 2, hy + .006, z0 + .04 + l * (i + .5)), X, Z, -Y, BEDW - .08, l - .010, .040, sew=(-.09, .09))          # (its underside: the bench's upper back by day)
		cushion (M ('linen', p), None, A3 ((xh + xo) / 2, hy + .030, (z0 + z1) / 2), X, Z, Y, BEDW - .06, z1 - z0 - .06, .060); Pad (Fr (A3 ((xh + xo) / 2, hy + .078, z1 - .22), X, Z, Y), BEDW - .16, .30, .034, m=2.6, e=2.2).make (M ('linen', p), None, 13, 13)
		sleeper (M, p, A3 ((xh + xo) / 2, hy + .086, (z0 + z1) / 2 - .16), BEDW - .10, z1 - z0 - .44, s)
		for z in (z0 + .30, z1 - .75):
			c, hw = (xh + xo) / 2, BEDW / 2 - .012; P = smooth ([A3 (c + e * hw, hy + h, z) for e, h in ((-1, .034), (-.97, .080), (-.88, .116), (-.70, .137), (-.35, .1415), (0, .1425), (.35, .1415), (.70, .137), (.88, .116), (.97, .080), (1, .034))], 4); R = []
			for i in range (len (P)): d = unit (P[min (len (P) - 1, i + 1)] - P[max (0, i - 1)]); up = np.cross (Z, d); R.append ([P[i] + Z * q + up * t for q, t in ((-.022, 0), (.022, 0), (.022, .0022), (-.022, .0022))])
			solid (M ('strap', p), R, 'plate')          # (what holds it all while the bed stands up)
		label (M, 'bunk', (s * (IX - .014 - BEDW - .0006), hy + .017, .95), (-s, 0, 0), .024, part=p); box (M ('dark', p), (xo - s * .0005, hy + .006, 1.22), (xo - s * .004, hy + .028, 1.36), .008, .001)
		for z in (z0 + .017, z1 - .017): turned (dk, Fr (A3 (xh, hy + .017, z - .024 * (1 if z < 1 else -1) - .02), X, Y, Z), [(.016, 0), (.016, .040)], 'plate', 16, (1, 1))
		q = 'Straps' + n          # (up by day)
		for z in (z0 + .12, z1 - .12): a, b = A3 (xo + s * .018, hy + .036, z), A3 (s * (IX - .055), IT - .055, z); d = unit (b - a); solid (M ('strap', q), [[r + Z * e * .019 + np.cross (d, Z) * t for e, t in ((-1, -.001), (1, -.001), (1, .001), (-1, .001))] for r in (a, b)], 'plate'); box (M ('alu', q), a - (.012, .006, .026), a + (.012, .014, .026), .004, .002)
		q = 'Ext' + n; xe = s * (IX - .46 - .004); w = BEDW - .46 + .06          # a bench's second half: night, level with it
		box (M ('alu', q), (xe, SEAT - .100, z0), (xe - s * w, SEAT - .078, z1), .008, .004); [cushion (M ('seat', q), M ('webbing', q), A3 (xe - s * w / 2, SEAT - .078, z0 + (z1 - z0) / 3 * (i + .5)), X, Z, Y, w - .012, (z1 - z0) / 3 - .010, .080) for i in range (3)]
		Pad (Fr (A3 (s * (IX - .27), SEAT + .002, zb - .22), X, Z, Y), .42, .30, .055, m=2.6, e=2.2).make (M ('linen', 'Bedding' + n), None, 13, 13); sleeper (M, 'Bedding' + n, A3 (s * (IX - .275), SEAT + .008, .74), .50, 1.42, s, True)
	ty, za, zm, ze, tw = .205, zr + .030, .690, 1.340, .258          # the table, modelled up: two leaves, the front one folds under the rear, both then hang down the wall
	for p, a, b in (('TableA', za, zm - .002), ('TableB', zm + .002, ze)):
		slab (M ('top', p), Fr (A3 (0, ty, (a + b) / 2), X, Z, Y), 2 * tw, b - a, -.012, .010, 'plate', .035 if p == 'TableB' else .012, .004, 3, 6, low=True, caps=(1, 1)); box (M ('dark', p), (-tw + .02, ty - .022, a + .02), (tw - .02, ty - .011, b - .02), .01, .003)
		for s in (1, -1): box (M ('alu', p), (s * (tw - .004), ty - .010, a + .02), (s * (tw + .008), ty + .013, b - .05), .004, .002)
	for s in (1, -1):
		loops (M, 'TableA', Fr (A3 (s * .13, ty + .010, (za + zm) / 2), X, Z, Y), .05, .50); loops (M, 'TableB', Fr (A3 (s * .13, ty + .010, (zm + ze) / 2), X, Z, Y), .05, .48)
	for q, z in (('TableA', za + .11), ('TableA', zm - .11), ('TableB', zm + .11), ('TableB', ze - .11)): tube (M ('webbing', q), [A3 (-tw + .004, ty + .013, z), A3 (tw - .004, ty + .013, z)], .0035, 'plate', 8); [turned (M ('alu', q), Fr (A3 (e * (tw - .012), ty + .010, z), X, Z, Y), [(.010, 0), (.010, .005), (.006, .007)], 'plate', 16) for e in (1, -1)]
	p = 'Leg'; tube (M ('alu', p), [A3 (0, IB + .026, 1.02), A3 (0, ty - .022, 1.02)], .023, 'plate', 20); tube (M ('dark', p), [A3 (0, IB + .20, 1.02), A3 (0, IB + .235, 1.02)], .030, 'plate', 20); turned (M ('dark', p), Fr (A3 (0, IB + .010, 1.02), X, Z, Y), [(.085, 0), (.085, .008), (.060, .016), (.026, .020)], 'plate', 32); slab (M ('alu', p), Fr (A3 (0, ty - .022, 1.02), X, Z, -Y), .16, .10, 0, .012, 'plate', .02, .004)
	box (al, (-tw, ty - .040, zr), (tw, ty - .012, za - .006), .006, .003); turned (al, Fr (A3 (-tw + .02, ty - .004, za - .014), Z, Y, X), [(.009, 0), (.009, 2 * tw - .04)], 'plate', 14, (1, 1))
	# cups and a book, on the table by day
	for x, z, c, q in ((.17, .52, 'blue', 'CupA'), (-.16, .98, 'orange', 'CupB')): pouch (M, q, A3 (x, ty + .012, z), Z, X * (1 if x > 0 else -1) * -1, Y, .105, .150, c)
	box (M ('velcro', 'Book'), (-.19, ty + .010, .30), (-.06, ty + .028, .48), .004, .002)
	box (M ('linen', 'Book'), (-.186, ty + .0125, .303), (-.057, ty + .0255, .477), .002, .001); [tube (M ('alu', 'Book'), [A3 (-.186 + .012 * math.cos (a) , ty + .019 + .014 * math.sin (a), z) for a in np.arange (20) * math.pi / 10], .0018, 'plate', 6, closed=True) for z in (.335, .39, .445)]
	# ---- the front end, to port: the closed washroom
	xw = -.372; za_, zf_, yb, yt = 2.0775, 2.7125, -.4600, 1.0100; xi_ = xw - .034          # (the doorway)
	box (wet, (-IX + .004, IB + .004, zb), (xw, IT - .004, zb + .034), .006, .003)
	for lo, hi in (((xi_, IB + .004, zb + .02), (xw, IT - .004, za_)), ((xi_, IB + .004, zf_), (xw, IT - .004, ZF - .003)), ((xi_, yt, za_ - .01), (xw, IT - .004, zf_ + .01)), ((xi_, IB + .004, za_ - .01), (xw, yb, zf_ + .01))): box (wet, lo, hi, .004, .002)
	for lo, hi in (((xw - .012, yb, za_ - .002), (xw + .003, yt, za_ + .006)), ((xw - .012, yb, zf_ - .006), (xw + .003, yt, zf_ + .002)), ((xw - .012, yt - .006, za_), (xw + .003, yt + .002, zf_)), ((xw - .012, yb - .002, za_), (xw + .003, yb + .006, zf_))): box (dk, lo, hi, .003, .001)
	# its door: two leaves that fold out against each other, the front one on the jamb
	zd = 2.395; wa_ = move ('WcA', 'Open the washroom', 'Close the washroom', 1, (xw + .018, 0, zf_ - .006), (0, 1, 0), -81, 1.2); wb_ = move ('WcB', '', '', 1, (xw - .002, 0, zd), (0, 1, 0), 162, 1.2, 'WcA')
	for q, z, hx in ((wa_, zd + .154, -.004), (wb_, zd - .154, -.006)):
		d = Fr (A3 (xw, .275, z), Z, Y, X); slab (M ('wet', q), d, .303, 1.445, 0, .016, 'plate', .012, .004, caps=(1, 1))
		for y, h in ((-.40, .46), (.12, .50)): slab (M ('wall', q), Fr (d (.02 if q == wb_ else 0, y, .015), d.x, d.y, d.z), .19, h, 0, .004, 'plate', .03, .003, 2, 6)
	d = Fr (A3 (xw, .275, zd), Z, Y, X)
	slab (M ('dark', wb_), Fr (d (-.265, -.06, .016), d.x, d.y, d.z), .060, .17, 0, .004, 'plate', .02, .002); bar (M ('alu', wb_), d (-.265, -.125, .018), d (-.265, .005, .018), .024, .008, X); screen (M, 'vacant', d (-.245, .085, .0165), X, .066, .032, wb_); label (M, 'wc', d (-.155, .60, .0165), X, .050, part=wb_)
	for y in (-.55, .55): turned (M ('alu', wa_), Fr (d (.306, y - .05, .010), X, Z, Y), [(.010, 0), (.010, .10)], 'plate', 14, (1, 1)); turned (M ('alu', wb_), Fr (d (0, y - .05, -.002), X, Z, Y), [(.006, 0), (.006, .10)], 'plate', 12, (1, 1))
	# the washroom itself: lining, seat with its hose, basin under a mirror, rails, a lamp
	zi, zo = zb + .036, ZF - .004; xo_ = -IX + .004; xm = (xi_ + xo_) / 2
	slab (fl, Fr (A3 (xm, IB, (zi + zo) / 2), X, Z, Y), xi_ - xo_ - .01, zo - zi - .01, 0, .012, 'plate', .01, .003, 2, 3); slab (wa, Fr (A3 (xo_, .27, (zi + zo) / 2), Z, Y, X), zo - zi - .008, 1.48, 0, .010, 'plate', .012, .004, 3, 4); slab (wa, Fr (A3 (-(IX - IC / 2), IT - IC / 2, (zi + zo) / 2), Z, unit (A3 (1, 1, 0)), unit (A3 (1, -1, 0))), zo - zi - .008, IC * 1.30, 0, .010, 'plate', .008, .003, 3, 4)
	box (wa, (xo_ + .006, IB + .004, zo - .012), (xi_, IT - .01, zo), .004, .002)
	c = A3 (xm - .005, IB + .012, zi + .215); box (M ('white'), c + (-.20, 0, -.205), c + (.20, .36, .19), .05, .012, 4); turned (M ('white'), Fr (c + Y * .36, X, Z, Y), [(.185, 0), (.188, .012), (.180, .030), (.135, .034), (.110, .026), (.100, .002)], 'plate', 40); turned (dk, Fr (c + Y * .360, X, Z, Y), [(.112, .002), (.030, .0015)], 'plate', 32)
	slab (M ('white'), Fr (c + (0, .56, -.200), X, Y, Z), .36, .38, 0, .024, 'plate', .16, .008, 6, 8); turned (al, Fr (c + (-.09, .398, -.170), Z, Y, X), [(.010, 0), (.010, .18)], 'plate', 14, (1, 1))          # (the lid up against the wall)
	tube (st, smooth ([c + (-.215, .12, .10), c + (-.225, .30, .13), c + (-.215, .46, .16), c + (-.205, .52, .10), c + (-.200, .60, .02)], 7), .016, 'plate', 12); turned (M ('yellow'), Fr (c + (-.200, .60, .02), X, Z, Y), [(.016, 0), (.020, .010), (.036, .060), (.033, .060), (.016, .012)], 'plate', 24)
	w = A3 (xo_ + .012, .62, zi + .16); box (st, w + (0, -.07, -.07), w + (.012, .07, .07), .015, .003); turned (al, Fr (w + (.012, 0, 0), Z, Y, X), [(.010, 0), (.010, .11)], 'plate', 12); turned (M ('top'), Fr (w + (.014, 0, 0), Z, Y, X), [(.018, 0), (.052, 0), (.054, .004), (.054, .090), (.052, .094), (.018, .094)], 'plate', 32)
	b_ = A3 (xm - .01, .235, zo - .012); box (wo, b_ + (-.200, -.20, -.235), b_ + (.200, -.010, 0), .014, .005); box (st, b_ + (-.205, -.012, -.240), b_ + (.205, .004, 0), .02, .005)
	e = b_ + (0, .004, -.125); ring_ = [(.150, 0), (.150, .010), (.140, .014), (.130, .014)]; turned (al, Fr (e, X, Z, Y), ring_, 'plate', 44); turned (dk, Fr (e, X, Z, Y), [(.132, .001), (.030, -.0), (0, 0)], 'plate', 40); [turned (al, Fr (e + (.07 * math.cos (a), .001, .07 * math.sin (a)), X, Z, Y), [(.006, 0), (0, .001)], 'plate', 10) for a in np.arange (8) * math.pi / 4]
	turned (M ('clear'), Fr (e + Y * .012, X, Z, Y), [(.134 * math.cos (a), .150 * math.sin (a)) for a in np.arange (13) * math.pi / 24][:12] + [(.012, .1495)], 'plate', 44)          # (hands go in through two cuffs: the water stays inside)
	for s_ in (1, -1): d_ = unit (A3 (s_ * .45, .42, -1)); g_ = Fr (e + (s_ * .058, .072, -.108), unit (np.cross (Y, d_)), np.cross (d_, unit (np.cross (Y, d_))), d_); turned (M ('webbing'), g_, [(.050, -.006), (.050, .010), (.044, .012), (.030, .006), (.018, .002)], 'plate', 28)
	turned (al, Fr (e + Y * .158, X, Z, Y), [(.020, 0), (.020, .010), (.010, .014), (.010, .030)], 'plate', 18); tube (st, smooth ([e + (0, .186, 0), e + (0, .205, .02), e + (.02, .20, .09), e + (.03, .19, .120)], 6), .009, 'plate', 12)
	box (M ('bag'), b_ + (-.20, .05, -.035), b_ + (-.175, .20, 0), .006, .003); [loops (M, 'Body', Fr (A3 (xo_ + .010, y, zi + .67), Z, Y, X), .10, .030) for y in (.42, .50)]
	rail (M, A3 (xo_ + .010, .52, zi + .22), A3 (xo_ + .010, .52, zi + .54), X)
	for s_ in (1, -1): tube (M ('rail'), smooth ([c + (s_ * .175, .400, -.17), c + (s_ * .175, .470, -.12), c + (s_ * .165, .475, .02), c + (s_ * .150, .465, .06)], 5), .011, 'plate', 12)          # (over the thighs: they hold one down)
	tube (M ('rail'), [c + (-.17, .045, .265), c + (.17, .045, .265)], .012, 'plate', 12); [box (al, c + (e_ * .17 - .012, -.004, .250), c + (e_ * .17 + .012, .058, .280), .004, .002) for e_ in (1, -1)]
	slab (al, Fr (b_ + (0, .43, .001), X, Y, -Z), .36, .46, 0, .010, 'plate', .03, .003); slab (M ('mirror'), Fr (b_ + (0, .43, -.0085), X, Y, -Z), .335, .435, 0, .002, 'plate', .022, .001)
	box (M ('bag'), (xo_ + .022, -.08, zi + .60), (xo_ + .036, .30, zi + .74), .01, .005); turned (al, Fr (A3 (xo_ + .010, .30, zi + .67), Z, Y, X), [(.012, 0), (.006, .010), (.006, .030), (.012, .034)], 'plate', 16)          # (a towel on its hook)
	f = Fr (A3 (xm, IT - .004, (zi + zo) / 2), X, Z, -Y); slab (al, f, .26, .16, 0, .012, 'plate', .03, .004); lamp (M, f (0, 0, .0125), -Y, .21, .11, 'Day', mat='lamp'); lamp (M, f (0, 0, .0122), -Y, .21, .11, 'Off', mat='glass')
	# its rear side, over the bench's end: the module's panel with the DAY/NIGHT switch, extinguisher
	f = Fr (A3 (PX, .760, zb), X, Y, -Z); slab (st, f, .44, .43, 0, .016, 'plate', .02, .006); bolts (al, [f (a, b, .016) for a in (-.20, .20) for b in (-.195, .195)], -Z, .006); slab (dk, Fr (f (0, .075, .015), X, Y, -Z), .34, .225, 0, .006, 'plate', .012, .003); screen (M, 'panel', f (0, .075, .021), -Z, .310, .194, 'Panel')
	for k, a in zip (('mode', 'lights', 'emer'), KEYS): slab (dk, Fr (f (a, -.120, .015), X, Y, -Z), .128, .072, 0, .008, 'plate', .012, .003); slab (dk, Fr (f (a, -.120, .022), X, Y, -Z), .114, .058, 0, .005, 'plate', .008, .002); screen (M, k, f (a, -.120, .027), -Z, .104, .052, 'Panel')
	# ---- to starboard: the galley
	xg = .372; zw = 2.395          # (aft of zw: the warmer over a drawer's height, a niche in the carcass)
	box (wo, (xg + .026, IB + .07, zw), (IX - .004, .205, ZF - .003), .006, .003); box (wo, (xg + .026, IB + .07, zb + .004), (IX - .004, -.405, zw + .006), .006, .003); box (wo, (xg + .026, .030, zb + .004), (IX - .004, .205, zw + .006), .006, .003); box (wo, (xg + .026, IB + .08, zb + .004), (IX - .004, .20, zb + .018), .003, .001); hollow (M ('dark'), (xg + .027, -.408, zb + .017), (xg + .40, .032, zw + .001), .008, '-x')
	for y in (-.30, -.16): box (al, (xg + .06, y, zb + .026), (xg + .38, y + .006, zw - .008), .002, .001)          # (its racks, a meal on the upper one)
	c = A3 (xg + .19, -.154, (zb + zw) / 2); box (st, c + (-.11, 0, -.15), c + (.11, .012, .15), .02, .004); [box (M (k), c + (x0_, .010, z0_), c + (x1_, .034, z1_), .015, .006) for k, x0_, z0_, x1_, z1_ in (('foodpack', -.10, -.14, .0, .02), ('orange', .01, -.14, .10, -.02), ('seat', .01, -.01, .10, .14), ('red', -.10, .03, .0, .14))]; box (st, c + (-.11, -.140, -.14), c + (.11, -.100, .14), .02, .006)
	box (dk, (xg + .060, IB + .004, zb + .01), (IX - .01, IB + .075, ZF - .006), .004, .002); box (tp, (xg, .205, zb), (IX - .004, .237, ZF - .003), .012, .008)
	z0, z1, z2 = zb + .012, 2.395, ZF - .012; g = lambda y, z: Fr (A3 (xg + .026, y, z), Z, Y, -X)
	for i, (a, b, y0, y1) in enumerate (((z1 + .004, z2, -.42, -.12), (z1 + .004, z2, -.11, .035), (z1 + .004, z2, .045, .190), (z0, z1 - .004, .045, .190))):
		q = move ('Drawer%d' % (i + 1), 'Open the drawer', 'Close the drawer', 0, (0, 0, 0), (-1, 0, 0), .32, .6); w, h = b - a - .008, y1 - y0 - .006
		f = g ((y0 + y1) / 2, (a + b) / 2); front (M, q, f, w, h, (0, h / 2 - .034), ((-.075, -h / 2 + .045, .050, .040), (.075, -h / 2 + .045, .050, .040)))
		xa, xb, ya, yb_, zc_, wd = xg + .030, xg + .355, y0 + .012, y1 - .030, (a + b) / 2, w / 2 - .018; hollow (M ('grey', q), (xa, ya, zc_ - wd), (xb, yb_, zc_ + wd), .006, '+y'); n = 5 if h > .2 else 4
		for k in range (n):          # packs in the deep one, tins, cloths, knives and forks in the others
			z = zc_ + (k - (n - 1) / 2) * (2 * wd - .02) / n; t = (2 * wd - .02) / n * .90; o = A3 ((xa + xb) / 2, ya + .008, z)
			if i == 0: pack (M (('foodpack', 'orange', 'olive')[k % 3], q), o, .29, .20, t)
			elif i == 1: [turned (M (('red', 'white', 'yellow')[(k + j) % 3], q), Fr (o + ((j - 1) * .095, 0, 0), X, Z, Y), [(.034, 0), (.036, .003), (.036, .070), (.034, .073), (.031, .070)], 'plate', 24) for j in range (3)]
			elif i == 2: box (M (('linen', 'bag', 'seat', 'linen')[k], q), o + (-.13, 0, -t / 2), o + (.13, .075, t / 2), .02, .010)
			else: [slab (M ('alu', q), Fr (o + (0, .012, (j - 1.5) * .017), X, Z, Y), .20, .011, 0, .003, 'plate', .005, .001) for j in range (4)]; [slab (M ('alu', q), Fr (o + (-.085, .012, (j - 1.5) * .017), X, Z, Y), .045, .015, 0, .004, 'plate', .007, .0012) for j in range (4)]; box (M ('dark', q), o + (-.12, .004, t / 2 + .001), o + (.12, .040, t / 2 + .004), .001, .0005)
	f = g (-.190, (z0 + z1) / 2); q = move ('Warmer', 'Open the food warmer', 'Close the food warmer', 1, (xg + .026, -.408, 0), (0, 0, 1), 86, .8); w = z1 - z0 - .010
	slab (st, Fr (f (0, .165, 0), f.x, f.y, f.z), w, .108, 0, .018, 'plate', .012, .004); d = Fr (f (0, -.058, 0), f.x, f.y, f.z); slab (M ('grey', q), d, w, .324, 0, .018, 'plate', .012, .004, caps=(1, 1)); slab (M ('glass', q), Fr (d (0, .010, .0175), d.x, d.y, d.z), .32, .205, 0, .003, 'plate', .02, .0015); slab (M ('dark', q), Fr (d (0, 0, -.004), d.x, d.y, d.z), w - .05, .28, 0, .005, 'plate', .02, .001, caps=(1, 1))
	screen (M, 'warmer', f (.10, .165, .018), -X, .10, .05, 'Panel'); bar (M ('alu', q), d (-.15, .138, .018), d (.15, .138, .018), .030, .009, -X); [turned (dk, Fr (f (-.15 + .05 * i, .167, .018), f.x, f.y, f.z), [(.016, 0), (.015, .014), (.012, .016)], 'plate', 20) for i in range (3)]; label (M, 'warm', d (0, -.125, .018), -X, .022, part=q)
	# over the work top: water, hot or cold, into a pouch pushed on the needle; without weight nothing is poured
	b = Fr (A3 (IX - .012, .435, (zb + ZF) / 2), Z, Y, -X); slab (wa, b, ZF - zb - .012, .39, 0, .010, 'plate', .01, .003)
	c = A3 (IX - .022, .425, 2.565); f = Fr (c, Z, Y, -X); slab (st, f, .36, .33, 0, .120, 'plate', .018, .008, 3, 6); slab (dk, Fr (f (.055, -.045, .1195), f.x, f.y, f.z), .20, .190, 0, .0016, 'plate', .012, .0006); hollow (dk, f (-.043, -.138, .118), f (.153, .048, .175), .006, '-x'); latch_ = [latch (M, 'Body', Fr (f (a, d_, .120), f.x, f.y, f.z), .009) for a in (-.160, .160) for d_ in (-.145, .145)]
	n = f (.055, .042, .148); turned (al, Fr (n, X, Z, -Y), [(.022, 0), (.022, .012), (.013, .018), (.013, .030), (.0045, .034), (.0032, .062)], 'plate', 20); slab (M ('red'), Fr (f (.055, .100, .120), f.x, f.y, f.z), .070, .010, 0, .001, 'plate', .002, .0004)
	for k, y in (('red', .050), ('blue', -.005)): g_ = Fr (f (-.110, y, .120), f.x, f.y, f.z); slab (dk, g_, .058, .042, 0, .004, 'plate', .008, .0015); slab (M (k), Fr (g_ (0, 0, .0035), f.x, f.y, f.z), .046, .030, 0, .005, 'plate', .006, .0018)
	turned (dk, Fr (f (-.110, -.075, .120), f.x, f.y, f.z), [(.026, 0), (.026, .004), (.018, .006), (.016, .022), (.013, .024)], 'plate', 28); slab (M ('white'), Fr (f (-.110, -.066, .1438), f.x, f.y, f.z), .0035, .016, 0, .0006, 'plate', .001, .0002); screen (M, 'warmer', f (-.105, .110, .1206), -X, .078, .039, 'Panel'); label (M, 'water', f (.055, .125, .1206), -X, .024)
	tube (st, smooth ([f (-.180, -.120, .05), f (-.215, -.122, .05), f (-.235, -.100, .045), f (-.236, .02, .035), f (-.236, .17, .030)], 6), .010, 'plate', 12); [slab (al, Fr (f (-.236, y, 0), f.x, f.y, f.z), .040, .014, 0, .046, 'plate', .003, .001) for y in (-.05, .10)]
	WATER[:] = [tuple (n - Y * .062)]; tube (M ('water', 'Stream'), [n - Y * .061, n - Y * .172], .0035, 'plate', 12); turned (M ('water', 'Blob'), Fr (n - Y * .084, X, Z, Y), [(.024 * math.sin (k * math.pi / 14) + 1e-5, -.024 * math.cos (k * math.pi / 14)) for k in range (15)], 'plate', 28)
	# pouches ready in a holder, hook-and-loop strips and cords over the work top, a waste flap at its end
	h = A3 (.800, .238, 2.115); box (al, h + (-.075, 0, -.155), h + (.080, .010, .155), .006, .002); box (al, h + (-.080, 0, -.155), h + (-.074, .055, .155), .004, .0015); [pouch (M, 'Body', h + (.0, .082, -.115 + .076 * i), X, Y, Z * -1, .115, .145, k) for i, k in enumerate (('blue', 'orange', 'olive', 'red'))]; tube (M ('webbing'), [h + (-.077, .050, -.150), h + (-.077, .050, .150)], .004, 'plate', 8)
	loops (M, 'Body', Fr (A3 (.520, .237, 2.25), Z, X, Y), .46, .050); loops (M, 'Body', Fr (A3 (.640, .237, 2.25), Z, X, Y), .46, .050)
	for z in (2.06, 2.44): tube (M ('webbing'), [A3 (.395, .2405, z), A3 (.700, .2405, z)], .0035, 'plate', 8); [turned (al, Fr (A3 (x, .237, z), X, Z, Y), [(.010, 0), (.010, .005), (.006, .007)], 'plate', 16) for x in (.398, .698)]
	w = Fr (A3 (.560, .237, 2.680), X, Z, Y); slab (al, w, .250, .150, 0, .005, 'plate', .02, .002); slab (dk, Fr (w (0, 0, .0045), w.x, w.y, w.z), .205, .108, 0, .001, 'plate', .012, .0004); slab (st, Fr (w (0, 0, .005), w.x, w.y, w.z), .195, .098, 0, .004, 'plate', .010, .002); bar (al, w (-.05, -.020, .008), w (.05, -.020, .008), .018, .005, Y)
	rail (M, A3 (xg - .001, .178, 1.99), A3 (xg - .001, .178, 2.02), -X) if False else None
	# the lockers over it
	x0 = .575; hollow (wo, (x0 + .016, .655, zb + .004), (IX - .004, IT - IC - .012, ZF - .003), .012, '-x'); box (wo, (x0 + .018, .66, 2.357), (IX - .01, .99, 2.373), .003, .001); box (wo, (x0 + .05, .822, zb + .01), (IX - .01, .832, ZF - .01), .003, .001); box (al, (x0 + .010, .640, zb + .002), (IX - .006, .656, ZF - .003), .005, .003); lamp (M, A3 (.72, .640, 2.37), -Y, .60, .05, 'Day', up=X)
	for i, (a, b_) in enumerate (((zb + .010, 2.362), (2.368, ZF - .010))):
		q = move ('Over%d' % (i + 1), 'Open the locker', 'Close the locker', 1, (x0 + .014, 0, a + .004), (0, 1, 0), -96, .8)
		f = Fr (A3 (x0 + .016, .827, (a + b_) / 2), Z, Y, -X); front (M, q, f, b_ - a, .325, (.08, -.120), ((-.10, .02, .060, .060), (.10, .02, .060, .060), (0, .02, .090, .034)), [(e * ((b_ - a) / 2 - .036), y_) for e in (1, -1) for y_ in (.126, -.126)])
		label (M, ('galley', 'food')[i], A3 (x0 + .0005, .955, (2.19, 2.58)[i]), -X, .034, part=q)
		for y in (.668, .833):          # food in packs, plates and bowls
			for k in range (4):
				o = A3 (.735, y, a + (b_ - a) * (k + .5) / 4 + .003)
				if i or y > .8: pack (M (('foodpack', 'olive', 'orange', 'foodpack', 'red')[(k + 2 * i + (y > .8)) % 5]), o, .23, .115, (b_ - a) / 4 * .90)
				else: [pouch (M, 'Body', o + (-.055, .012 + .052 * j, 0), Z, X, Y, .085, .125, ('blue', 'orange', 'red', 'olive')[(k + j) % 4]) for j in range (2)]
		for y in (.70, .865): tube (M ('webbing'), [A3 (x0 + .040, y, a + .012), A3 (x0 + .040, y, b_ - .012)], .004, 'plate', 8)          # (elastic cords hold it all in)
	# between the reading lamps over the bench backs: outlets, a tablet on its arm, a stowage bag on the rear wall, oxygen masks' boxes
	for s in (1, -1): f = Fr (A3 (s * .60, .560, zr), X, Y, Z); slab (st, f, .22, .17, 0, .010, 'plate', .012, .003); [latch (M, 'Body', Fr (f (a, b, .010), X, Y, Z), .008) for a in (-.092, .092) for b in (-.066, .066)]; [turned (dk, Fr (f (-.045 + .045 * i, .018, .010), X, Y, Z), [(.016, 0), (.016, .006), (.012, .008), (.012, .002)], 'plate', 20) for i in range (3)]; slab (M ('blue' if s > 0 else 'orange'), Fr (f (0, -.032, .010), X, Y, Z), .11, .018, 0, .0012, 'plate', .003, .0004)
	o = A3 (0, .700, zr); [box (M ('white'), o + (-.24 + .245 * i, -.135, .004), o + (-.005 + .245 * i, .135, .120), .03, .016, 5) for i in range (2)]
	for i in range (2):
		x = -.1225 + .245 * i; box (M ('webbing'), o + (x - .070, -.139, .003), o + (x - .042, .139, .1235), .004, .0015); box (M ('webbing'), o + (x + .042, -.139, .003), o + (x + .070, .139, .1235), .004, .0015); slab (M ('pouch'), Fr (o + (x, .030, .1205), X, Y, Z), .060, .080, 0, .0012, 'plate', .003, .0004); loops (M, 'Body', Fr (o + (x, -.085, .1205), X, Y, Z), .060, .035)
	# an extinguisher by the way in, night lights along the floor
	c = A3 (xw + .058, -.20, zb + .072); tube (M ('red'), [c - Y * .15, c + Y * .11], .046, 'plate', 24); turned (M ('red'), Fr (c + Y * .11, X, Z, Y), [(.046, 0), (.040, .018), (.020, .030)], 'plate', 24); turned (dk, Fr (c + Y * .138, X, Z, Y), [(.018, 0), (.018, .025), (.028, .030), (.028, .040), (.01, .044)], 'plate', 16); [box (al, c + (-.058, y, -.050), c + (.050, y + .018, .050), .004, .002) for y in (-.10, .05)]
	for s in (1, -1): lamp (M, A3 (s * .4695, IB + .035, .95), (-s, 0, 0), 1.7, .012, 'Night', up=Y, mat='night', out=0)

# ---------------------------------------------------------------- the others

def cradle (M, x, z0, z1, b=-.55, t=-.50):
	for s in (1, -1): box (M ('alu'), (s * (x - .045), b, z0), (s * (x + .045), t, z1), .006, .004)
WY = -.20, .533          # the satellite's wings: heights of the hinges below (drive, panels 1-2) and above (yoke, panels 2-3)
WING_X = .528, .560          # the yoke; the first panel's back
def satellite (M):
	fo, al, dk, wh = M ('foil'), M ('alu'), M ('dark'), M ('white'); u = lambda v: FRONT - v; za, zb = u (.45), u (1.55); zc = (za + zb) / 2; x, y0, y1 = .485, -.285, .605
	box (fo, (-x, y0, zb + .015), (x, y1, za - .015), .03, .02, 5)
	for sx in (1, -1):          # its frame
		for y in (y0, y1): box (al, (sx * .5, y - .015, zb), (sx * .47, y + .015, za), .005, .003)
		for z in (za - .015, zb + .015): box (al, (sx * .5, y0 - .015, z - .015), (sx * .47, y1 + .015, z + .015), .005, .003)
	for y in (y0, y1):
		for z in (za - .015, zb + .015): box (al, (-.48, y - .015, z - .015), (.48, y + .015, z + .015), .005, .003)
	for z, s in ((za, 1), (zb, -1)):          # ends: radiators of mirrored strips, star trackers, thrusters
		f = Fr (A3 (0, .16, z - s * .016), X, Y, Z * s); slab (wh, f, .60, .52, 0, .012, 'plate', .02, .004); [slab (al, Fr (f (0, -.21 + .06 * i, .012), X, Y, Z * s), .56, .052, 0, .003, 'plate', .003, .001, 1, 2) for i in range (8)]
		for sx in (1, -1):
			for sy, yy in ((1, y1 - .06), (-1, y0 + .06)):
				h = Fr (A3 (sx * .405, yy, z - s * .012), X, Y, Z * s); slab (al, h, .080, .070, 0, .030, 'plate', .01, .004)
				turned (dk, Fr (h (0, 0, .030), X, Y, Z * s), [(.010, 0), (.012, .012), (.020, .045), (.0215, .045), (.014, .012)], 'plate', 24, (0, 0))
	# the wings, folded (WING below): a drive in the body's side, a yoke that stands up along it, three panels to and fro
	for sx in (1, -1):
		n = 'RL'[sx < 0]; y0_, y1_ = WY; xy, p0 = WING_X[0], 'Drive' + n; turned (al, Fr (A3 (sx * .484, y0_, zc), Z, Y, X * sx), [(.085, 0), (.085, .010), (.070, .014), (.0, .014)], 'plate', 40)
		turned (M ('dark', p0), Fr (A3 (sx * .498, y0_, zc), Z, Y, X * sx), [(.052, 0), (.052, .014), (.030, .018), (0, .018)], 'plate', 32); [box (M ('alu', p0), (sx * .508, y0_ - .020, zc + e * .062 - .006), (sx * .546, y0_ + .020, zc + e * .062 + .006), .005, .002) for e in (1, -1)]
		tube (M ('alu', p0), [A3 (sx * xy, y0_, zc - .075), A3 (sx * xy, y0_, zc + .075)], .011, 'plate', 16)
		q = 'Yoke' + n; a = M ('alu', q); f = lambda y, z: A3 (sx * xy, y, zc + z)          # an A of tubes with two cross bars
		for e in (1, -1): tube (a, smooth ([f (y0_ + .004, e * .045), f (y0_ + .10, e * .070), f (y1_ - .10, e * .40), f (y1_, e * .50)], 6), .0105, 'plate', 14)
		tube (a, [f (y1_, -.56), f (y1_, .56)], .0105, 'plate', 14); tube (a, [f (.20, -.235), f (.20, .235)], .007, 'plate', 10); tube (a, [f (y0_ + .01, -.046), f (y0_ + .01, .046)], .013, 'plate', 14)
		tube (M ('dark', q), smooth ([f (y0_ + .02, .02), f (.0, .06), f (.20, .02), f (.38, .10), f (y1_, .06)], 6), .004, 'plate', 8)          # (its cable)
		for i in range (3):
			q = 'Wing%s%d' % (n, i); back = WING_X[1] + i * .034 + (.016 if i % 2 else 0); o = X * sx * (-1 if i % 2 else 1); g = Fr (A3 (sx * back, .16, zc), Z, Y, o)          # the middle one faces in: out, all three face up
			slab (M ('alu', q), g, 1.36, .74, 0, .014, 'plate', .01, .003, 2, 3, low=True, caps=(1, 1)); slab (M ('solar', q), Fr (g (0, 0, .013), g.x, g.y, g.z), 1.33, .715, 0, .0025, 'plate', .004, .001, 1, 2)
			for e in ((1, -1) if i < 2 else (1,)):
				for z in (-.50, .50): box (M ('dark', q), g (z - .03, e * .370 - .013, -.004), g (z + .03, e * .370 + .013, .0165), .004, .002)
		for z in (-.58, .58): turned (al, Fr (A3 (sx * .484, .16, zc + z * .80), Z, Y, X * sx), [(.030, 0), (.030, .008), (.016, .012), (.016, .066), (.0, .066)], 'plate', 24)          # what it lies against
	# on top: the dish on its yoke, a camera, an omni antenna
	c = A3 (0, .705, zc); tube (al, [A3 (0, .60, zc), A3 (0, .69, zc)], .035, 'plate', 24); R = .335; pr = [(r, .115 * (r / R) ** 2) for r in np.linspace (.03, R, 14)]
	turned (wh, Fr (c, X, Z, Y), pr + [(R + .006, .118), (R + .004, .108)] + [(r, .115 * (r / R) ** 2 - .010) for r in np.linspace (R, .03, 10)], 'plate', 56, (1, 1)); [tube (dk, [c + (R * .82 * math.cos (a), .078, R * .82 * math.sin (a)), c + (.022 * math.cos (a), .232, .022 * math.sin (a))], .005, 'plate', 8) for a in (math.pi / 6, 5 * math.pi / 6, 3 * math.pi / 2)]
	turned (dk, Fr (c + Y * .220, X, Z, Y), [(.034, 0), (.034, .020), (.020, .036), (.006, .038)], 'plate', 24); turned (al, Fr (c + Y * .004, X, Z, Y), [(.028, 0), (.028, .045), (.040, .085), (.036, .085), (.024, .045)], 'plate', 24, (1, 0))
	h = Fr (A3 (.36, .605, u (.66)), X, Z, Y); slab (al, h, .16, .16, 0, .05, 'plate', .02, .006); turned (dk, Fr (h (0, 0, .05), X, Z, Y), [(.055, 0), (.055, .13), (.050, .135), (.048, .10), (0, .10)], 'plate', 32, (0, 0)); turned (M ('glass'), Fr (h (0, 0, .15), X, Z, Y), [(.047, 0), (.0, .008)], 'plate', 28)
	tube (al, [A3 (-.38, .60, u (1.36)), A3 (-.38, .93, u (1.36))], .007, 'plate', 10); turned (wh, Fr (A3 (-.38, .93, u (1.36)), X, Z, Y), [(.012, 0), (.016, .01), (.016, .035), (.006, .045)], 'plate', 16)
	# below: the ring it stands on, the cradle that stays with it
	turned (al, Fr (A3 (0, y0 - .010, zc), X, Z, -Y), [(.36, 0), (.36, .09), (.375, .10), (.375, .125), (.33, .125), (.33, .0)], 'plate', 64, (0, 0)); turned (dk, Fr (A3 (0, y0 - .010, zc), X, Z, -Y), [(.10, 0), (.045, .03), (.040, .045), (.085, .118), (.090, .118), (.048, .045)], 'plate', 36, (0, 0))
	for z in (u (.52), u (1.48)):
		box (al, (-.665, -.55, z - .04), (.665, -.505, z + .04), .008, .004)
		for s in (1, -1): tube (al, [A3 (s * .62, -.51, z), A3 (s * .46, y0 - .01, z)], .018, 'plate', 14); tube (al, [A3 (s * .12, -.51, z), A3 (s * .46, y0 - .01, z)], .013, 'plate', 12)
	label (M, 'sat', (0, .02, za + .0005 + .003), Z, .0, right=X) if 0 else None
	label (M, 'arrow', (-.40, .16, za - .0145), Z, .12); label (M, 'arrow', (.40, .16, zb + .0145), -Z, .12)
def crate (M, id):
	big = id == 'crate_medium'; u0, u1, hw, b, t = (.05, 1.95, .85, -.55, .65) if big else (.06, .94, .62, -.55, .40); z0, z1 = FRONT - u0, FRONT - u1; ca, al, dk = M ('case'), M ('alu'), M ('dark'); e = .020; lid = t - (.21 if big else .18)
	box (ca, (-hw + e, b + .06, z1 + e), (hw - e, lid - .006, z0 - e), .03, .012, 5); box (dk, (-hw + e + .008, lid - .02, z1 + e + .008), (hw - e - .008, lid + .02, z0 - e - .008), .025, .004); box (ca, (-hw + e, lid + .006, z1 + e), (hw - e, t - .012, z0 - e), .03, .014, 5)
	cor = [(sx * (hw - .022), sz) for sx in (1, -1) for sz in (z0 - .022, z1 + .022)]
	for x, z in cor:          # corner posts and castings
		box (al, (x - .022, b + .05, z - .022), (x + .022, lid - .004, z + .022), .010, .005)
		for y0, y1 in ((b, b + .085), (lid + .004, lid + .05), (t - .075, t)): box (al, (x - .022 - .03 * (x > 0), y0, z - .022 - .03 * (z > (z0 + z1) / 2)), (x + .022 + .03 * (x < 0), y1, z + .022 + .03 * (z < (z0 + z1) / 2)), .014, .007)
	for y in (b + .075, lid - .022, lid + .026):          # rails round it
		for z in (z0 - .012, z1 + .012): box (al, (-hw + .03, y - .017, z - .012), (hw - .03, y + .017, z + .012), .005, .003)
		for s in (1, -1): box (al, (s * (hw - .024), y - .017, z1 + .03), (s * hw, y + .017, z0 - .03), .005, .003)
	n = 3 if big else 1; zz = [z0 + (z1 - z0) * (k + 1) / (n + 1) for k in range (n)]
	for z in zz:          # straps over it, with their ratchets
		th = .0035; s_ = M ('strap'); P = [(-hw + .004, b + .09), (-hw + .004, t - .03), (-hw + .02, t - .008), (hw - .02, t - .008), (hw - .004, t - .03), (hw - .004, b + .09)]; Q = [(x - np.sign (x) * th * (abs (x) > hw - .015), y - th * (y > t - .02)) for x, y in P]
		solid (s_, [[A3 (*p, z - .027), A3 (*p, z + .027), A3 (*q, z + .027), A3 (*q, z - .027)] for p, q in zip (P, Q)], 'plate')
		for s in (1, -1): f = Fr (A3 (s * (hw - .007), b + .22, z), Z, Y, X * s); slab (al, f, .070, .13, -.012, .006, 'plate', .008, .002); box (dk, f (-.030, .02, .0045), f (.030, .040, .007), .002, .001)
	for z, s in ((z0, 1), (z1, -1)):          # latches and handles at the ends
		for x in ((-.5, 0, .5) if big else (-.36, .36)): f = Fr (A3 (x * (1 if big else .9), lid, z - s * .012), X, Y, Z * s); slab (al, f, .06, .115, 0, .010, 'plate', .008, .003); slab (dk, Fr (f (0, -.012, .009), X, Y, Z * s), .040, .055, 0, .0025, 'plate', .006, .001)
		for x in ((-.32, .32) if big else (0,)): f = Fr (A3 (x, b + .30, z - s * (e + .002)), X, Y, Z * s); slab (dk, f, .24, .13, 0, .003, 'plate', .02, .002); bar (al, f (-.08, .02, .002), f (.08, .02, .002), .013, .0075, Z * s)
	for s in (1, -1):
		label (M, 'cargo' if big else 'cargo2', (s * (hw - e), (b + lid) / 2 + .10, (z0 + (zz[0])) / 2 if big else z0 - .235), (s, 0, 0), .17 if big else .11); label (M, 'arrow', (s * (hw - e), (b + lid) / 2 + .12, (zz[-1] + z1) / 2 if big else z1 + .215), (s, 0, 0), .20 if big else .16); label (M, 'lift', (s * (hw - e), t - .10, (z0 + zz[0]) / 2), (s, 0, 0), .045 if big else .032)
		if big: label (M, 'no1', (s * (hw - e), (b + lid) / 2 + .10, (zz[0] + zz[1]) / 2), (s, 0, 0), .20); label (M, 'plate', (s * (hw - e), (b + lid) / 2 + .10, (zz[1] + zz[2]) / 2), (s, 0, 0), .12)
		box (al, (s * .575, b, z1 + .05), (s * .605, b + .061, z0 - .05), .005, .003)
	label (M, 'cargo' if big else 'cargo2', (0, t - .012, z0 - .24), Y, .16 if big else .11, up=-Z); box (M ('yellow'), (-hw + .05, t - .013, z1 + .055), (hw - .05, t - .0095, z1 + .085), .003, .001)
def supply (M):
	al, dk, wh, bl = M ('alu'), M ('dark'), M ('white'), M ('blue'); z0, z1 = FRONT - .05, FRONT - .95; hw, b, t = .85, -.55, .72; r = .022
	for sx in (1, -1):          # an open frame of tubes in corner blocks
		for z in (z0 - r, z1 + r):
			box (al, (sx * hw, b + .02, z - r), (sx * (hw - 2 * r), t - .02, z + r), .008, .004)
			for y in (b + .035, t - .035): box (dk, (sx * hw, y - .035, z - r - .012 * (z < 2.4) * 0), (sx * (hw - .07), y + .035, z + r), .01, .005)
		for y in (b + r, .10, t - r): box (al, (sx * hw, y - r, z1 + .02), (sx * (hw - 2 * r), y + r, z0 - .02), .008, .004)
	for z in (z0 - r, z1 + r):
		for y in (b + r, .10, t - r): box (al, (-hw + .03, y - r, z - r), (hw - .03, y + r, z + r), .008, .004)
		for a, c in (((-hw + .06, b + .05), (0, .075)), ((hw - .06, b + .05), (0, .075))): tube (al, [A3 (*a, z), A3 (*c, z)], .011, 'plate', 12)
	box (al, (-hw + .03, b + .012, z1 + .03), (hw - .03, b + .030, z0 - .03), .005, .003); box (al, (-hw + .03, .085, z1 + .03), (hw - .03, .100, z0 - .03), .005, .003)
	def bottle (x, y, d, col, a=.12, c=.88):          # along z, domed ends, a valve ahead, two bands
		za, zb_ = FRONT - a, FRONT - c; h = d * .62; e = [(d * math.cos (q), h * math.sin (q)) for q in np.linspace (0, 1.45, 9)]; turned (M (col), Fr (A3 (x, y, (za + zb_) / 2), X, Y, Z), [(p, -(za - zb_) / 2 + h - q) for p, q in e[::-1]] + [(p, (za - zb_) / 2 - h + q) for p, q in e], 'plate', 40, (1, 1))
		turned (al, Fr (A3 (x, y, za - .012), X, Y, Z), [(.024, 0), (.024, .020), (.014, .024), (.014, .046), (.020, .048), (.020, .058), (.012, .060)], 'plate', 20)
		for z in (za - .20, zb_ + .20): turned (dk, Fr (A3 (x, y, z - .012), X, Y, Z), [(d - .002, 0), (d + .004, .002), (d + .004, .022), (d - .002, .024)], 'plate', 40, (0, 0))
	for k, y in enumerate ((.262, .556)):          # water below, oxygen above, on slotted beams
		for i in range (5): bottle ((i - 2) * .315, y, .143, 'white' if k else 'blue')
		for z in (z0 - .20, z1 + .20): box (al, (-hw + .03, y - .160, z - .022), (hw - .03, y - .136, z + .022), .005, .003)
	for i in range (3):          # the food's cases below
		x0 = -.78 + i * .53; box (M ('casedark'), (x0, b + .032, z1 + .055), (x0 + .50, .062, z0 - .055), .03, .014, 5); box (dk, (x0 - .001, -.10, z1 + .052), (x0 + .501, -.085, z0 - .052), .03, .003, 5)
		for z, s in ((z0 - .055, 1), (z1 + .055, -1)): f = Fr (A3 (x0 + .25, -.26, z), X, Y, Z * s); label (M, 'food', f (0, -.02, 0), Z * s, .085) if 0 else None; bar (al, f (-.08, .06, 0), f (.08, .06, 0), .016, .007, Z * s); [slab (al, Fr (A3 (x0 + .25 + q, -.092, z), X, Y, Z * s), .045, .075, 0, .009, 'plate', .006, .003) for q in (-.15, .15)]; quad (M ('white'), Fr (f (0, -.10, 0), X * -s, Y, Z * s), .17, .075, (0, 0, .4, .2)) if 0 else None
	for k, y in enumerate ((.262, .556)):          # each row's manifold
		tube (al, [A3 (-.70, y - .055, z0 - .006), A3 (.70, y - .055, z0 - .006)], .0085, 'plate', 12); [tube (al, [A3 ((i - 2) * .315, y - .055, z0 - .006), A3 ((i - 2) * .315, y, z0 - .022)], .007, 'plate', 10) for i in range (5)]
	f = Fr (A3 (0, .10, z0 + .0005), X, Y, Z); slab (dk, f, .30, .044, 0, .003, 'plate', .012, .001); [turned (wh if k else M ('red'), Fr (f (-.09 + .09 * k, 0, .002), X, Y, Z), [(.017, 0), (.017, .0012), (.0, .0012)], 'plate', 28, (0, 0)) for k in range (3)]
	for s in (1, -1):          # side plates that carry its lettering
		f = Fr (A3 (s * (hw - .006), -.225, (z0 + z1) / 2), Z, Y, X * s); slab (wh, f, .80, .56, -.004, .003, 'plate', .02, .002); label (M, 'pack', f (0, .16, .0034), X * s, .085); label (M, 'food', f (.22, -.05, .0034), X * s, .075); label (M, 'h2o', f (0, -.05, .0034), X * s, .080); label (M, 'o2', f (-.22, -.05, .0034), X * s, .080); label (M, 'plate', f (0, -.18, .0034), X * s, .10)
	box (al, (-.665, b, z1 + .05), (-.575, b + .03, z0 - .05), .005, .003); box (al, (.665, b, z1 + .05), (.575, b + .03, z0 - .05), .005, .003)
def tank (M):
	fo, al, dk, wh = M ('foil'), M ('alu'), M ('dark'), M ('blanket'); u0, u1 = .085, 1.915; hx, cy, hy = .815, .31, .775; N = 72; e = 2.5
	def ring_ (k, z, g=0.0): return [A3 ((hx * k + g) * math.copysign (abs (math.cos (a)) ** (2 / e), math.cos (a)), cy + (hy * k + g) * math.copysign (abs (math.sin (a)) ** (2 / e), math.sin (a)), z) for a in np.arange (N) * 2 * math.pi / N]
	z0, z1 = FRONT - u0, FRONT - u1; D = .46; pr = [(math.sin (q) ** .9, D * (1 - math.cos (q))) for q in np.linspace (.12, math.pi / 2, 13)]
	solid (wh, [ring_ (k, z0 - d) for k, d in pr] + [ring_ (k, z1 + d) for k, d in pr[::-1]], 'plate')
	for u in (.585, 1.415):          # the two hoops with their feet, on the bay's rails; bolts
		z = FRONT - u; g = al; R0, R1 = [ring_ (1, z + s * .035, .030) for s in (1, -1)], [ring_ (1, z + s * .035, -.01) for s in (1, -1)]; solid (g, [R1[0], R0[0], R0[1], R1[1]], 'plate', (0, 0)); solid (g, [ring_ (1, z + .010, .012), ring_ (1, z + .010, .035), ring_ (1, z - .010, .035), ring_ (1, z - .010, .012)], 'plate', (0, 0))
		for s in (1, -1):
			box (g, (s * .575, -.55, z - .07), (s * .665, -.515, z + .07), .006, .004); solid (g, [[A3 (s * (.62 + a * w), y, z + c * .03) for a, c in ((1, 1), (-1, 1), (-1, -1), (1, -1))] for y, w in ((-.52, .045), (-.28, .10))], 'plate')
			f = Fr (A3 (s * .826, cy, z), Z, Y, X * s); slab (dk, f, .13, .20, 0, .014, 'plate', .02, .005); bolts (al, [f (a, b, .014) for a in (-.045, .045) for b in (-.075, 0, .075)], f.z, .009)
	for a in (.35, 1.2, 1.94, 2.79):          # straps along it
		c, s = math.cos (a), math.sin (a); P = []
		for k, d in pr: P.append (ring_ (k, z0 - d, .003)[int (round (a / (2 * math.pi) * N)) % N])
		tube (al, P, .006, 'plate', 8)
	turned (al, Fr (A3 (0, cy, z0 - .03), X, Y, Z), [(.20, 0), (.20, .018), (.19, .024), (.10, .024), (.10, .040), (.075, .046), (.0, .046)], 'plate', 48, (0, 0)); bolts (al, [A3 (.165 * math.cos (a), cy + .165 * math.sin (a), z0 - .006) for a in np.arange (12) * math.pi / 6], Z, .008)
	turned (dk, Fr (A3 (0, cy, z0 + .014), X, Y, Z), [(.055, 0), (.055, .060), (.047, .066), (.040, .066), (.038, .05), (.0, .05)], 'plate', 32, (0, 0))          # (the filling and feeding coupling, forward)
	L = lambda p: smooth ([A3 (*q) for q in p], 6)
	tube (fo, L (((0, cy - .18, z0 - .012), (.02, cy - .32, z0 - .030), (.10, cy - .52, z0 - .12), (.22, cy - .72, z0 - .32), (.30, -.485, z0 - .60), (.30, -.490, z0 - 1.2))), .026, 'plate', 16)
	tube (al, L (((-.12, cy + .13, z0 - .012), (-.22, cy + .28, z0 - .020), (-.30, cy + .46, z0 - .10), (-.33, cy + .62, z0 - .24), (-.33, cy + .745, z0 - .44))), .013, 'plate', 12); h = Fr (A3 (-.33, cy + .745, z0 - .47), X, Z, Y); slab (al, h, .12, .12, 0, .035, 'plate', .015, .005); turned (M ('red'), Fr (h (0, 0, .035), X, Z, Y), [(.022, 0), (.022, .010), (.010, .014)], 'plate', 16) if 0 else None
	for s in (1, -1): f = Fr (A3 (s * (hx + .0015), cy + .05, 1.90), Z, Y, X * s); slab (wh, Fr (f (0, 0, -.02), f.x, f.y, f.z), .70, .34, 0, .021, 'plate', .02, .003); label (M, 'lh2', f (.0, .07, .0015), X * s, .115); label (M, 'cold', f (-.0, -.085, .0015), X * s, .125)
	turned (al, Fr (A3 (0, cy, z1 + .03), X, Y, -Z), [(.16, 0), (.16, .016), (.15, .022), (.0, .022)], 'plate', 40, (0, 0)); bolts (al, [A3 (.135 * math.cos (a), cy + .135 * math.sin (a), z1 + .008) for a in np.arange (10) * math.pi / 5], -Z, .008)

# ---------------------------------------------------------------- export

def arrays (g):
	"""triangles with corner normals (faces that turn more than 40 degrees apart keep their edge) and texture places"""
	V = np.array (g.v); T = np.array ([(q[0], q[k], q[k + 1]) for q, *_ in g.f for k in range (1, len (q) - 1)]); P = V[T]; n = -np.cross (P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]); a = np.linalg.norm (n, axis=1); ok = a > 1e-10; T, P, n, a = T[ok], P[ok], n[ok], a[ok]; n /= a[:, None]
	inc = [[] for _ in V]
	for t, q in enumerate (T): [inc[i].append (t) for i in q]
	N = np.zeros ((len (T), 3, 3)); cs = math.cos (math.radians (40))
	for t in range (len (T)):
		for c in range (3): f = np.array (inc[T[t, c]]); w = (n[f] @ n[t] > cs) * a[f]; s = (n[f] * w[:, None]).sum (0); N[t, c] = s / np.linalg.norm (s)
	if g.uvq: uv = np.array ([[g.uvq[i] for i in t] for t in T], float)
	else:
		r = MATS[g.mat][5] or 1; k = np.abs (n).argmax (1); u = np.where (k[:, None] == 0, P[..., 2], P[..., 0]); v = np.where (k[:, None] == 1, -P[..., 2], -P[..., 1]); uv = np.stack ([u, v], -1) / r
	return P, N, uv, n
EMER = .60, 1.96          # [z] the emergency lamps
PX, KEYS = -.600, (-.135, 0, .135)          # the panel's three keys: day or night, the lamps, the emergency lamps
FIRST = {'Body': 0}
def export (M, name, shift, cabin=False):
	m = om.MeshFile (); mats, texs = {}, {}; order = sorted (M.g.values (), key=lambda g: (g.mat in ALPHA, ALPHA.get (g.mat, 1) < .9, g.part, g.mat)); ids = {}
	for g in order:
		if not g.f: continue
		P, N, uv, _ = arrays (g); P = P + shift; F = np.concatenate ([P.round (5), N.round (4), uv.round (5)], -1).reshape (-1, 8) + 0.0; q, ix = np.unique (F, axis=0, return_inverse=True); ix = ix.reshape (-1, 3); G = om.Group (); G.label = g.name; G.flag = 0x08000000 if cabin else 0
		G.vtx = [tuple (map (float, v)) for v in q]; G.tri = [(int (a), int (c), int (b)) for a, b, c in ix if a != b and b != c and a != c]; assert len (G.vtx) < 65536, g.name
		d, sp, pw, em, tex, _ = MATS[g.mat]
		if g.mat not in mats:
			a = om.Material (g.mat); a.diffuse = a.ambient = [*map (float, d), ALPHA.get (g.mat, 1.0)]; a.specular = [float (sp)] * 3 + [1.0]; a.power = float (pw); a.emissive = [*map (float, em)] if isinstance (em, tuple) else [float (em)] * 3 + [1.0]; mats[g.mat] = len (m.materials); m.materials.append (a)
		G.mat = mats[g.mat]
		if tex:
			tx = 'DeltaGliderV/%s.dds' % tex
			if tx not in texs: texs[tx] = len (m.textures); m.textures.append ((tx, 'D' if tex == 'dgvl_screen' else ''))
			G.tex = texs[tx]
		else: G.tex = -1
		ids[g.name] = len (m.groups); m.groups.append (G)
	path = os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'Payloads', name + '.msh'); om.write_msh (path, m); allv = np.array ([v[:3] for g in m.groups for v in g.vtx]); print ('%-18s %3d groups %7d triangles  x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f' % (name, len (m.groups), sum (len (g.tri) for g in m.groups), *np.stack ([allv.min (0), allv.max (0)], 1).ravel ())); return ids, texs, allv
MAKE = {'living_module': module_out, 'satellite': satellite, 'crate_medium': lambda M: crate (M, 'crate_medium'), 'crate_small': lambda M: crate (M, 'crate_small'), 'supply_pack': supply, 'hydrogen_tank': tank}
def main (work, ids):
	for id in ids or MAKE:
		j = json.load (open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Payloads', id + '.json'))); R = [s[2:6] for s in j['side'] if s[1] == 'body']; T = [s[2:6] for s in j['top'] if s[1] == 'body']; y0, y1 = min (r[1] for r in R), max (r[3] for r in R); cg = j.get ('cg', j['length'] / 2); shift = A3 (0, -(y0 + y1) / 2, -(FRONT - cg))
		M = Mesh (id); MAKE[id] (M); g, _, v = export (M, id, shift)
		if id == 'satellite': sat_header (g, shift)
		v = v - shift; lim = A3 (.98, 1.18, FRONT + .002), A3 (-.98, -.551, FRONT - j['length'] - .002); bad = [(a, round (float (w), 3)) for a, w, l in zip ('xyz', v.max (0), lim[0]) if w > l] + [(a, round (float (w), 3)) for a, w, l in zip ('xyz', v.min (0), lim[1]) if w < l]
		if bad: print ('   OUT OF ITS PLACE:', bad)
		if id == 'living_module':
			M = Mesh (id); module_in (M); g, tex, _ = export (M, 'living_module_in', shift, True); header (g, tex, shift)
def sat_header (g, shift):
	"""DgvSatelliteMesh.h: the satellite's wings, by what turns"""
	parts = {}; zc = FRONT - 1.0; v = lambda *p: '{%.4f, %.4f, %.4f}' % tuple (A3 (*p) + shift)
	for n, i in g.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The satellite's wings (Meshes/DeltaGliderV/Payloads/satellite.msh): groups and hinges in its frame, as modelled: folded.", '// Out: the drive turns all of it about x, the yoke 90 degrees out about HINGE[side][0], the panels 180 to and fro about [1] to [3].', '// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.', '', '#pragma once', '#include "Orbitersdk.h"', '', 'namespace dgvsat {', 'struct Part { UINT grp[8]; UINT n; };']
	o += ['// right, left: drive, yoke, panels 1 to 3', 'static Part PART[2][5] = {'] + ['	{%s},' % ', '.join ('{{%s}, %d}' % (', '.join (map (str, parts[k])), len (parts[k])) for k in ('Drive' + n, 'Yoke' + n, 'Wing%s0' % n, 'Wing%s1' % n, 'Wing%s2' % n)) for n in 'RL'] + ['};']
	xh = WING_X[0], (WING_X[0] + WING_X[1] + .012) / 2 - .003, WING_X[1] + .025, WING_X[1] + .059
	o += ['const VECTOR3 HINGE[2][4] = {'] + ['	{%s},' % ', '.join (v (s * x, y, zc) for x, y in zip (xh, (WY[0], WY[1], WY[0] - .013, WY[1]))) for s in (1, -1)] + ['};', 'const VECTOR3 AXIS = %s;     // a point of the drives\' axis' % v (0, WY[0], zc), 'const double SPAN = %.2f;     // [m] from the middle to a wing\'s tip' % (WING_X[0] + 4 * (WY[1] - WY[0]) + .03), '}', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvSatelliteMesh.h'), 'w').write ('\n'.join (o))
def header (g, tex, shift):
	"""DgvPayloadMesh.h: the living module's inside, by the parts that day and night move"""
	parts = {}
	for n, i in g.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in", '// the module\'s frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.', '', '#pragma once', '#include "DgvMove.h"', '', 'namespace dgvliving {', '']
	for p, l in sorted (parts.items ()): o += ['static UINT %s[] = {%s};' % (p, ', '.join (map (str, l))), 'const UINT N%s = %d;' % (p, len (l))]
	v = lambda *p: '{%.4f, %.4f, %.4f}' % tuple (A3 (*p) + shift); zr = ZA + .010; w = lambda q: '{%.4f, %.4f, %.4f}' % tuple (q)
	names = [m[0] for m in MOVES]
	o += ['', '// what a hand opens (DgvMove.h)', 'const dgvmove::Move MOVE[] = {'] + ['	{"%s", "%s", "%s", %s, N%s, %d, %s, %s, %.5f, %.1f, %d},' % (n, a_, b_, n, n, t, v (*at), w (ax), am, tm, names.index (on) if on else -1) for n, a_, b_, t, at, ax, am, tm, on in MOVES] + ['};', 'const int NMOVE = %d;' % len (MOVES)]
	o += ['const struct { VECTOR3 at, dir; } READ[4] = {%s};     // the reading lamps: R1, R2, L1, L2' % ', '.join ('{%s, %s}' % (v (*l[:3]), w (l[3:])) for l in LAMPS), 'const VECTOR3 TAP = %s;     // (the water comes out of it)' % v (*WATER[0]),
		'const VECTOR3 LOOSE_AT[3] = {%s, %s, %s}, LOOSE_UP[3] = {{-0.05, 0.34, 0.10}, {0.06, 0.42, -0.04}, {0.04, 0.30, 0.06}};     // cups A and B, the book: their middles, and where they float' % (v (.17, .255, .52), v (-.16, .255, .98), v (-.125, .224, .39))]
	o += ['', '// as modelled: beds down, table up. By day a bed stands up against the wall (90 degrees about z at BUNK_), a bench\'s second half is', '// down (EXT_DOWN) and in (EXT_IN, to the right side\'s wall); by night the leg shortens (about LEG) and folds, leaf B turns over onto A, both hang down', 'const VECTOR3 BUNK_R = %s, BUNK_L = %s;' % (v (.81, .51, 0), v (-.81, .51, 0)), 'const VECTOR3 EXT_DOWN = {0, -0.125, 0}, EXT_IN = {0.175, 0, 0};',
		'const VECTOR3 TABLE_A = %s, TABLE_B = %s, LEG = %s;' % (v (0, .205 - .004, zr + .016), v (0, .205 + .011, .690), v (0, .205 - .030, 1.02)), 'const VECTOR3 KEY[3] = {%s, %s, %s};     // the panel\'s keys: day or night, lamps, emergency lamps' % tuple (v (PX + a, .640, 1.905) for a in KEYS), 'const VECTOR3 EMER[2] = {%s, %s};     // the emergency lamps' % tuple (v (0, .74, z) for z in EMER), 'const VECTOR3 ORIGIN = %s;     // of this frame in the ship, the module aboard' % ('{%.4f, %.4f, %.4f}' % tuple (-shift)), 'const UINT T_Screen = %d;     // (1-based)' % (tex['DeltaGliderV/dgvl_screen.dds'] + 1), '', '} // namespace dgvliving', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvPayloadMesh.h'), 'w').write ('\n'.join (o))
if __name__ == '__main__': a = sys.argv[sys.argv.index ('--') + 1:]; main (a[0], a[1:])
