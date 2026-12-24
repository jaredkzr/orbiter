#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints dgvl_comfort: the meals' labels (alpha), and the blanks the ship draws over (dgvl_photo, dgvl_audio, dgvl_camera). Outside
Blender: out/assetvenv/bin/python dgv_comfort_paint.py <work dir> <Textures dir>"""

import os, subprocess, sys
from PIL import Image, ImageDraw
import dgv_panel_paint as P
W, H = 1536, 760
def main ():
	work, tex = sys.argv[1:3]; os.makedirs (work, exist_ok=True); im = Image.new ('RGBA', (W, H), (240, 238, 230, 0)); q = ImageDraw.Draw (im); ink = (240, 238, 230, 255)
	for i, (a, b, n) in enumerate ((('CHICKEN', 'WITH RICE', '01'), ('VEGETABLE', 'CURRY', '02'), ('OATS WITH', 'BERRIES', '03'))):
		x = i * 512 + 256; t = lambda y, s, z, bold=True: q.text ((x, y), s, font=P.font (z, bold, 1), fill=ink, anchor='mm')
		t (74, 'MEAL ' + n, 44); q.line ([x - 200, 118, x + 200, 118], fill=ink, width=6); t (210, a, 70); t (300, b, 70); q.line ([x - 200, 372, x + 200, 372], fill=ink, width=4); t (430, 'WARM TO 65 °C', 42, False); t (490, 'KEEP THE LID SHUT', 38, False)
		for k in range (46): w = (3, 6, 4, 9)[(k * 7 + i * 5) % 4]; q.rectangle ([x - 190 + k * 8.3, 570, x - 190 + k * 8.3 + w * .7, 668], fill=ink)
		t (706, 'DGV-501', 34, False)
	out = [('dgvl_comfort', im.resize ((1024, 512), Image.LANCZOS))] + [(n, Image.new ('RGB', (16, 16), c)) for n, c in (('dgvl_photo', (232, 231, 226)), ('dgvl_audio', (4, 4, 5)), ('dgvl_camera', (4, 4, 5)))]
	for n, i in out: p = os.path.join (work, n + '.png'); i.save (p); subprocess.run ([sys.executable, P.ENC, p, os.path.join (tex, 'DeltaGliderV', n + '.dds'), 'color'], check=True, stdout=subprocess.DEVNULL)
if __name__ == '__main__': main ()
