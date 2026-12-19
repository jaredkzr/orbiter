# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Quick orthographic pictures of a .msh without the game (shape checks while a hull is built).

    python3 Utils/VesselKit/preview.py <mesh.msh> <out.png> [--views side,front,back,top,iso] [--px 60]

Flat grey Lambert shading; a back face seen first is drawn magenta (a winding error)."""

import argparse, math, os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.join (HERE, '..', 'BlenderMsh'))
import orbiter_msh as om

VIEWS = {   # camera direction (from the subject toward the camera), up
	'side': ((1, 0, 0), (0, 1, 0)), 'left': ((-1, 0, 0), (0, 1, 0)), 'front': ((0, 0, 1), (0, 1, 0)), 'back': ((0, 0, -1), (0, 1, 0)),
	'top': ((0, 1, 0), (-1, 0, 0)), 'bottom': ((0, -1, 0), (1, 0, 0)), 'iso': ((0.75, 0.55, 0.65), (0, 1, 0)), 'art': ((-0.62, 0.62, 0.48), (0, 1, 0)), 'art2': ((0.62, 0.62, 0.48), (0, 1, 0)), 'isob': ((-0.7, 0.5, -0.7), (0, 1, 0)),
}

def load (path, groups=None):
	m = om.read_msh (path)
	tris, cols = [], []
	for g in m.groups:
		if groups and g.label not in groups: continue
		d = m.materials[g.mat].diffuse[:3] if g.mat is not None and 0 <= g.mat < len (m.materials) else (0.8, 0.8, 0.8)
		for a, b, c in g.tri:
			tris.append ([g.vtx[a][:3], g.vtx[b][:3], g.vtx[c][:3]]); cols.append (d)
	return np.array (tris, float), np.array (cols, float)

def render (T, C, view, px, size=None, light=(0.4, 0.8, 0.45)):
	d, up = (np.array (v, float) for v in VIEWS[view])
	d /= np.linalg.norm (d)
	r = np.cross (up, d); r /= np.linalg.norm (r); u = np.cross (d, r)
	# (Orbiter's frame is left-handed: the picture's right is -r)
	X = -(T @ r); Y = T @ u; Z = T @ d
	lo = np.array ([X.min (), Y.min ()]); hi = np.array ([X.max (), Y.max ()])
	W, Hh = (size if size else (int ((hi[0] - lo[0]) * px) + 20, int ((hi[1] - lo[1]) * px) + 20))
	img = np.full ((Hh, W, 3), 0.93); zb = np.full ((Hh, W), -1e9)
	N = np.cross (T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
	nl = np.linalg.norm (N, axis=1); nl[nl == 0] = 1; N /= nl[:, None]
	L = np.array (light, float); L /= np.linalg.norm (L)
	facing = N @ d
	shade = 0.35 + 0.65 * np.clip (np.abs (N @ L), 0, 1)
	sx = (X - lo[0]) * px + 10; sy = Hh - 10 - (Y - lo[1]) * px
	for k in range (len (T)):
		xs, ys, zs = sx[k], sy[k], Z[k]
		x0, x1 = max (int (xs.min ()), 0), min (int (xs.max ()) + 1, W - 1)
		y0, y1 = max (int (ys.min ()), 0), min (int (ys.max ()) + 1, Hh - 1)
		if x1 < x0 or y1 < y0: continue
		gx, gy = np.meshgrid (np.arange (x0, x1 + 1) + 0.5, np.arange (y0, y1 + 1) + 0.5)
		(ax, bx, cx), (ay, by, cy) = xs, ys
		den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
		if abs (den) < 1e-12: continue
		w0 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / den
		w1 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / den
		w2 = 1 - w0 - w1
		ins = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
		if not ins.any (): continue
		z = w0 * zs[0] + w1 * zs[1] + w2 * zs[2]
		sub = zb[y0:y1 + 1, x0:x1 + 1]
		win = ins & (z > sub)
		sub[win] = z[win]
		col = C[k] * shade[k] if facing[k] > 0 else np.array ((1.0, 0.0, 1.0))
		img[y0:y1 + 1, x0:x1 + 1][win] = col
	return Image.fromarray ((np.clip (img, 0, 1) * 255).astype (np.uint8))

def main ():
	ap = argparse.ArgumentParser ()
	ap.add_argument ('mesh'); ap.add_argument ('out')
	ap.add_argument ('--views', default='side,front,back,top,iso')
	ap.add_argument ('--px', type=float, default=40)
	ap.add_argument ('--groups')
	a = ap.parse_args ()
	T, C = load (a.mesh, a.groups.split (',') if a.groups else None)
	ims = [render (T, C, v, a.px) for v in a.views.split (',')]
	W = sum (i.width for i in ims) + 10 * (len (ims) - 1); Hh = max (i.height for i in ims)
	out = Image.new ('RGB', (W, Hh), (237, 237, 237)); x = 0
	for i in ims: out.paste (i, (x, Hh - i.height)); x += i.width + 10
	out.save (a.out)
	print (a.out, len (T), 'triangles')

if __name__ == '__main__':
	main ()
