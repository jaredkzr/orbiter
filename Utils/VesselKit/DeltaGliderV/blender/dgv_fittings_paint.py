#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the fittings' lettering (outside Blender): out/assetvenv/bin/python dgv_fittings_paint.py <work dir> <Textures dir>

dgvl_fit: the seat panel's legends (alpha); dgvl_knee: the kneeboard's page before the ship has written on it (DgvKnee)."""

import os, subprocess, sys
from PIL import Image, ImageDraw
import dgv_panel_paint as P
K, W, H = 9000, 1024, 1024          # texels a metre (the panel: 0.112 x 0.084 m on 1024 x 768)
def main ():
	work, tex = sys.argv[1:3]; os.makedirs (work, exist_ok=True); im = Image.new ('RGBA', (2 * W, 2 * H), (226, 228, 230, 0)); q = ImageDraw.Draw (im); s = 2 * W / .112; X = lambda x: W + x * s; Y = lambda y: 768 - y * s; ink = (228, 230, 232, 255)
	t = lambda x, y, l, z: q.text ((X (x), Y (y)), l, font=P.font (z, True, 2), fill=ink, anchor='mm')
	t (0, .0372, 'SEAT', 38); [q.line ([X (a), Y (.0372), X (b), Y (.0372)], fill=ink, width=5) for a, b in ((-.047, -.009), (.009, .047))]
	for x, a, b, l in ((-.034, 'FWD', 'AFT', 'SLIDE'), (0, 'UP', 'DOWN', 'HEIGHT'), (.034, 'UPRIGHT', 'BACK', 'RECLINE')): t (x, .0285, a, 25); t (x, -.0195, b, 25); t (x, -.0250, l, 0) if 0 else None
	for x, l in ((-.034, 'SLIDE'), (.034, 'RECLINE')): t (x, -.0285, l, 30)
	t (0, -.0245, 'HEIGHT', 30); t (.0225, -.0362, 'NEUTRAL', 24)
	p = os.path.join (work, 'dgvl_fit.png'); im.resize ((W, H), Image.LANCZOS).save (p); k = os.path.join (work, 'dgvl_knee.png'); Image.new ('RGB', (16, 16), (236, 231, 214)).save (k)
	for f in (p, k): subprocess.run ([sys.executable, P.ENC, f, os.path.join (tex, 'DeltaGliderV', os.path.basename (f)[:-4] + '.dds'), 'color'], check=True, stdout=subprocess.DEVNULL)
if __name__ == '__main__': main ()
