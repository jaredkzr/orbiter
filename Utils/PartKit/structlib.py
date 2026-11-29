# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Shapes the kit's structure parts share (adapter, nose cone, engine plate,
side decoupler): skins on a round body whose radius changes along its axis,
with the fittings that sit on them. Run inside Blender, beside partlib.

Every shape is wound by hand (no recalc_face_normals on open shells: the
same bytes every build).
"""

import math
import bmesh
import partlib as pl
import kitdefs as kd


def orient_out (bm, centre):
	"""an open shell's faces turned to face away from a point inside it"""
	c = pl.Vector (centre)
	bm.normal_update ()
	flip = [f for f in bm.faces if f.normal.dot (f.calc_center_median () - c) < 0]
	if flip: bmesh.ops.reverse_faces (bm, faces=flip)
	bm.normal_update ()
	return bm


def stringer_cone (rf, z0, z1, n, k, i0, i1, h=0.024, ramp=0.07, rows=1, v0=0.0):
	"""the skin of a round body (radius rf (z)) from side i0 to side i1 of the n-sided round, between z0 and
	z1, with a hat stringer on each side's middle (crown 8 % of the side, sloped walls), ramped down to the
	skin at both ends; mapped for a shared material, k tiles about. rows: the skin's courses between the
	ramps (a curved profile needs more than one)"""
	bm = pl.new_bm ()
	uvl, chl, _ = pl._layers (bm)
	fr = [0.26, 0.34, 0.66, 0.74, 1.26]
	up = [0.0, 1.0, 1.0, 0.0, 0.0]
	zs = [(z0, 0.0), (z0 + ramp, 1.0)] + [(z0 + ramp + (z1 - z0 - 2 * ramp) * j / rows, 1.0) for j in range (1, rows)] + [(z1 - ramp, 1.0), (z1, 0.0)]
	# (v: the length along the skin, in tiles)
	arc = [0.0]
	for j in range (1, len (zs)): arc.append (arc[-1] + math.hypot (zs[j][0] - zs[j - 1][0], rf (zs[j][0]) - rf (zs[j - 1][0])))
	def pt (i, f, z, lift):
		if f > 1.0: i, f = i + 1, f - 1.0
		R = rf (z)
		a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
		x = R * ((1 - f) * math.cos (a0) + f * math.cos (a1)); y = R * ((1 - f) * math.sin (a0) + f * math.sin (a1))
		am = 2 * math.pi * (i + f) / n
		return (x + lift * math.cos (am), y + lift * math.sin (am), z)
	for i in range (i0, i1):
		grid = [[bm.verts.new (pt (i, f, z, h * u * sc)) for f, u in zip (fr, up)] for z, sc in zs]
		for r in range (len (zs) - 1):
			for c in range (4):
				f = bm.faces.new ([grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]])
				f[chl] = 2
				for loop, (cc, rr) in zip (f.loops, ((c, r), (c + 1, r), (c + 1, r + 1), (c, r + 1))):
					loop[uvl].uv = ((i + fr[cc]) / n * k, v0 + arc[rr] / pl.T)
	bmesh.ops.remove_doubles (bm, verts=bm.verts[:], dist=1e-6)
	bm.normal_update ()
	return bm


def band (rf, z0, z1, n, k, proud=0.006, v0=0.0):
	"""a doubler band about the body between z0 and z1, standing proud of the skin, its edges chamfered down"""
	c = min (0.008, (z1 - z0) / 4)
	prof = [(rf (z0) - 0.002, z0), (rf (z0 + c) + proud, z0 + c), (rf (z1 - c) + proud, z1 - c), (rf (z1) - 0.002, z1)]
	return pl.lathe (prof, n, tiles=k, v0=v0)


def on_skin (bm, rf, azd, z, slope=0.0, lift=0.0):
	"""a shape built about the origin with +z out of the skin and +y up the body, set on the skin at
	azimuth azd [deg] and height z; slope [deg]: the skin leans in by this much going up (a cone)"""
	if slope: pl.rot (bm, 'x', slope)        # (+z out, +y up: leaning +y towards -z... see below)
	pl.transform (bm, pl.Matrix (((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))   # (x, y, z) -> (z, x, y): out along +x, up along +z
	pl.move (bm, (rf (z) + lift, 0, z))
	return pl.rot (bm, 'z', azd)


def slope_deg (rf, z, dz=0.05):
	"""how far the skin leans in going up at z [deg] (0 on a cylinder)"""
	return math.degrees (math.atan2 (rf (z - dz) - rf (z + dz), 2 * dz))


def door (rf, zc, azd, w, hgt, proud=0.028, m=6, rows=2):
	"""a bolted cover plate following the skin, with its rim down to the skin: (plate, bolts)"""
	b = pl.new_bm ()
	uvl, chl, _ = pl._layers (b)
	zz = [zc - hgt / 2 + hgt * j / rows for j in range (rows + 1)]
	def P (i, z, off):
		R = rf (z) + off
		a = math.radians (azd) + (i / m - 0.5) * w / rf (zc)
		return (R * math.cos (a), R * math.sin (a), z)
	grid = [[b.verts.new (P (i, z, proud)) for i in range (m + 1)] for z in zz]
	for j in range (rows):
		for i in range (m):
			f = b.faces.new ([grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]])
			f[chl] = 2
			for loop, (u, v) in zip (f.loops, ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))): loop[uvl].uv = (0.1 + u * w / m / pl.T, 0.1 + v * hgt / rows / pl.T)
	per = grid[0] + [grid[j][m] for j in range (1, rows)] + grid[rows][::-1] + [grid[j][0] for j in range (rows - 1, 0, -1)]
	def low_of (v):
		r = math.hypot (v.co.x, v.co.y)
		s = (rf (v.co.z) - 0.002) / r
		return b.verts.new ((v.co.x * s, v.co.y * s, v.co.z))
	low = [low_of (v) for v in per]
	for q in range (len (per)):
		q1 = (q + 1) % len (per)
		f = b.faces.new ([per[q1], per[q], low[q], low[q1]])
		f[chl] = 2
		for loop, (u, v) in zip (f.loops, ((0.02, 0.0), (0.0, 0.0), (0.0, 0.015), (0.02, 0.015))): loop[uvl].uv = (u, v)
	b.normal_update ()
	bl = []
	for i in range (0, m + 1, 2):
		for z, e in ((zz[0], 0.025), (zz[-1], -0.025)):
			fi = (0.025 + (w - 0.05) * i / m) / w * m
			p0, p1 = P (fi, z + e, proud), P (fi, z + e, proud + 1.0)
			bl.append (pl.along (pl.bolt (0.007, 0.005), p0, p1))
	for z in zz[1:-1]:
		for fi in (0.025 / w * m, m - 0.025 / w * m):
			bl.append (pl.along (pl.bolt (0.007, 0.005), P (fi, z, proud), P (fi, z, proud + 1.0)))
	return b, pl.uv_box (pl.join (*bl))


def port (rf, zp, azd, rp):
	"""a flanged port with a cap, on its bolt circle, standing out of the skin"""
	b = pl.uv_box (pl.lathe ([(rp * 1.5, 0.0), (rp * 1.5, 0.012), (rp, 0.012), (rp, 0.05), (rp * 0.6, 0.06), (0.0, 0.06)], 12))
	b = pl.join (b, pl.uv_box (pl.bolts_on_circle (rp * 1.27, 6, 0.012, r=0.007, h=0.005)))
	a = math.radians (azd)
	R = rf (zp)
	return pl.along (b, (math.cos (a) * (R - 0.006), math.sin (a) * (R - 0.006), zp), (math.cos (a) * (R + 1), math.sin (a) * (R + 1), zp))


def raceway (rf, z0, z1, hw=0.11, hh=0.065, ramp=0.12, azd=90.0, steps=1):
	"""a cable tunnel lying on the skin along the body at azimuth azd (the tanks carry theirs at 90), its
	ends ramped down to the skin; steps: sections along a curved skin"""
	b = pl.new_bm ()
	def sect (z, s):
		"""the tunnel's section at z, s its height's share (0 at a ramp's tip): foot left, foot right, top right, top left"""
		R = rf (z)
		a = math.asin (hw / R)
		yb = R * math.cos (a) - 0.004
		return [(-hw, yb, z), (hw, yb, z), (hw * 0.8, yb + (R + hh - yb) * s, z), (-hw * 0.8, yb + (R + hh - yb) * s, z)] if s > 0 else [(-hw * 0.8, yb, z), (hw * 0.8, yb, z)]
	zs = [z0 + ramp + (z1 - z0 - 2 * ramp) * j / steps for j in range (steps + 1)]
	secs = [[b.verts.new (p) for p in sect (z, 1.0)] for z in zs]
	for j in range (steps):
		s0, s1 = secs[j], secs[j + 1]
		b.faces.new ([s0[1], s0[2], s1[2], s1[1]]); b.faces.new ([s0[2], s0[3], s1[3], s1[2]]); b.faces.new ([s0[3], s0[0], s1[0], s1[3]])
	for zt, end in ((z0, secs[0]), (z1, secs[-1])):
		tip = [b.verts.new (p) for p in sect (zt, 0.0)]
		b.faces.new ([tip[0], tip[1], end[2], end[3]]); b.faces.new ([tip[0], end[3], end[0]]); b.faces.new ([tip[1], end[1], end[2]])
	orient_out (b, (0.0, rf ((z0 + z1) / 2) - 0.2, (z0 + z1) / 2))
	pl.uv_box (b)
	return pl.rot (b, 'z', azd - 90.0)


def straps (rf, zs, hw=0.11, hh=0.065, azd=90.0):
	"""the raceway's straps at the heights zs"""
	out = []
	for z in zs:
		R = rf (z)
		out.append (pl.box (2 * hw + 0.05, 0.012, 0.04, (0, R + hh + 0.004, z)))
		for sx in (-1, 1): out.append (pl.box (0.012, hh + 0.02, 0.04, (sx * (hw + 0.02), R + hh / 2 - 0.012, z)))
	return pl.rot (pl.uv_box (pl.join (*out)), 'z', azd - 90.0)
