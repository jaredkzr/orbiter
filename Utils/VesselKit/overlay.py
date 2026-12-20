# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A hull's silhouette laid over the concept's turnaround sheet (shape checks while a hull is built).

    python3 Utils/VesselKit/overlay.py <mesh.msh> <sheet.png> <fit.json> <out.png>

fit.json: per view (front, side, back, top): the sheet's crop box, the ground line's row, the column of a
reference point and that point's model coordinate, pixels per metre."""

import json, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert (0, __file__.rsplit ('/', 1)[0])
import preview as pv

def main ():
	mesh, sheet, fitp, out = sys.argv[1:5]
	T, C = pv.load (mesh)
	fit = json.load (open (fitp))
	art = Image.open (sheet).convert ('RGB')
	tiles = []
	for view, f in fit.items ():
		x0, y0, x1, y1 = f['crop']
		base = art.crop ((x0, y0, x1, y1)).resize (((x1 - x0) * 2, (y1 - y0) * 2), Image.LANCZOS)
		lay = Image.new ('RGBA', base.size, (0, 0, 0, 0)); d = ImageDraw.Draw (lay)
		s = f['ppm'] * 2
		def P (p):
			if view == 'side': u, v = -p[2], p[1]    # (nose to the left)
			elif view == 'front': u, v = p[0] * -1, p[1]   # (seen from ahead: the ship's right on the picture's left)
			elif view == 'top': u, v = p[0], p[2]          # (plan view, nose up: ground / groundY are a row and its z)
			else: u, v = p[0], p[1]
			return ((f['refCol'] - x0) * 2 + (u - f['refU']) * s, (f['ground'] - y0) * 2 - (v - f['groundY']) * s)
		for t in T:
			d.polygon ([P (p) for p in t], fill=(255, 0, 0, 40))
		outline = Image.new ('L', base.size, 0); od = ImageDraw.Draw (outline)
		for t in T: od.polygon ([P (p) for p in t], fill=255)
		o = np.array (outline) > 0
		edge = o ^ np.roll (o, 1, 0) | o ^ np.roll (o, 1, 1)
		img = Image.alpha_composite (base.convert ('RGBA'), lay)
		a = np.array (img); a[edge] = (220, 0, 0, 255)
		tiles.append (Image.fromarray (a).convert ('RGB'))
	W = sum (t.width for t in tiles) + 10 * (len (tiles) - 1); H = max (t.height for t in tiles)
	o = Image.new ('RGB', (W, H), (255, 255, 255)); x = 0
	for t in tiles: o.paste (t, (x, 0)); x += t.width + 10
	o.save (out); print (out)

if __name__ == '__main__':
	main ()
