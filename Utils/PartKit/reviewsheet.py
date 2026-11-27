#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A look-review sheet (design 5, 2.3.7): a part's pictures from the game
beside photographs of the same kind of real hardware, with captions.

    reviewsheet.py <spec.json> <out.jpg>

spec: {"title": ..., "note": ..., "width": 2400, "rows": [{"label": "In the game", "height": 560,
        "images": [{"file": ..., "caption": ..., "crop": [x0, y0, x1, y1] (fractions, optional)}]}]}
File paths are relative to the spec. Needs Pillow (the asset environment).
"""

import json, os, sys
from PIL import Image, ImageDraw, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FONTB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'

def main ():
	spec_path, out = sys.argv[1], sys.argv[2]
	with open (spec_path) as f: spec = json.load (f)
	base = os.path.dirname (os.path.abspath (spec_path))
	W = spec.get ('width', 2400)
	pad, gap = 28, 12
	ft, fl, fc = ImageFont.truetype (FONTB, 40), ImageFont.truetype (FONTB, 24), ImageFont.truetype (FONT, 19)
	rows = []
	for row in spec['rows']:
		h = row.get ('height', 560)
		ims = []
		for i in row['images']:
			im = Image.open (os.path.join (base, i['file'])).convert ('RGB')
			if 'crop' in i:
				x0, y0, x1, y1 = i['crop']
				im = im.crop ((int (x0 * im.width), int (y0 * im.height), int (x1 * im.width), int (y1 * im.height)))
			ims.append ((im, i.get ('caption', '')))
		# scale the row to the sheet's width at one height
		total = sum (im.width * h / im.height for im, _ in ims) + gap * (len (ims) - 1)
		s = min (1.0, (W - 2 * pad) / total)
		rows.append ((row.get ('label', ''), [(im.resize ((max (1, int (im.width * h * s / im.height)), max (1, int (h * s))), Image.LANCZOS), c) for im, c in ims]))
	H = pad + 60 + (34 if spec.get ('note') else 0)
	for label, ims in rows: H += 40 + max (im.height for im, _ in ims) + 30 + gap
	sheet = Image.new ('RGB', (W, H + pad), (24, 26, 30))
	d = ImageDraw.Draw (sheet)
	d.text ((pad, pad), spec['title'], font=ft, fill=(240, 240, 240))
	y = pad + 60
	if spec.get ('note'):
		d.text ((pad, y), spec['note'], font=fc, fill=(190, 195, 200)); y += 34
	for label, ims in rows:
		d.text ((pad, y), label, font=fl, fill=(255, 200, 90)); y += 40
		x = pad
		hmax = max (im.height for im, _ in ims)
		for im, cap in ims:
			sheet.paste (im, (x, y))
			d.text ((x, y + im.height + 5), cap, font=fc, fill=(200, 205, 210))
			x += im.width + gap
		y += hmax + 30 + gap
	sheet.save (out, quality=90)
	print (out, sheet.size)

if __name__ == '__main__':
	main ()
