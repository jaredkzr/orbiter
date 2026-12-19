# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's markings sheet: paint/decals.png (RGBA) and paint/decals.json (each marking's
rectangle on it). build.py lays the markings on the hull as floating patches (see build.decals).

    out/assetvenv/bin/python Utils/VesselKit/DeltaGliderV/decals.py

The sheet is a source like the other painted layers: it can be redrawn by hand; this script only gives
the first version. A registration, the ship's name, hazard and servicing stencils; no agency insignia.
Lettering: DejaVu Sans Condensed Bold (a tool only; its licence allows any use of the rendered text)."""

import json, math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname (os.path.abspath (__file__))
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf'
SIZE = 1024
INK = (24, 25, 28, 255); RED = (176, 30, 24, 255); YEL = (232, 186, 28, 255); WHITE = (236, 236, 232, 255)

def text (s, h, fill=INK, pad=4, box=None, lines=None):
	"""one or more lines of lettering, h px high each"""
	f = ImageFont.truetype (FONT, h)
	lines = lines or [s]
	ws = [f.getbbox (l)[2] for l in lines]
	W = max (ws) + 2 * pad; Hh = int (len (lines) * h * 1.18) + 2 * pad
	im = Image.new ('RGBA', (W, Hh), box or (0, 0, 0, 0)); d = ImageDraw.Draw (im)
	for i, l in enumerate (lines): d.text ((pad, pad + int (i * h * 1.18) - f.getbbox (l)[1] * 0 ), l, font=f, fill=fill)
	return im

def trefoil (n):
	"""the radiation warning sign: a black trefoil on a yellow triangle with a black border"""
	S = 4; N = n * S
	im = Image.new ('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw (im)
	tri = [(N * 0.5, N * 0.04), (N * 0.97, N * 0.9), (N * 0.03, N * 0.9)]
	d.polygon (tri, fill=INK)
	c = (N * 0.5, N * 0.61)
	inner = [(c[0] + (x - c[0]) * 0.86, c[1] + (y - c[1]) * 0.86) for x, y in tri]
	d.polygon (inner, fill=YEL)
	R = N * 0.2
	for a in (30, 150, 270):
		d.pieslice ((c[0] - R, c[1] - R, c[0] + R, c[1] + R), a - 30, a + 30, fill=INK)
	r = R * 0.3
	d.ellipse ((c[0] - r, c[1] - r, c[0] + r, c[1] + r), fill=YEL)
	r = R * 0.2
	d.ellipse ((c[0] - r, c[1] - r, c[0] + r, c[1] + r), fill=INK)
	return im.resize ((n, n), Image.LANCZOS)

def arrow_box (label, h, lines=None):
	"""a yellow arrow plate with black lettering (rescue, cut-here marks)"""
	t = text (label, h, INK, 6, lines=lines)
	W = t.width + h * 2; Hh = t.height + 8
	im = Image.new ('RGBA', (W, Hh), (0, 0, 0, 0)); d = ImageDraw.Draw (im)
	d.polygon ([(0, 0), (W - h * 1.2, 0), (W - 1, Hh / 2), (W - h * 1.2, Hh - 1), (0, Hh - 1)], fill=YEL, outline=INK)
	im.alpha_composite (t, (4, 4))
	return im

def hatched (w, h):
	"""a hazard band: black and yellow"""
	im = Image.new ('RGBA', (w, h), YEL); d = ImageDraw.Draw (im)
	for x in range (-h, w + h, h): d.polygon ([(x, h), (x + h // 2, h), (x + h + h // 2, 0), (x + h, 0)], fill=INK)
	return im

def plate (lines, h):
	"""a data plate: small black lettering on bare metal"""
	t = text ('', h, INK, 6, lines=lines)
	im = Image.new ('RGBA', t.size, (188, 190, 194, 255)); im.alpha_composite (t)
	ImageDraw.Draw (im).rectangle ((0, 0, im.width - 1, im.height - 1), outline=INK)
	return im

def sheet ():
	items = {
		'reg': text ('DGV-501', 150),
		'reg_small': text ('DGV-501', 56),
		'name': text ('DELTAGLIDER V', 60),
		'trefoil': trefoil (200),
		'reactor': text ('', 34, RED, lines=['CAUTION  REACTOR', 'KEEP CLEAR 50 m', 'WHEN CRITICAL']),
		'rescue': arrow_box ('RESCUE', 44),
		'cuthere': text ('', 26, RED, lines=['EMERGENCY HATCH', 'RELEASE INSIDE RING']),
		'nostep': text ('NO STEP', 34, RED),
		'hotgas': text ('', 30, RED, lines=['DANGER', 'HOT HYDROGEN EXHAUST']),
		'rcswarn': text ('', 26, RED, lines=['THRUSTER', 'KEEP CLEAR']),
		'lh2': text ('', 30, INK, lines=['LH2 FILL / DRAIN', 'GROUND BEFORE CONNECTING']),
		'ground': text ('GROUND HERE', 26, INK),
		'jack': text ('JACK POINT', 26, INK),
		'hazard': hatched (384, 32),
		'plate': plate (['DELTAGLIDER V', 'S/N 501   MFD 2031', 'MTOM 26 000 kg', 'REACTORS 2 x BNTR-40'], 20),
		'dockmark': text ('', 26, INK, lines=['DOCKING PORT', 'IDSS  800 mm']),
		'radnostep': text ('', 30, RED, lines=['RADIATOR', 'NO STEP  NO HANDHOLD']),
	}
	im = Image.new ('RGBA', (SIZE, SIZE), (0, 0, 0, 0))
	rects = {}; x = y = 4; rowh = 0
	for k in items:
		t = items[k]
		if x + t.width + 4 > SIZE: x = 4; y += rowh + 8; rowh = 0
		im.alpha_composite (t, (x, y)); rects[k] = [x, y, t.width, t.height]
		x += t.width + 8; rowh = max (rowh, t.height)
	assert y + rowh < SIZE
	# (colour under the transparent texels: the ink's, so that filtering leaves no pale fringe)
	a = np.array (im)
	from scipy import ndimage
	solid = a[..., 3] > 8
	_, (iy, ix) = ndimage.distance_transform_edt (~solid, return_indices=True)
	a[..., :3] = a[iy, ix, :3]
	return Image.fromarray (a), rects

if __name__ == '__main__':
	im, rects = sheet ()
	P = os.path.join (HERE, 'paint'); os.makedirs (P, exist_ok=True)
	im.save (os.path.join (P, 'decals.png'), optimize=True)
	with open (os.path.join (P, 'decals.json'), 'w', newline='\n') as f:
		json.dump ({'size': SIZE, 'rects': rects}, f, indent=1, sort_keys=True); f.write ('\n')
	print ('DECALS', os.path.join (P, 'decals.png'), len (rects), 'markings')
