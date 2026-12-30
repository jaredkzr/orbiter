# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# Orbiter textures (DDS, with mip maps) from images (PNG, 8 or 16 bit),
# block-compressed with the rgbcx encoders of quicktex (Apache 2.0; a tool
# only, nothing of it is shipped). Run with the asset environment:
#   python3 -m venv out/assetvenv && out/assetvenv/bin/pip install quicktex numpy pillow
#   out/assetvenv/bin/python Utils/BlenderMsh/ddsenc.py <in.png> <out.dds> <kind>
# kinds (formats both clients read):
#   color   colour (sRGB): DXT1, or DXT5 if the image has alpha
#   fine    colour (sRGB), opaque: BC7, twice DXT1's size. For large plain surfaces close to the eye:
#           DXT1's 5:6:5 bits tint near greys green and purple in patches. The Vulkan client only
#   gray    a value in all channels, e.g. <tex>_rghn (smoothness) and
#           <tex>_metal (metalness), which the clients read from green: DXT1
#   normal  tangent-space normals (x: +u, y: +v, as the clients take them;
#           a Blender bake has y up: flip with --flip-y): ATI2 (BC5)
# Mip maps are made in linear light (colour) or renormalised (normals).

import sys, struct, argparse
import numpy as np
from PIL import Image
import quicktex
from quicktex.s3tc import bc1, bc3, bc5

def load (path):
	"""float RGBA in 0..1, top row first"""
	im = Image.open (path)
	if im.mode in ("I;16", "I;16B", "I"):
		a = np.asarray (im, dtype=np.float32) / 65535.0
		a = np.stack ([a, a, a, np.ones_like (a)], -1)
	else:
		a = np.asarray (im.convert ("RGBA"), dtype=np.float32) / 255.0
	return a

def srgb_to_lin (c): return np.where (c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def lin_to_srgb (c): return np.where (c <= 0.0031308, c * 12.92, 1.055 * np.power (np.clip (c, 0, None), 1 / 2.4) - 0.055)

def mips (img, kind):
	"""the mip chain down to 4 x 4 (sizes: powers of two)"""
	h, w = img.shape[:2]
	if w & (w - 1) or h & (h - 1): raise ValueError ("size %d x %d: not powers of two" % (w, h))
	work = img.copy ()
	if kind in ("color", "fine"): work[..., :3] = srgb_to_lin (work[..., :3])
	if kind == "normal": work[..., :2] = work[..., :2] * 2.0 - 1.0
	levels = [work]
	while min (levels[-1].shape[:2]) > 4:
		p = levels[-1]
		q = 0.25 * (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2])
		if kind == "normal":
			# (renormalised: the average of unit vectors is shorter)
			z = np.sqrt (np.clip (1.0 - (p[..., 0] ** 2 + p[..., 1] ** 2), 0, 1))
			zq = 0.25 * (z[0::2, 0::2] + z[1::2, 0::2] + z[0::2, 1::2] + z[1::2, 1::2])
			l = np.sqrt (q[..., 0] ** 2 + q[..., 1] ** 2 + zq ** 2) + 1e-8
			q[..., 0] /= l; q[..., 1] /= l
		levels.append (q)
	out = []
	for lv in levels:
		e = lv.copy ()
		if kind in ("color", "fine"): e[..., :3] = lin_to_srgb (e[..., :3])
		if kind == "normal": e[..., :2] = e[..., :2] * 0.5 + 0.5
		out.append (np.clip (e, 0, 1))
	return out

W4 = np.array ([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], np.float32) / 64

def bc7 (lv):
	"""BC7, mode 6 only: a line through the block's colours, 7 bits and a shared one per end, 16 steps along it"""
	if lv.shape[0] > 256: return b"".join (bc7 (lv[y:y + 256]) for y in range (0, lv.shape[0], 256))          # (in strips: memory)
	h, w = lv.shape[:2]; P = (lv[..., :3] * 255).reshape (h // 4, 4, w // 4, 4, 3).transpose (0, 2, 1, 3, 4).reshape (-1, 16, 3).astype (np.float32); n = len (P)
	m = P.mean (1, keepdims=True); d = P - m; ax = np.linalg.eigh (np.einsum ('nki,nkj->nij', d, d))[1][..., -1]
	t = np.einsum ('nki,ni->nk', d, ax); best = np.full (n, np.inf, np.float32); E = np.zeros ((n, 2, 3), int); I = np.zeros ((n, 16), int); PB = np.zeros ((n, 2), int)
	e = np.stack ([m[:, 0] + ax * t.min (1)[:, None], m[:, 0] + ax * t.max (1)[:, None]], 1)
	for go in range (3):
		for pb in ((1, 1), (0, 0), (0, 1), (1, 0)):          # (the ends' lowest bits, of all channels: the opaque alpha is 254 or 255)
			b = np.array (pb)[None, :, None]; q = np.clip (np.round ((e - b) / 2), 0, 127).astype (int); r = (q * 2 + b).astype (np.float32)
			pal = np.floor (r[:, :1] * (1 - W4[None, :, None]) + r[:, 1:] * W4[None, :, None] + .5); er = ((P[:, :, None] - pal[:, None]) ** 2).sum (-1)
			i = er.argmin (-1); s = np.take_along_axis (er, i[..., None], -1)[..., 0].sum (1); k = s < best; best[k] = s[k]; E[k] = q[k]; I[k] = i[k]; PB[k] = pb
		x = W4[I]; a, b_, c = ((1 - x) ** 2).sum (1), ((1 - x) * x).sum (1), (x * x).sum (1); D = a * c - b_ * b_; ok = D > 1e-3          # (the ends again, by least squares for the steps chosen)
		y0, y1 = np.einsum ('nk,nki->ni', 1 - x, P), np.einsum ('nk,nki->ni', x, P); D = np.where (ok, D, 1)[:, None]
		e = np.where (ok[:, None, None], np.stack ([(c[:, None] * y0 - b_[:, None] * y1) / D, (a[:, None] * y1 - b_[:, None] * y0) / D], 1), e)
	f = I[:, 0] > 7; I[f] = 15 - I[f]; E[f] = E[f][:, ::-1]; PB[f] = PB[f][:, ::-1]          # (the first step's top bit is 0)
	bits = np.zeros ((n, 128), np.uint8); at = 7; bits[:, 6] = 1
	def put (v, k):
		nonlocal at
		for j in range (k): bits[:, at + j] = (v >> j) & 1
		at += k
	for ch in range (3): put (E[:, 0, ch], 7); put (E[:, 1, ch], 7)
	put (np.full (n, 127), 7); put (np.full (n, 127), 7); put (PB[:, 0], 1); put (PB[:, 1], 1)
	for k in range (16): put (I[:, k], 3 if k == 0 else 4)
	return np.packbits (bits, axis=1, bitorder='little').tobytes ()

def encode (levels, fmt):
	data = []
	for lv in levels:
		h, w = lv.shape[:2]
		if fmt == "BC7": data.append (bc7 (lv)); continue
		raw = quicktex.RawTexture.frombytes (np.ascontiguousarray ((lv * 255.0 + 0.5).astype (np.uint8)).tobytes (), w, h)
		if fmt == "DXT1": enc = bc1.BC1Encoder (18, bc1.BC1Encoder.ColorMode.FourColor)
		elif fmt == "DXT5": enc = bc3.BC3Encoder (18)
		else: enc = bc5.BC5Encoder (0, 1)
		data.append (enc.encode (raw).tobytes ())
	return data

def write (path, w, h, fmt, data):
	DDSD = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000   # caps, height, width, pixel format, mip count, linear size
	hdr = struct.pack ("<4s7I44s2I4s5I5I", b"DDS ", 124, DDSD, h, w, len (data[0]), 0, len (data), b"\0" * 44,
		32, 0x4, b"DX10" if fmt == "BC7" else fmt.encode (), 0, 0, 0, 0, 0,
		0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
	with open (path, "wb") as f:
		f.write (hdr)
		if fmt == "BC7": f.write (struct.pack ("<5I", 99, 3, 0, 1, 0))          # (BC7_UNORM_SRGB, a 2D texture)
		for d in data: f.write (d)

def convert (src, dst, kind, flip_y=False):
	img = load (src)
	if kind == "gray":
		g = img[..., 1:2] if img.shape[2] > 1 else img[..., :1]
		img = np.concatenate ([g, g, g, np.ones_like (g)], -1)
	if kind == "normal" and flip_y: img[..., 1] = 1.0 - img[..., 1]
	fmt = "BC7" if kind == "fine" else "ATI2" if kind == "normal" else "DXT5" if kind == "color" and (img[..., 3] < 0.996).any () else "DXT1"
	levels = mips (img, kind)
	write (dst, img.shape[1], img.shape[0], fmt, encode (levels, fmt))
	return fmt

if __name__ == "__main__":
	ap = argparse.ArgumentParser (description="image to Orbiter DDS texture")
	ap.add_argument ("src"); ap.add_argument ("dst")
	ap.add_argument ("kind", choices=["color", "fine", "gray", "normal"])
	ap.add_argument ("--flip-y", action="store_true", help="normal maps baked with y up (Blender)")
	a = ap.parse_args ()
	print ("%s: %s" % (a.dst, convert (a.src, a.dst, a.kind, a.flip_y)))
