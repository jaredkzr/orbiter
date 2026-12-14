#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The stock parts kit's shared textures (design 5, 2.3.3):

  - the eight shared materials (kitdefs.MATERIALS): tileable, 1024 px for
    2 m (512 texels per metre), each a colour map with _norm, _rghn
    (smoothness) and _metal maps, written as DDS to Textures/Kit/Stock;
  - the plain surfaces the family sheets are baked from (kitdefs.BASES):
    PNG only, in the work folder (not shipped);
  - the decal sheet kit_decals.dds (flags, stencils, stripes, soot, frost).

Sources: CC0 material scans from ambientCG (the zips named in SOURCES, as
partkit.py fetch downloads them) under procedural seams, rivets, stringers,
tubes and tiles. Nothing is painted by hand; the same input gives the same
bytes (seeded noise).

    mattex.py --src <dir of the zips> --work <work dir> [--out Textures/Kit/Stock] [--only NAME] [--no-dds]

Run with the asset environment (numpy, pillow, scipy, quicktex):
    out/assetvenv/bin/python Utils/PartKit/mattex.py ...
Normal maps are in the game's convention (x along +u, y along +v, v down).
"""

import argparse, io, math, os, sys, zipfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import kitdefs as kd

N, T = kd.TEXELS, kd.TILE
PX = T / N   # metres per texel

# ambientCG assets used (all CC0 1.0): asset id -> what for
SOURCES = {
	'Plaster001': 'paint grain', 'Plaster003': 'ablator, foam close-outs', 'Cork001': 'sprayed foam',
	'Metal009': 'machined metal', 'Metal032': 'nozzle tubes, steel', 'Metal038': 'heat-stained steel',
	'Fabric030': 'blanket cloth', 'Fabric004': 'carbon composite', 'Foil002': 'gold foil blanket',
}
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'   # (Bitstream Vera licence; a tool only)

_src = None
HEIGHTS = {}   # plain surface: its height map's amplitude [m]
_cache = {}

def cc0 (asset, kind, reps=1, palette=False):
	"""a map of an ambientCG asset (Color, NormalDX, Roughness, Displacement,
	Metalness, AmbientOcclusion) as float N x N (x 3), the scan repeated
	reps x reps times across the tile"""
	key = (asset, kind, reps, palette)
	if key in _cache: return _cache[key]
	with zipfile.ZipFile (os.path.join (_src, '%s_1K-PNG.zip' % asset)) as z:
		im = Image.open (io.BytesIO (z.read ('%s_1K-PNG_%s.png' % (asset, kind))))
		# (a palette scan: its indices are not its colours. Only the foil reads them as colours so far: the machined metal,
		# composite and tube patterns were tuned on the indices, and reading them would change every part's look)
		if im.mode == 'P' and palette: im = im.convert ('RGB')
		a = np.asarray (im, dtype=np.float64)
	a = a / (65535.0 if a.max () > 255 else 255.0)
	if a.ndim == 3: a = a[..., :3]
	if kind in ('Color', 'NormalDX') and a.ndim == 2: a = np.stack ([a] * 3, -1)
	if kind not in ('Color', 'NormalDX') and a.ndim == 3: a = a[..., 0]
	if kind == 'Color': a = srgb_to_lin (a)
	if a.shape[0] != N: a = _resize (a, N)
	if reps > 1:
		a = np.tile (a, (reps, reps) + (1,) * (a.ndim - 2))
		a = _down (a, reps)
		if kind == 'NormalDX': a[..., :2] = (a[..., :2] - 0.5) * 1.0 + 0.5
	_cache[key] = a
	return a

def _resize (a, n):
	f = a.shape[0] // n
	return _down (a, f) if f >= 1 and a.shape[0] == n * f else ndimage.zoom (a, (n / a.shape[0], n / a.shape[1]) + (1,) * (a.ndim - 2), order=1, mode='grid-wrap')

def _down (a, f):
	s = a.shape
	return a.reshape ((s[0] // f, f, s[1] // f, f) + s[2:]).mean (axis=(1, 3))

def srgb_to_lin (c): return np.where (c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def lin_to_srgb (c): return np.where (c <= 0.0031308, c * 12.92, 1.055 * np.power (np.clip (c, 0, None), 1 / 2.4) - 0.055)

def noise (scale_m, seed, n=N, tile=T):
	"""periodic noise with features about scale_m [m], mean 0, deviation 1"""
	rng = np.random.default_rng (seed)
	f = np.fft.fft2 (rng.standard_normal ((n, n)))
	k = np.hypot (np.fft.fftfreq (n)[:, None], np.fft.fftfreq (n)[None, :]) * n   # cycles per tile
	k0 = tile / scale_m
	f *= np.exp (-0.5 * (k / k0) ** 2)
	a = np.real (np.fft.ifft2 (f))
	return (a - a.mean ()) / (a.std () + 1e-12)

def grid ():
	c = (np.arange (N) + 0.5) * PX
	return np.ones ((N, 1)) * c[None, :], c[:, None] * np.ones ((1, N))   # u (across), v (down) [m]

def line (x, pitch, width, offset=0.0):
	"""coverage (0..1) of lines every pitch [m] along coordinate x, width [m]"""
	d = np.abs (((x - offset) / pitch + 0.5) % 1.0 - 0.5) * pitch
	return np.clip ((width / 2 - d) / PX + 0.5, 0, 1)

def dots (u, v, pu, pv, r, ou=0.0, ov=0.0):
	"""coverage of round dots (radius r) on a grid pu x pv [m]"""
	du = np.abs (((u - ou) / pu + 0.5) % 1.0 - 0.5) * pu
	dv = np.abs (((v - ov) / pv + 0.5) % 1.0 - 0.5) * pv
	return np.clip ((r - np.hypot (du, dv)) / PX + 0.5, 0, 1)

def normals (height, strength=1.0):
	"""tangent-space normals (x: +u, y: +v) of a periodic height map [m]"""
	dx = (np.roll (height, -1, 1) - np.roll (height, 1, 1)) / (2 * PX)
	dy = (np.roll (height, -1, 0) - np.roll (height, 1, 0)) / (2 * PX)
	n = np.stack ([-dx * strength, -dy * strength, np.ones_like (height)], -1)
	return n / np.linalg.norm (n, axis=-1, keepdims=True)

def blend_normals (*ns):
	"""detail normals added up (each unit, z up)"""
	x = sum (n[..., 0] / np.maximum (n[..., 2], 0.05) for n in ns)
	y = sum (n[..., 1] / np.maximum (n[..., 2], 0.05) for n in ns)
	n = np.stack ([x, y, np.ones_like (x)], -1)
	return n / np.linalg.norm (n, axis=-1, keepdims=True)

def cc0_normal (asset, reps=1, strength=1.0):
	a = cc0 (asset, 'NormalDX', reps) * 2.0 - 1.0
	n = np.stack ([a[..., 0] * strength, a[..., 1] * strength, np.maximum (a[..., 2], 0.05)], -1)
	return n / np.linalg.norm (n, axis=-1, keepdims=True)

def grey (a):
	return a[..., 0] * 0.2126 + a[..., 1] * 0.7152 + a[..., 2] * 0.0722

def detail (asset, reps):
	"""a scan's colour as a brightness factor about 1 (its own hue dropped)"""
	g = grey (cc0 (asset, 'Color', reps))
	return g / g.mean ()


class Maps:
	def __init__ (self, rgb, normal, smooth, metal, height=None):
		self.rgb, self.normal, self.smooth, self.metal = rgb, normal, smooth, metal
		self.height = height   # (asset, repeats, amplitude [m]): the scan's displacement, for the bakes' bump

def _save (path, a, mode=None):
	a8 = (np.clip (a, 0, 1) * 255.0 + 0.5).astype (np.uint8)
	Image.fromarray (a8, mode).save (path, optimize=False, compress_level=6)

def write (name, m, work, out, dds=True):
	"""PNG (work/mat) and, for the shipped ones, DDS"""
	d = os.path.join (work, 'mat')
	os.makedirs (d, exist_ok=True)
	col = lin_to_srgb (np.clip (m.rgb, 0, 1))
	nm = m.normal * 0.5 + 0.5
	sm = np.clip (m.smooth, 0, 1) * np.ones ((N, N))
	mt = np.clip (m.metal, 0, 1) * np.ones ((N, N))
	files = {'': col, '_norm': nm, '_rghn': np.stack ([sm] * 3, -1), '_metal': np.stack ([mt] * 3, -1)}
	if m.height is not None:
		hh = cc0 (m.height[0], 'Displacement', m.height[1])
		files['_height'] = np.stack ([hh] * 3, -1)
		HEIGHTS[name] = m.height[2]
	for suffix, a in files.items (): _save (os.path.join (d, name + suffix + '.png'), a)
	if dds and out:
		import ddsenc
		os.makedirs (out, exist_ok=True)
		for suffix, kind in (('', 'color'), ('_norm', 'normal'), ('_rghn', 'gray'), ('_metal', 'gray')):
			ddsenc.convert (os.path.join (d, name + suffix + '.png'), os.path.join (out, name + suffix + '.dds'), kind)
	print ('%s%s' % (name, '' if dds and out else ' (png only)'))


# ----------------------------------------------------------------------
# plain surfaces (the baked sheets' ingredients, and the materials' grounds)

def base_paint (seed=11):
	"""white paint on metal: a fine orange peel, faint mottling"""
	d = detail ('Plaster001', 2)
	rgb = np.full ((N, N, 3), 0.80) * (1 + 0.035 * (d - 1) + 0.012 * noise (0.5, seed) + 0.008 * noise (0.06, seed + 1))[..., None]
	rgb *= np.array ([1.0, 0.995, 0.975])
	nrm = cc0_normal ('Plaster001', 2, 0.10)
	sm = 0.62 - 0.10 * np.clip (noise (0.3, seed + 2) * 0.5 + 0.5, 0, 1) - 0.05 * (1 - cc0 ('Plaster001', 'Roughness', 2))
	return Maps (rgb, nrm, sm, 0.0, ('Plaster001', 2, 0.0004))

def base_metal ():
	"""machined aluminium: fine turning marks"""
	c = cc0 ('Metal009', 'Color', 1)
	g = grey (c); g = g / g.mean ()
	rgb = np.array ([0.80, 0.81, 0.83]) * (0.92 + 0.3 * (g - 1))[..., None]
	nrm = cc0_normal ('Metal009', 1, 0.45)
	sm = 1.0 - np.clip (cc0 ('Metal009', 'Roughness', 1) * 1.05 + 0.10, 0, 1)
	return Maps (rgb, nrm, sm, 1.0, ('Metal009', 1, 0.0003))

def base_steel (seed=21):
	"""dark heat-resistant steel, stained"""
	c = cc0 ('Metal038', 'Color', 1)
	g = grey (c); g = g / g.mean ()
	st = np.clip (noise (0.25, seed) * 0.5 + 0.5, 0, 1)
	rgb = np.array ([0.33, 0.31, 0.29]) * (0.85 + 0.5 * (g - 1))[..., None] * (1 + 0.18 * (st - 0.5))[..., None]
	nrm = cc0_normal ('Metal038', 1, 0.5)
	sm = 1.0 - np.clip (cc0 ('Metal038', 'Roughness', 1) * 0.9 + 0.22, 0, 1)
	return Maps (rgb, nrm, sm, 1.0, ('Metal038', 1, 0.0006))

def base_foil ():
	"""gold insulation foil, crinkled"""
	c = cc0 ('Foil002', 'Color', 2, palette=True)
	rgb = np.clip (c * 1.05, 0, 1)
	nrm = cc0_normal ('Foil002', 2, 0.9)
	sm = 1.0 - np.clip (cc0 ('Foil002', 'Roughness', 2) + 0.08, 0, 1)
	return Maps (rgb, nrm, sm, 1.0, ('Foil002', 2, 0.006))

def base_cloth (seed=31):
	"""white woven insulation cloth"""
	d = detail ('Fabric030', 4)
	rgb = np.array ([0.78, 0.77, 0.74]) * (1 + 0.5 * (d - 1) + 0.02 * noise (0.4, seed))[..., None]
	nrm = cc0_normal ('Fabric030', 4, 0.7)
	return Maps (rgb, nrm, 0.12 + 0.0 * d, 0.0, ('Fabric030', 4, 0.0012))

def base_composite (seed=41):
	"""carbon fibre weave under a clear coat"""
	c = cc0 ('Fabric004', 'Color', 16)
	g = grey (c); g = g / g.mean ()
	rgb = np.array ([0.045, 0.047, 0.052]) * (1 + 0.9 * (g - 1))[..., None]
	nrm = cc0_normal ('Fabric004', 16, 0.35)
	sm = 0.62 + 0.10 * (g - 1) - 0.06 * np.clip (noise (0.3, seed), -1, 1)
	return Maps (rgb, nrm, sm, 0.0, ('Fabric004', 16, 0.0002))

def base_ablator (seed=51):
	"""a heat shield's ablator: tan, pitted, charred in patches"""
	d = detail ('Plaster003', 2)
	char = np.clip (noise (0.35, seed) * 0.6 + 0.35, 0, 1)
	tan = np.array ([0.42, 0.30, 0.19]); dark = np.array ([0.10, 0.085, 0.075])
	rgb = (tan[None, None, :] * (1 - char[..., None]) + dark[None, None, :] * char[..., None]) * (1 + 0.5 * (d - 1))[..., None]
	nrm = cc0_normal ('Plaster003', 2, 0.9)
	return Maps (rgb, nrm, 0.10 + 0.0 * d, 0.0, ('Plaster003', 2, 0.003))

def base_tubes (seed=61):
	"""a nozzle's brazed coolant tubes (along v), heat-tinted nickel steel"""
	u, v = grid ()
	pitch = T / 128
	ph = ((u / pitch) % 1.0)
	h = 0.5 * pitch * np.sqrt (np.clip (1 - (2 * ph - 1) ** 2, 0, 1))   # round tubes side by side
	c = cc0 ('Metal032', 'Color', 1); g = grey (c); g = g / g.mean ()
	tint = np.clip (noise (0.8, seed) * 0.25 + 0.3, 0, 1)[..., None]   # (mostly straw; the bluing is the bell's own, by station)
	straw, blue = np.array ([0.46, 0.39, 0.29]), np.array ([0.36, 0.36, 0.39])
	rgb = (straw * (1 - tint) + blue * tint) * (0.9 + 0.4 * (g - 1))[..., None]
	gap = np.clip (1 - 4 * np.minimum (ph, 1 - ph), 0, 1)
	rgb = rgb * (1 - 0.55 * gap ** 2)[..., None]
	nrm = blend_normals (normals (h, 0.8), cc0_normal ('Metal032', 1, 0.3))
	sm = 0.58 - 0.25 * gap - 0.1 * np.clip (noise (0.1, seed + 1), 0, 1)
	return Maps (rgb, nrm, sm, 1.0)

def base_rubber (seed=71):
	"""black seals, cable jackets, tyre rubber: matt"""
	rgb = np.full ((N, N, 3), 0.028) * (1 + 0.15 * noise (0.02, seed) + 0.1 * noise (0.3, seed + 1))[..., None]
	nrm = normals (0.0002 * noise (0.01, seed + 2))
	return Maps (rgb, nrm, 0.22 + 0.0 * rgb[..., 0], 0.0)


# ----------------------------------------------------------------------
# the eight shared materials (u across = around a round part, v along it)

def kit_skin (seed=101):
	"""painted skin: a weld land per tile each way, rivet rows beside the
	ring seam and on a ring frame halfway, faint streaks along the part"""
	b = base_paint ()
	u, v = grid ()
	weld_u, weld_v = line (u, T, 0.022), line (v, T, 0.022)
	weld = np.maximum (weld_u, weld_v)
	land = np.maximum (line (u, T, 0.16), line (v, T, 0.16))            # the thicker weld land, a shade apart
	riv = np.maximum (dots (u, v, 0.0625, T, 0.0045, 0, 0.05), dots (u, v, 0.0625, T, 0.0045, 0, -0.05))
	riv = np.maximum (riv, dots (u, v, 0.125, T, 0.004, 0, 1.0))
	streak = np.clip (noise (0.35, seed) [0:1, :].repeat (N, 0) * 0.6 + 0.2 * noise (0.6, seed + 1), -1, 1)
	shade = 1 - 0.035 * land + 0.02 * streak - 0.10 * weld - 0.12 * riv
	rgb = b.rgb * shade[..., None]
	h = 0.0010 * land + 0.0012 * ndimage.gaussian_filter (weld, 1.5, mode='wrap') + 0.0012 * ndimage.gaussian_filter (riv, 1.0, mode='wrap')
	nrm = blend_normals (b.normal, normals (h, 1.0))
	sm = b.smooth - 0.08 * weld - 0.05 * np.clip (streak, 0, 1)
	return Maps (rgb, nrm, sm, 0.0)

def kit_foam (seed=111):
	"""sprayed foam insulation: orange-tan, finely pocked, with the machined spray passes running around
	the part, mottled where it has aged in the sun, a joint between two sprays per tile"""
	u, v = grid ()
	d = detail ('Cork001', 6)
	passes = np.sin (2 * math.pi * v / (T / 40) + 1.2 * noise (0.25, seed)) * 0.5 + 0.5
	mott = noise (0.5, seed + 1); fine = noise (0.02, seed + 2); band = noise (0.9, seed + 3)[:, 0:1].repeat (N, 1)
	base = np.array ([0.58, 0.27, 0.085])
	age = np.clip (0.5 * mott + 0.5 * band + 0.5, 0, 1)[..., None]
	rgb = (base * (1 - 0.35 * age) + np.array ([0.40, 0.16, 0.05]) * 0.35 * age) * (1 + 0.30 * (d - 1) + 0.05 * (passes - 0.5) + 0.03 * fine)[..., None]
	ramp = line (v, T, 0.03)                                           # a joint between two sprays
	rgb = rgb * (1 - 0.15 * ramp)[..., None]
	h = 0.0010 * passes + 0.0006 * cc0 ('Cork001', 'Displacement', 6) - 0.002 * ramp + 0.0008 * mott
	nrm = blend_normals (cc0_normal ('Cork001', 6, 0.40), normals (h, 1.0))
	return Maps (rgb, nrm, 0.07 + 0.03 * (d - 1), 0.0)

def kit_stiffened (seed=121):
	"""hat stringers along the part every 12.5 cm on painted skin, rivet
	rows on their flanges, a ring frame's rivet line every half metre"""
	b = base_paint (seed)
	u, v = grid ()
	pitch = T / 16
	x = np.abs (((u / pitch) + 0.5) % 1.0 - 0.5) * pitch            # distance from a stringer's centre line
	hat = np.clip ((0.028 - x) / 0.008, 0, 1)                        # 4 cm crown, 8 mm walls
	flange = np.clip ((0.046 - x) / PX, 0, 1) * (1 - np.clip ((0.030 - x) / PX + 1, 0, 1))
	riv = dots (u, v, pitch, 0.05, 0.0035, 0.038, 0) + dots (u, v, pitch, 0.05, 0.0035, -0.038, 0)
	frame = dots (u, v, 0.03125, 0.5, 0.0035, 0.0156, 0.25) * (1 - hat)
	wall = np.clip (hat * (1 - hat) * 4, 0, 1)
	shade = 1 - 0.10 * wall - 0.10 * riv - 0.10 * frame + 0.015 * hat - 0.03 * flange + 0.015 * noise (0.4, seed + 5)
	rgb = b.rgb * shade[..., None]
	h = 0.022 * hat + 0.0015 * flange + 0.001 * ndimage.gaussian_filter (riv + frame, 1.0, mode='wrap')
	nrm = blend_normals (b.normal, normals (h, 0.55))
	return Maps (rgb, nrm, b.smooth - 0.06 * wall, 0.0)

def kit_nozzle ():
	return base_tubes ()

def kit_metal (seed=141):
	"""machined metal with a mill line every half metre"""
	b = base_metal ()
	u, v = grid ()
	step = line (v, 0.5, 0.004)
	rgb = b.rgb * (1 - 0.25 * step + 0.02 * noise (0.5, seed))[..., None]
	nrm = blend_normals (b.normal, normals (-0.0006 * ndimage.gaussian_filter (step, 1.0, mode='wrap')))
	return Maps (rgb, nrm, b.smooth - 0.2 * step, 1.0)

def kit_tiles (seed=151):
	"""black thermal tiles, 15.4 cm, rows offset: gaps with pale filler, a
	shade to each tile, a few newer ones"""
	u, v = grid ()
	p = T / 13
	row = np.floor (v / p)
	uo = u + (row % 2) * 0.5 * p
	col = np.floor (uo / p) % 13
	rng = np.random.default_rng (seed)
	tab = rng.random ((13, 13)); new = rng.random ((13, 13)) < 0.07
	rr, cc = (row % 13).astype (int), col.astype (int)
	shade = tab[rr, cc]; fresh = new[rr, cc].astype (float)
	gap = np.maximum (line (uo, p, 0.004), line (v, p, 0.004))
	edge = np.maximum (line (uo, p, 0.02), line (v, p, 0.02))
	d = detail ('Plaster003', 4)
	base = 0.022 * (1 + 0.5 * (shade - 0.5)) * (1 + 0.6 * (d - 1)) + 0.03 * fresh
	rgb = np.stack ([base, base, base * 1.04], -1)
	rgb = rgb * (1 - gap[..., None]) + np.array ([0.16, 0.15, 0.14]) * gap[..., None] * 0.6
	rgb += 0.012 * (edge * (1 - gap))[..., None]                       # chipped, paler edges
	h = -0.003 * ndimage.gaussian_filter (gap, 0.8, mode='wrap') + 0.0006 * (shade - 0.5) + 0.0004 * noise (0.01, seed + 1)
	nrm = blend_normals (normals (h, 1.0), cc0_normal ('Plaster003', 4, 0.25))
	sm = 0.34 - 0.2 * gap + 0.1 * (shade - 0.5) - 0.1 * fresh
	return Maps (rgb, nrm, sm, 0.0)

def kit_blanket (seed=161):
	"""quilted white insulation blanket: 25 cm pillows, stitch lines, a
	lacing seam per tile"""
	b = base_cloth (seed)
	u, v = grid ()
	q = 0.25
	pillow = np.abs (np.sin (math.pi * u / q)) ** 0.5 * np.abs (np.sin (math.pi * v / q)) ** 0.5
	stitch = np.maximum (line (u, q, 0.006), line (v, q, 0.006))
	thread = stitch * ((np.floor ((u + v) / 0.012) % 2) * 0.5 + 0.5)
	wr = noise (0.07, seed + 1) * (1 - pillow) + 0.5 * noise (0.2, seed + 2)
	rgb = b.rgb * (0.90 + 0.10 * pillow - 0.16 * thread + 0.02 * wr)[..., None]
	h = 0.010 * pillow + 0.0015 * wr - 0.002 * stitch
	nrm = blend_normals (b.normal, normals (h, 0.8))
	return Maps (rgb, nrm, b.smooth, 0.0)

def kit_composite (seed=171):
	"""dark composite panels: the weave under clear coat, a panel joint and
	a fastener row per metre"""
	b = base_composite (seed)
	u, v = grid ()
	joint = np.maximum (line (u, 1.0, 0.004), line (v, 1.0, 0.004))
	fast = np.maximum (dots (u, v, 0.125, 1.0, 0.005, 0, 0.03), dots (u, v, 1.0, 0.125, 0.005, 0.03, 0))
	rgb = b.rgb * (1 - 0.6 * joint)[..., None]
	rgb = rgb * (1 - fast[..., None]) + np.array ([0.35, 0.35, 0.36]) * fast[..., None]
	h = -0.001 * ndimage.gaussian_filter (joint, 1.0, mode='wrap') - 0.0005 * ndimage.gaussian_filter (fast, 1.0, mode='wrap')
	nrm = blend_normals (b.normal, normals (h, 1.0))
	metal = fast
	return Maps (rgb, nrm, b.smooth - 0.3 * joint, metal)


# ----------------------------------------------------------------------
# the decal sheet

def _flag (name, w, h):
	im = Image.new ('RGB', (w, h), (255, 255, 255))
	d = ImageDraw.Draw (im)
	if name == 'us':
		red, blue = (178, 34, 52), (60, 59, 110)
		for i in range (13):
			if i % 2 == 0: d.rectangle ([0, round (i * h / 13), w, round ((i + 1) * h / 13) - 1], fill=red)
		cw, ch = round (w * 0.4), round (h * 7 / 13)
		d.rectangle ([0, 0, cw - 1, ch - 1], fill=blue)
		for r in range (9):
			n = 6 if r % 2 == 0 else 5
			for k in range (n):
				cx = (k + 0.5 + (0 if r % 2 == 0 else 0.5)) * cw / 6
				cy = (r + 1) * ch / 10
				_star (d, cx, cy, ch * 0.055, (255, 255, 255))
	elif name == 'jp':
		d.ellipse ([w / 2 - h * 0.3, h * 0.2, w / 2 + h * 0.3, h * 0.8], fill=(188, 0, 45))
	elif name in ('de', 'fr', 'it'):
		cols = {'de': [(0, 0, 0), (221, 0, 0), (255, 206, 0)], 'fr': [(0, 85, 164), (255, 255, 255), (239, 65, 53)],
			'it': [(0, 146, 70), (255, 255, 255), (206, 43, 55)]}[name]
		for i, c in enumerate (cols):
			if name == 'de': d.rectangle ([0, round (i * h / 3), w, round ((i + 1) * h / 3) - 1], fill=c)
			else: d.rectangle ([round (i * w / 3), 0, round ((i + 1) * w / 3) - 1, h], fill=c)
	elif name == 'gb':
		blue, red = (1, 33, 105), (200, 16, 46)
		d.rectangle ([0, 0, w, h], fill=blue)
		t = h * 0.1
		for a, b in (((0, 0), (w, h)), ((0, h), (w, 0))):
			d.line ([a, b], fill=(255, 255, 255), width=round (2 * t))
			d.line ([a, b], fill=red, width=round (0.67 * t))
		d.rectangle ([0, h / 2 - t * 1.67, w, h / 2 + t * 1.67], fill=(255, 255, 255))
		d.rectangle ([w / 2 - t * 1.67, 0, w / 2 + t * 1.67, h], fill=(255, 255, 255))
		d.rectangle ([0, h / 2 - t, w, h / 2 + t], fill=red)
		d.rectangle ([w / 2 - t, 0, w / 2 + t, h], fill=red)
	elif name == 'in':
		d.rectangle ([0, 0, w, round (h / 3) - 1], fill=(255, 153, 51))
		d.rectangle ([0, round (2 * h / 3), w, h], fill=(19, 136, 8))
		r = h * 0.14; navy = (0, 0, 128)
		d.ellipse ([w / 2 - r, h / 2 - r, w / 2 + r, h / 2 + r], outline=navy, width=max (2, round (r * 0.12)))
		for k in range (24):
			a = math.pi * k / 12
			d.line ([(w / 2, h / 2), (w / 2 + r * math.cos (a), h / 2 + r * math.sin (a))], fill=navy, width=1)
	return im

def _star (d, cx, cy, r, col):
	pts = []
	for k in range (10):
		a = -math.pi / 2 + math.pi * k / 5
		rr = r if k % 2 == 0 else r * 0.382
		pts.append ((cx + rr * math.cos (a), cy + rr * math.sin (a)))
	d.polygon (pts, fill=col)

def _text (s, w, h, ink):
	"""stencil lettering filling w x h: (rgb, alpha)"""
	S = 4
	im = Image.new ('L', (w * S, h * S), 0)
	d = ImageDraw.Draw (im)
	size = h * S
	while True:
		f = ImageFont.truetype (FONT, size)
		bb = d.textbbox ((0, 0), s, font=f)
		if bb[2] - bb[0] <= w * S * 0.94 and bb[3] - bb[1] <= h * S * 0.80: break
		size -= 4
	x = (w * S - (bb[2] - bb[0])) / 2 - bb[0]; y = (h * S - (bb[3] - bb[1])) / 2 - bb[1]
	d.text ((x, y), s, font=f, fill=255)
	# (stencil bridges: thin gaps through every letter, at its middle)
	xa = x + bb[0]
	for ch_i, ch in enumerate (s):
		if ch == ' ': continue
		cb = d.textbbox ((x, y), s[:ch_i + 1], font=f); pb = d.textbbox ((x, y), s[:ch_i], font=f) if ch_i else (xa, 0, xa, 0)
		cx = (max (pb[2], xa) + cb[2]) / 2
		g = max (2, size // 22)
		d.rectangle ([cx - g / 2, 0, cx + g / 2, h * S], fill=0)
	a = np.asarray (im.resize ((w, h), Image.LANCZOS), dtype=np.float64) / 255.0
	rgb = np.ones ((h, w, 3)) * np.array (ink)[None, None, :]
	return rgb, a

def _arrow (w, h, ink):
	S = 4
	im = Image.new ('L', (w * S, h * S), 0)
	d = ImageDraw.Draw (im)
	W, H = w * S, h * S
	d.polygon ([(W * 0.04, H * 0.34), (W * 0.62, H * 0.34), (W * 0.62, H * 0.08), (W * 0.96, H * 0.5), (W * 0.62, H * 0.92), (W * 0.62, H * 0.66), (W * 0.04, H * 0.66)], fill=255)
	a = np.asarray (im.resize ((w, h), Image.LANCZOS), dtype=np.float64) / 255.0
	return np.ones ((h, w, 3)) * np.array (ink)[None, None, :], a

def _pnoise (w, h, scale_px, seed, wrap_u=True):
	"""noise on a w x h rectangle (periodic), features scale_px"""
	rng = np.random.default_rng (seed)
	f = np.fft.fft2 (rng.standard_normal ((h, w)))
	ky, kx = np.fft.fftfreq (h)[:, None], np.fft.fftfreq (w)[None, :]
	f *= np.exp (-0.5 * ((kx ** 2 + ky ** 2) * (scale_px * 2.2) ** 2))
	a = np.real (np.fft.ifft2 (f))
	return (a - a.mean ()) / (a.std () + 1e-12)

def decals (work, out, dds=True):
	W, H = kd.DECAL_SIZE
	rgb = np.zeros ((H, W, 3)); alpha = np.zeros ((H, W)); have = np.zeros ((H, W), bool)
	def put (name, c, a):
		x, y, w, h = kd.DECALS[name]
		rgb[y:y + h, x:x + w] = c; alpha[y:y + h, x:x + w] = a; have[y:y + h, x:x + w] = True
	wear_seed = 500
	def worn (a, seed, amount=0.25):
		"""paint a little worn"""
		h, w = a.shape   # (a fine, even speckle only: blotchy wear reads as dirt on the lens)
		n = _pnoise (w, h, 1.2, seed)
		return a * np.clip (1.0 - 0.4 * amount * np.clip (n - 1.2, 0, 1.5), 0.0, 1.0) * 0.97
	for i, f in enumerate (('us', 'jp', 'de', 'fr', 'it', 'gb', 'in')):
		x, y, w, h = kd.DECALS['flag_' + f]
		c = srgb_to_lin (np.asarray (_flag (f, w, h), dtype=np.float64) / 255.0) * 0.82
		a = np.ones ((h, w))
		put ('flag_' + f, c, worn (a, wear_seed + 10 * i, 0.15))
	black, white = (0.012, 0.012, 0.014), (0.80, 0.80, 0.78)
	for i, (name, s) in enumerate ((('txt_lox', 'LOX'), ('txt_rp1', 'RP-1'), ('txt_lh2', 'LH2'), ('txt_vent', 'VENT'), ('txt_nostep', 'NO STEP'),
			('txt_caution', 'CAUTION'), ('txt_fill', 'FILL'), ('txt_drain', 'DRAIN'), ('txt_hatch', 'HATCH'), ('txt_dock', 'DOCK'))):
		x, y, w, h = kd.DECALS[name]
		c, a = _text (s, w, h, black)
		put (name, c, worn (a, wear_seed + 100 + 10 * i))
	# the rescue arrow: black lettering on a yellow arrow
	x, y, w, h = kd.DECALS['txt_rescue']
	c, a = _arrow (w, h, (0.80, 0.56, 0.02))
	tc, ta = _text ('RESCUE', int (w * 0.52), int (h * 0.26), black)
	ty, tx = int (h * 0.37), int (w * 0.07)
	sub = c[ty:ty + ta.shape[0], tx:tx + ta.shape[1]]
	c[ty:ty + ta.shape[0], tx:tx + ta.shape[1]] = sub * (1 - ta[..., None]) + tc * ta[..., None]
	put ('txt_rescue', c, worn (a, wear_seed + 300, 0.12))
	for name, ink in (('arrow', black), ('arrow_w', white)):
		x, y, w, h = kd.DECALS[name]
		c, a = _arrow (w, h, ink)
		put (name, c, worn (a, wear_seed + 320))
	for name, ink in (('black', black), ('red', (0.55, 0.03, 0.03)), ('white', white), ('grey', (0.18, 0.18, 0.19))):
		x, y, w, h = kd.DECALS[name]
		put (name, np.ones ((h, w, 3)) * np.array (ink), np.full ((h, w), 0.97))
	# hazard stripes, tileable along u: 45 degree bands of 64 px
	x, y, w, h = kd.DECALS['hazard']
	uu, vv = np.meshgrid (np.arange (w), np.arange (h))
	band = ((uu + vv) // 64) % 2
	c = np.where (band[..., None] == 0, np.array ((0.80, 0.56, 0.02)), np.array (black))
	put ('hazard', c, worn (np.ones ((h, w)), wear_seed + 340, 0.2))
	x, y, w, h = kd.DECALS['checker']
	uu, vv = np.meshgrid (np.arange (w), np.arange (h))
	ch = ((uu // (w // 4)) + (vv // (h // 2))) % 2
	put ('checker', np.where (ch[..., None] == 0, np.array (black), np.array (white)), np.full ((h, w), 0.97))
	# soot and frost: bands that wrap around a part, streaks, a stain
	def band (name, seed, ink, top_ragged, strength):
		x, y, w, h = kd.DECALS[name]
		v = (np.arange (h) + 0.5)[:, None] / h * np.ones ((1, w))
		if not top_ragged: v = 1 - v                 # v: 0 at the ragged edge, 1 at the solid one
		rag = _pnoise (w, h, 26.0, seed)[0:1, :] * 0.16 + _pnoise (w, h, 7.0, seed + 1)[0:1, :] * 0.05
		streaks = _pnoise (w, 8, 3.0, seed + 2)[0:1, :] * 0.5 + 0.5
		a = np.clip ((v - 0.30 - rag) / 0.55, 0, 1) ** 1.3
		a = a * (0.75 + 0.25 * streaks) * (0.85 + 0.15 * _pnoise (w, h, 5.0, seed + 3))
		a = np.clip (a * strength, 0, 1)
		edge = np.minimum (np.arange (h)[:, None], h - 1 - np.arange (h)[:, None]) / 6.0
		if top_ragged: a = np.where (np.arange (h)[:, None] < 6, a * np.clip (np.arange (h)[:, None] / 6.0, 0, 1), a)
		else: a = np.where (np.arange (h)[:, None] > h - 7, a * np.clip ((h - 1 - np.arange (h)[:, None]) / 6.0, 0, 1), a)
		put (name, np.ones ((h, w, 3)) * np.array (ink), a)
	band ('soot_band', 600, (0.010, 0.009, 0.008), True, 0.92)
	band ('frost_band', 620, (0.86, 0.90, 0.93), False, 0.85)
	def streak (name, seed, ink, strength):
		x, y, w, h = kd.DECALS[name]
		u = ((np.arange (w) + 0.5) / w)[None, :] * 2 - 1
		v = ((np.arange (h) + 0.5) / h)[:, None]
		n = _pnoise (w, h, 9.0, seed)[0:1, :] * 0.6
		prof = np.clip (1 - (np.abs (u) * (1.15 + 0.8 * v)) ** 2, 0, 1)
		a = prof * np.clip (1 - v, 0, 1) ** 0.8 * np.clip (v / 0.05, 0, 1) * (0.7 + 0.3 * np.clip (n + 0.5, 0, 1))
		a *= 0.9 + 0.1 * _pnoise (w, h, 4.0, seed + 1)
		put (name, np.ones ((h, w, 3)) * np.array (ink), np.clip (a * strength, 0, 1))
	streak ('soot_streak', 640, (0.012, 0.010, 0.009), 0.85)
	streak ('frost_streak', 660, (0.86, 0.90, 0.93), 0.8)
	x, y, w, h = kd.DECALS['stain']
	uu, vv = np.meshgrid ((np.arange (w) + 0.5) / w * 2 - 1, (np.arange (h) + 0.5) / h * 2 - 1)
	r = np.hypot (uu, vv) + 0.12 * _pnoise (w, h, 20.0, 680)
	put ('stain', np.ones ((h, w, 3)) * np.array ((0.05, 0.04, 0.03)), np.clip ((0.85 - r) / 0.5, 0, 1) * 0.5 * (0.8 + 0.2 * _pnoise (w, h, 4.0, 681)))
	x, y, w, h = kd.DECALS['scorch']
	uu, vv = np.meshgrid ((np.arange (w) + 0.5) / w * 2 - 1, (np.arange (h) + 0.5) / h)
	r = np.abs (uu) * (0.9 + 0.5 * vv) + 0.10 * _pnoise (w, h, 16.0, 690)
	a = np.clip ((0.9 - r) / 0.5, 0, 1) * np.clip ((1 - vv) / 0.6, 0, 1) * np.clip (vv / 0.04, 0, 1)
	put ('scorch', np.ones ((h, w, 3)) * np.array ((0.02, 0.015, 0.012)), a * 0.8)
	# (colour under clear texels: the nearest mark's, so mip maps do not darken edges)
	idx = ndimage.distance_transform_edt (~(have & (alpha > 0.02)), return_distances=False, return_indices=True)
	rgb = rgb[idx[0], idx[1]]
	d = os.path.join (work, 'mat')
	os.makedirs (d, exist_ok=True)
	img = np.concatenate ([lin_to_srgb (np.clip (rgb, 0, 1)), np.clip (alpha, 0, 1)[..., None]], -1)
	_save (os.path.join (d, 'kit_decals.png'), img)
	if dds and out:
		import ddsenc
		os.makedirs (out, exist_ok=True)
		ddsenc.convert (os.path.join (d, 'kit_decals.png'), os.path.join (out, 'kit_decals.dds'), 'color')
	print ('kit_decals')


def main ():
	global _src
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('--src', required=True); ap.add_argument ('--work', required=True)
	ap.add_argument ('--out', default=os.path.join (ROOT, 'Textures', 'Kit', kd.KIT))
	ap.add_argument ('--only'); ap.add_argument ('--no-dds', action='store_true')
	a = ap.parse_args ()
	_src = a.src
	g = globals ()
	for name in kd.BASES + kd.MATERIALS:
		if a.only and a.only != name: continue
		write (name, g[name] (), a.work, a.out, dds=(name in kd.MATERIALS) and not a.no_dds)
	if not a.only or a.only == 'kit_decals': decals (a.work, a.out, dds=not a.no_dds)
	if not a.only:
		import json
		with open (os.path.join (a.work, 'mat', 'heights.json'), 'w') as f: json.dump (HEIGHTS, f, indent=1, sort_keys=True)

if __name__ == '__main__':
	main ()
