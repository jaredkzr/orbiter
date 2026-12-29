#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
Water mask tiles with the rivers ground.py found: loose tiles that come
before the archive's (Textures/<planet>/Mask/<level>/<ilat>/<ilng>.dds).

    masktiles.py <Orbiter data root> <planet> <ground file> <output Mask folder>
"""
import os, struct, sys, zlib
import numpy as np
from hotspots import Tree
LEVEL = 13
root, planet, src, out = sys.argv[1:5]
tree = Tree ('%s/%s/Archive/Mask.tree' % (root, planet)); d = open (src, 'rb').read (); at = 8; n = struct.unpack ('<i', d[4:8])[0]; tiles = {}
D = 180.0 / (1 << (LEVEL - 4))
for _ in range (n):
	top, left, dla, dlo, w, h, sz = struct.unpack ('<dddd3i', d[at:at + 44]); at += 44
	a = (np.frombuffer (zlib.decompress (d[at:at + sz]), np.uint8).reshape (h, w) & 1).astype (float); at += sz
	for i in range (int ((90 - top) / D), int ((90 - top + h * dla) / D) + 1):
		for j in range (int ((left + 180) / D), int ((left + w * dlo + 180) / D) + 1):
			la = 90 - (i + (np.arange (512) + 0.5) / 512) * D; lo = -180 + (j + (np.arange (512) + 0.5) / 512) * D
			v, u = (top - la) / dla - 0.5, (lo - left) / dlo - 0.5; ok = np.outer ((v >= 0) & (v < h - 1), (u >= 0) & (u < w - 1))
			y, x = np.clip (v, 0, h - 1.001), np.clip (u, 0, w - 1.001); y0, x0 = y.astype (int), x.astype (int); fy, fx = (y - y0)[:, None], (x - x0)[None]
			g = lambda p, q: a[np.ix_ (np.minimum (y0 + p, h - 1), np.minimum (x0 + q, w - 1))]
			W = ((g (0, 0) * (1 - fx) + g (0, 1) * fx) * (1 - fy) + (g (1, 0) * (1 - fx) + g (1, 1) * fx) * fy > 0.5) & ok
			if W.any (): tiles[i, j] = tiles.get ((i, j), False) | W
os.makedirs ('%s/04' % out, exist_ok=True)
for (i, j), W in tiles.items ():
	k = tree.idx (LEVEL, i, j)
	if k == 0xffffffff: continue
	raw = bytearray (tree.read (k)); b = np.frombuffer (bytes (raw[128:128 + 131072]), np.uint8).reshape (128, 128, 8).copy ()
	wb = W.reshape (128, 4, 128, 4).transpose (0, 2, 1, 3); c = 0
	for y, x in np.argwhere (wb.any ((2, 3))):
		q = b[y, x]; c0, c1 = int (q[0]) | int (q[1]) << 8, int (q[2]) | int (q[3]) << 8; ix = struct.unpack ('<I', q[4:].tobytes ())[0]
		new = 0
		for t in range (16):
			s = ix >> (2 * t) & 3; e = (c0, c1)[s] if s < 2 else (c0 if c0 > c1 and s == 2 else c1)
			if c0 <= c1 and s == 3 or wb[y, x, t // 4, t % 4]: z = 3 # (water: transparent)
			else: z = 1 if (e >> 11) > 1 else 0 # (lit or dark)
			new |= z << (2 * t)
		b[y, x] = np.frombuffer (struct.pack ('<HHI', 0, 0xffff, new), np.uint8); c += 1
	raw[128:128 + 131072] = b.tobytes (); p = '%s/%02d/%06d' % (out, LEVEL, i); os.makedirs (p, exist_ok=True); open ('%s/%06d.dds' % (p, j), 'wb').write (raw)
print (len (tiles), 'tiles')
