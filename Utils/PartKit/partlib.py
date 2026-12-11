# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The stock parts kit's builder library (run inside Blender; design 5, 2.3).

A part type's builder (parts/<type>.py) makes, for each of its sizes and
looks, a Blender scene that follows the scene conventions (README.md), and
this library exports it: the mesh (.msh; a quarter-detail _lod1.msh only when asked: partkit.py build --lod1),
the part file's entry (nodes, hulls, volume, element points, animations)
and, for hero parts, the bakes its family sheet is made from. A scene
modelled by hand to the same conventions goes through the same exporter
(export_scene).

Frames. Builders give every position in the PART FRAME, which is Orbiter's
(left-handed: x right, y up, z forward; metres). A stack part's axis is
+z with its aft node at the origin; a surface-mounted part's mount plane is
y = 0, +y away from the host, +z towards the host's nose. Blender's scene
holds the same model with y and z exchanged (Orbiter (x, y, z) = Blender
(x, z, y)), as Utils/BlenderMsh's importer and exporter do: B () converts.

Geometry helpers return bmeshes in the part frame; Part.add turns one into
a Blender object.
"""

import json, math, os, sys
import bpy, bmesh
from mathutils import Vector, Matrix

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
sys.path.insert (0, HERE)
import orbiter_msh as om
import kitdefs as kd

T = kd.TILE
GRP_NOCOLLIDE = 0x100

def B (v):
	"""part frame (Orbiter) <-> Blender"""
	return Vector ((v[0], v[2], v[1]))

def rnd (x, n=5):
	if isinstance (x, (list, tuple, Vector)): return [rnd (c, n) for c in x]
	r = round (float (x), n)
	return 0.0 if r == 0 else r


# ----------------------------------------------------------------------
# materials

class Mat:
	"""what a drawn surface is made of.

	shared (name): one of the kit's tiling materials (kitdefs.MATERIALS), mapped in
	  world units; tint multiplies it (the mesh material's diffuse colour).
	zone (base): a surface of a baked part: a plain surface (kitdefs.BASES) with a
	  tint, edge wear and crevice dirt, baked into the part's family sheet.
	plain (): untextured (glass, lamps).
	decal (): a mark from the decal sheet, on a floating quad."""
	def __init__ (self, kind, name, tex=None, tint=(1, 1, 1), alpha=1.0, power=20.0, emissive=(0, 0, 0), **zone):
		self.kind, self.name, self.tex, self.tint, self.alpha, self.power, self.emissive = kind, name, tex, tuple (tint), alpha, power, tuple (emissive)
		self.zone = zone
		self._bl = None

def shared (tex, tint=(1, 1, 1), name=None):
	assert tex in kd.MATERIALS, tex
	return Mat ('shared', name or tex[4:], tex, tint)

def zone (base, tint=(1, 1, 1), name=None, wear=0.0, wear_col=(0.75, 0.76, 0.78), wear_metal=1.0, dirt=0.35, dirt_col=(0.05, 0.045, 0.04),
		rough=0.0, bump=1.0, grad=None, scale=1.0, metal=None):
	"""grad: (z0, z1, tint at z1): the tint changes along the part's axis from z0 (tint) to z1;
	wear: 0..1, how readily edges lose their finish (to wear_col); dirt: darkening in crevices;
	rough: added roughness; scale: the surface's pattern scaled; metal: metalness forced"""
	assert base in kd.BASES, base
	return Mat ('zone', name or base[5:], base, tint, wear=wear, wear_col=wear_col, wear_metal=wear_metal, dirt=dirt, dirt_col=dirt_col,
		rough=rough, bump=bump, grad=grad, scale=scale, metal=metal)

def plain (name, colour, alpha=1.0, power=60.0, emissive=(0, 0, 0)):
	return Mat ('plain', name, None, colour, alpha, power, emissive)

DECAL = Mat ('decal', 'decal', 'kit_decals', (1, 1, 1), 0.998)

def sheet (name):
	"""a family sheet's material (what a baked part's groups are drawn with)"""
	return Mat ('sheet', name, name, (1, 1, 1))


def _orb_props (bm_mat, m):
	bm_mat['orb_mat_name'] = m.name
	d = list (m.tint) + [m.alpha]
	bm_mat['orb_mat_diffuse'] = d; bm_mat['orb_mat_ambient'] = d
	bm_mat['orb_mat_specular'] = [0.2, 0.2, 0.2, 1.0]
	bm_mat['orb_mat_power'] = float (m.power)
	bm_mat['orb_mat_emissive'] = list (m.emissive) + [1.0]
	if m.tex: bm_mat['orb_tex'] = 'Kit\\%s\\%s.dds' % (kd.KIT, m.tex)

_work = None   # the work folder (mattex.py's PNGs in work/mat)
_heights = None

def _image (name, colour=False):
	path = os.path.join (_work, 'mat', name + '.png')
	img = bpy.data.images.load (path, check_existing=True)
	img.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
	return img

def blender_material (m):
	"""the Blender material of a Mat: its Orbiter values as properties (what the
	exporter reads) and, for a zone, the node tree the bakes render"""
	global _heights
	if m._bl is not None: return m._bl
	bm_mat = bpy.data.materials.new ('%s:%s' % (m.kind, m.name))
	_orb_props (bm_mat, m)
	bm_mat.use_nodes = True
	nt = bm_mat.node_tree
	bsdf = nt.nodes.get ('Principled BSDF')
	bsdf.inputs['Base Color'].default_value = (m.tint[0], m.tint[1], m.tint[2], 1.0)
	if m.kind == 'zone':
		if _heights is None:
			with open (os.path.join (_work, 'mat', 'heights.json')) as f: _heights = json.load (f)
		z = dict (m.zone)
		if kd.FACTORY_CLEAN:
			# (the kit's standard: everything looks new. No crevice dirt, no worn edges; a zone's tint and
			# gradient - an engine's heat tint - stay)
			z['dirt'] = 0.0; z['wear'] = 0.0
		N, L = nt.nodes.new, nt.links.new
		tc = N ('ShaderNodeTexCoord')
		mp = N ('ShaderNodeMapping')
		s = 1.0 / (T * z['scale'])
		mp.inputs['Scale'].default_value = (s, s, s)
		L (tc.outputs['Object'], mp.inputs['Vector'])
		def tex (suffix, colour=False):
			n = N ('ShaderNodeTexImage')
			n.image = _image (m.tex + suffix, colour)
			n.projection = 'BOX'; n.projection_blend = 0.25
			L (mp.outputs['Vector'], n.inputs['Vector'])
			return n
		col, rgh, mtl = tex ('', True), tex ('_rghn'), tex ('_metal')
		def mix (a, b, fac, blend='MIX'):
			n = N ('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = blend
			for sock, v in ((n.inputs[0], fac), (n.inputs[6], a), (n.inputs[7], b)):
				if isinstance (v, (int, float)): sock.default_value = v
				elif isinstance (v, tuple): sock.default_value = (v[0], v[1], v[2], 1.0)
				else: L (v, sock)
			return n.outputs[2]
		def math_ (op, a, b=None, clamp=False):
			n = N ('ShaderNodeMath'); n.operation = op; n.use_clamp = clamp
			for sock, v in ((n.inputs[0], a), (n.inputs[1], b)):
				if v is None: continue
				if isinstance (v, (int, float)): sock.default_value = v
				else: L (v, sock)
			return n.outputs[0]
		# the tint, changing along the part's axis (Blender's y)
		tint = m.tint
		c = mix (col.outputs['Color'], tint, 1.0, 'MULTIPLY')
		if z['grad']:
			z0, z1, tint1 = z['grad']
			sep = N ('ShaderNodeSeparateXYZ'); L (tc.outputs['Object'], sep.inputs[0])
			f = math_ ('MULTIPLY', math_ ('SUBTRACT', sep.outputs['Y'], z0), 1.0 / (z1 - z0), clamp=True)
			c = mix (c, mix (col.outputs['Color'], tuple (tint1), 1.0, 'MULTIPLY'), f)
		# a breakup noise for wear and dirt
		ns = N ('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 55.0; ns.inputs['Detail'].default_value = 6.0
		L (tc.outputs['Object'], ns.inputs['Vector'])
		ns2 = N ('ShaderNodeTexNoise'); ns2.inputs['Scale'].default_value = 6.0; ns2.inputs['Detail'].default_value = 3.0
		L (tc.outputs['Object'], ns2.inputs['Vector'])
		rough = math_ ('SUBTRACT', 1.0, rgh.outputs['Color'])
		if z['rough']: rough = math_ ('ADD', rough, z['rough'], clamp=True)
		metal = mtl.outputs['Color'] if z['metal'] is None else None
		# crevice dirt: where little sky is seen close by
		if z['dirt'] > 0:
			ao = N ('ShaderNodeAmbientOcclusion'); ao.samples = 8; ao.inputs['Distance'].default_value = 0.08; ao.only_local = False
			d = math_ ('MULTIPLY', math_ ('SUBTRACT', 1.0, ao.outputs['AO']), z['dirt'] * 2.2, clamp=True)
			d = math_ ('MULTIPLY', d, math_ ('ADD', math_ ('MULTIPLY', ns2.outputs['Fac'], 0.8), 0.6), clamp=True)
			c = mix (c, tuple (z['dirt_col']), d)
			rough = math_ ('ADD', rough, math_ ('MULTIPLY', d, 0.35), clamp=True)
		# edge wear: where the rounded normal leaves the surface's
		if z['wear'] > 0:
			bv = N ('ShaderNodeBevel'); bv.samples = 6; bv.inputs['Radius'].default_value = 0.006
			geo = N ('ShaderNodeNewGeometry')
			dot = N ('ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
			L (bv.outputs['Normal'], dot.inputs[0]); L (geo.outputs['True Normal'], dot.inputs[1])
			e = math_ ('MULTIPLY', math_ ('SUBTRACT', 1.0, dot.outputs['Value']), 14.0 * z['wear'], clamp=True)
			e = math_ ('MULTIPLY', e, math_ ('MULTIPLY', math_ ('SUBTRACT', ns.outputs['Fac'], 0.42), 6.0, clamp=True), clamp=True)
			c = mix (c, tuple (z['wear_col']), e)
			rough = math_ ('MULTIPLY', rough, math_ ('SUBTRACT', 1.0, math_ ('MULTIPLY', e, 0.5)))
			if metal is not None and z['wear_metal'] > 0: metal = math_ ('MAXIMUM', metal, math_ ('MULTIPLY', e, z['wear_metal']))
		L (c, bsdf.inputs['Base Color'])
		L (rough, bsdf.inputs['Roughness'])
		if metal is not None: L (metal, bsdf.inputs['Metallic'])
		else: bsdf.inputs['Metallic'].default_value = z['metal']
		if m.tex in _heights and z['bump'] > 0:
			hgt = tex ('_height')
			bp = N ('ShaderNodeBump'); bp.inputs['Strength'].default_value = 1.0
			bp.inputs['Distance'].default_value = _heights[m.tex] * z['bump'] * z['scale']
			L (hgt.outputs['Color'], bp.inputs['Height']); L (bp.outputs['Normal'], bsdf.inputs['Normal'])
		# (the colour and metalness passes: the bakes render these emissions in place of the surface - a
		# metal's diffuse colour is black, so the colour cannot be baked as a diffuse pass)
		ec = N ('ShaderNodeEmission'); ec.name = 'bake_colour'
		L (c, ec.inputs['Color'])
		em = N ('ShaderNodeEmission'); em.name = 'bake_metal'
		if metal is not None: L (metal, em.inputs['Color'])
		else: em.inputs['Color'].default_value = (z['metal'],) * 3 + (1.0,)
	m._bl = bm_mat
	return bm_mat


# ----------------------------------------------------------------------
# shapes (bmeshes in the part frame). UVs: layer 'uv'; a face's 'chart' layer
# says what they are: 0 none, 1 a chart in metres (for a sheet's atlas),
# 2 final (tiles of a shared material, a decal's rectangle)

def new_bm ():
	bm = bmesh.new ()
	bm.loops.layers.uv.new ('uv')
	bm.faces.layers.int.new ('chart')
	bm.faces.layers.float.new ('dens')
	return bm

def _layers (bm):
	return bm.loops.layers.uv['uv'], bm.faces.layers.int['chart'], bm.faces.layers.float['dens']

def transform (bm, M):
	bmesh.ops.transform (bm, matrix=M, verts=bm.verts)
	if M.to_3x3 ().determinant () < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces[:])
	return bm

def move (bm, d): return transform (bm, Matrix.Translation (Vector (d)))

def rot (bm, axis, deg, about=(0, 0, 0)):
	"""turn about an axis ('x', 'y', 'z' or a vector) through a point; the sense is the right-hand one of
	the numbers (in Orbiter's left-handed frame that is its own positive sense reversed)"""
	ax = {'x': Vector ((1, 0, 0)), 'y': Vector ((0, 1, 0)), 'z': Vector ((0, 0, 1))}.get (axis, None) if isinstance (axis, str) else Vector (axis)
	p = Vector (about)
	return transform (bm, Matrix.Translation (p) @ Matrix.Rotation (math.radians (deg), 4, ax) @ Matrix.Translation (-p))

def mirror_x (bm): return transform (bm, Matrix.Diagonal (Vector ((-1, 1, 1, 1))))

def scale (bm, s):
	s = (s, s, s) if isinstance (s, (int, float)) else s
	return transform (bm, Matrix.Diagonal (Vector ((s[0], s[1], s[2], 1))))

def join (*bms):
	out = new_bm ()
	for b in bms:
		if b is None: continue
		me = bpy.data.meshes.new ('tmp')
		b.to_mesh (me)
		out.from_mesh (me)
		bpy.data.meshes.remove (me)
	return out

def copy (bm): return join (bm)

def along (bm, p0, p1):
	"""a shape built along +z from the origin, laid from p0 towards p1"""
	p0, p1 = Vector (p0), Vector (p1)
	q = Vector ((0, 0, 1)).rotation_difference ((p1 - p0).normalized ())
	return transform (bm, Matrix.Translation (p0) @ q.to_matrix ().to_4x4 ())

def lathe (profile, n, tiles=None, sectors=1, caps=(False, False), a0=0.0, a1=360.0, dens=1.0, flip=False, v0=0.0):
	"""a surface of revolution about z: profile [(r, z), ...] turned through n
	sides (a0..a1 degrees, measured from +x towards +y). The outside is to the
	left of the profile's direction seen with the axis on the left (give the
	profile from the aft end forward for an outer skin, flip for an inner one).
	tiles: UVs of a shared material, with this many tiles about the circumference
	  (u) and v the arc length in tiles; None: a chart in metres per sector.
	caps: flat discs closing the first and last ring."""
	bm = new_bm ()
	uvl, chl, dnl = _layers (bm)
	full = abs ((a1 - a0) - 360.0) < 1e-9
	cols = n if full else n + 1
	rings = []
	arc = [0.0]
	for k in range (1, len (profile)): arc.append (arc[-1] + math.hypot (profile[k][0] - profile[k - 1][0], profile[k][1] - profile[k - 1][1]))
	for (r, z) in profile:
		if r < 1e-9: rings.append ([bm.verts.new ((0, 0, z))] * cols)   # (a pole)
		else: rings.append ([bm.verts.new ((r * math.cos (math.radians (a0 + (a1 - a0) * i / n)), r * math.sin (math.radians (a0 + (a1 - a0) * i / n)), z)) for i in range (cols)])
	rmax = max (r for r, z in profile)
	rmean = sum (r for r, z in profile) / len (profile)
	for k in range (len (profile) - 1):
		for i in range (n):
			j = (i + 1) % cols
			vs = [rings[k][i], rings[k][j], rings[k + 1][j], rings[k + 1][i]]
			us = [i, i + 1, i + 1, i]; ks = [k, k, k + 1, k + 1]
			# (drop the doubled pole vertex)
			seen, vv, uu, kk = set (), [], [], []
			for v, u, kq in zip (vs, us, ks):
				if v in seen: continue
				seen.add (v); vv.append (v); uu.append (u); kk.append (kq)
			if len (vv) < 3: continue
			if flip: vv, uu, kk = vv[::-1], uu[::-1], kk[::-1]
			try: f = bm.faces.new (vv)
			except ValueError: continue
			f[dnl] = dens
			sec = min (sectors - 1, i * sectors // n)
			for loop, u, kq in zip (f.loops, uu, kk):
				frac = u / n * (a1 - a0) / 360.0
				if tiles is not None:
					loop[uvl].uv = (frac * tiles, v0 + arc[kq] / T)
					f[chl] = 2
				else:
					# (a chart per sector: the arc at the mean radius across, the profile's length up; sectors apart)
					loop[uvl].uv = (frac * 2 * math.pi * max (rmean, 0.3 * rmax) + sec * 0.05 + 100.0 * sec, arc[kq])
					f[chl] = 1
	for end, ring in ((0, rings[0]), (1, rings[-1])):
		if not caps[end] or profile[0 if end == 0 else -1][0] < 1e-9: continue
		vs = ring[:n] if full else ring
		order = vs if (end == 1) != flip else vs[::-1]
		f = bm.faces.new (order)
		f[dnl] = dens
		for loop in f.loops:
			co = loop.vert.co
			if tiles is not None: loop[uvl].uv = (co.x / T, co.y / T); f[chl] = 2
			else: loop[uvl].uv = (co.x + 300.0 * (end + 1), co.y); f[chl] = 1
	bm.normal_update ()
	return bm

def tube (points, r, n=10, caps=True, bend=0.0, dens=1.0):
	"""a pipe of radius r through the points (sharp mitred bends; bend > 0 rounds each corner with that radius)"""
	pts = [Vector (p) for p in points]
	if bend > 0 and len (pts) > 2:
		out = [pts[0]]
		for k in range (1, len (pts) - 1):
			a, b, c = pts[k - 1], pts[k], pts[k + 1]
			d0, d1 = (a - b).normalized (), (c - b).normalized ()
			ang = d0.angle (d1)
			t = min (bend / math.tan (ang / 2), 0.45 * (a - b).length, 0.45 * (c - b).length) if ang < math.pi - 1e-3 else 0
			if t < 1e-6: out.append (b); continue
			p0, p1 = b + d0 * t, b + d1 * t
			segs = 5
			for s in range (segs + 1):
				f = s / segs
				out.append ((1 - f) ** 2 * p0 + 2 * f * (1 - f) * b + f * f * p1)
		out.append (pts[-1])
		pts = out
	bm = new_bm ()
	uvl, chl, dnl = _layers (bm)
	# a frame carried along the path without twist
	t0 = (pts[1] - pts[0]).normalized ()
	up = Vector ((0, 1, 0)) if abs (t0.y) < 0.9 else Vector ((1, 0, 0))
	nrm = (up - t0 * up.dot (t0)).normalized ()
	rings, L = [], [0.0]
	for k, p in enumerate (pts):
		if k == 0: t = t0
		elif k == len (pts) - 1: t = (pts[k] - pts[k - 1]).normalized ()
		else: t = ((pts[k] - pts[k - 1]).normalized () + (pts[k + 1] - pts[k]).normalized ()).normalized ()
		nrm = (nrm - t * nrm.dot (t)).normalized ()
		bn = t.cross (nrm)
		# (a mitre: the ring stretched so the pipe keeps its radius)
		st = 1.0
		if 0 < k < len (pts) - 1:
			c = t.dot ((pts[k + 1] - pts[k]).normalized ())
			st = 1.0 / max (c, 0.3)
		rings.append ([bm.verts.new (p + (nrm * math.cos (2 * math.pi * i / n) + bn * math.sin (2 * math.pi * i / n)) * r * (st if st > 1.001 else 1.0)) for i in range (n)])
		if k: L.append (L[-1] + (pts[k] - pts[k - 1]).length)
	for k in range (len (pts) - 1):
		for i in range (n):
			j = (i + 1) % n
			f = bm.faces.new ([rings[k][i], rings[k + 1][i], rings[k + 1][j], rings[k][j]])
			f[chl] = 1; f[dnl] = dens
			for loop, (u, v) in zip (f.loops, ((i, L[k]), (i, L[k + 1]), (i + 1, L[k + 1]), (i + 1, L[k]))):
				loop[uvl].uv = (u * 2 * math.pi * r / n, v)
	if caps:
		bm.faces.new (rings[0]); bm.faces.new (rings[-1][::-1])
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:])
	return bm

def rod (p0, p1, r, n=10, r2=None, caps=True, dens=1.0):
	"""a round bar (a cone with r2) from p0 to p1"""
	Lz = (Vector (p1) - Vector (p0)).length
	return along (lathe ([(r, 0), (r if r2 is None else r2, Lz)], n, caps=(caps, caps), dens=dens), p0, p1)

def box (sx, sy, sz, centre=(0, 0, 0), bevel=0.0, dens=1.0):
	bm = new_bm ()
	bmesh.ops.create_cube (bm, size=1.0)
	bmesh.ops.transform (bm, matrix=Matrix.Translation (Vector (centre)) @ Matrix.Diagonal (Vector ((sx, sy, sz, 1.0))), verts=bm.verts)
	if bevel > 0: bmesh.ops.bevel (bm, geom=bm.edges[:], offset=bevel, segments=1, affect='EDGES', profile=0.5)
	for f in bm.faces: f[bm.faces.layers.float['dens']] = dens
	return bm

def prism (outline, h, dens=1.0):
	"""a flat outline [(x, y), ...] (counter-clockwise seen from +z) extruded from z = 0 to h"""
	bm = new_bm ()
	lo = [bm.verts.new ((x, y, 0)) for x, y in outline]; hi = [bm.verts.new ((x, y, h)) for x, y in outline]
	n = len (outline)
	bm.faces.new (lo[::-1]); bm.faces.new (hi)
	for i in range (n): bm.faces.new ([lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]])
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:])
	for f in bm.faces: f[bm.faces.layers.float['dens']] = dens
	return bm

def sphere (r, centre=(0, 0, 0), segments=24, rings=12, dens=1.0):
	prof = [(r * math.sin (math.pi * k / rings), -r * math.cos (math.pi * k / rings)) for k in range (rings + 1)]
	prof[0] = (0.0, -r); prof[-1] = (0.0, r)
	return move (lathe (prof, segments, dens=dens), centre)

def torus (R, r, n=48, m=10, z=0.0, dens=1.0):
	prof = [(R + r * math.cos (2 * math.pi * k / m), z + r * math.sin (2 * math.pi * k / m)) for k in range (m + 1)]
	return lathe (prof, n, dens=dens, flip=True)

def ring_of (count, make, a0=0.0):
	"""make (i, angle_deg) -> a bmesh built at angle 0 (on +x); copies turned about z"""
	out = []
	for i in range (count):
		a = a0 + 360.0 * i / count
		b = make (i, a)
		if b is not None: out.append (rot (b, 'z', a))
	return join (*out)

def bolt (r=0.008, h=0.006, n=6, washer=False):
	"""a bolt head on the plane z = 0, its axis +z (a hexagon; with a washer under it)"""
	if washer: return lathe ([(r * 1.5, 0), (r * 1.5, h * 0.25), (r, h * 0.25), (r, h), (0, h)], n)
	return lathe ([(r, 0), (r, h), (0, h)], n)

def bolts_on_circle (R, count, z, r=0.008, h=0.006, a0=0.0, outward=False, down=False):
	"""bolt heads on a circle about z: standing on the plane z (their axis +z, or -z with down),
	or on the cylinder of radius R (outward)"""
	def make (i, a):
		b = bolt (r, h)
		if outward: rot (b, 'y', 90); move (b, (R, 0, z))
		else:
			if down: rot (b, 'x', 180)
			move (b, (R, 0, z))
		return b
	return ring_of (count, make, a0)

def ring_profile (diameter, z, up=True):
	"""the standard joint ring's section [(r, z), ...] at the joint plane z, in the order lathe wants for
	an outer skin (z increasing along the outside); up: the part lies above the plane (+z)"""
	R = diameter / 2
	if up: return [(R + dr, z + dz) for dr, dz in kd.RING_PROFILE]
	return [(R + dr, z - dz) for dr, dz in reversed (kd.RING_PROFILE)]

def joint_ring (diameter, z, up=True, bolts=True):
	"""the standard joint ring at a stack node: (ring, bolt row) bmeshes, mapped for kit_metal"""
	R, n = diameter / 2, kd.sides (diameter)
	k = max (1, round (2 * math.pi * R / T))
	ring = lathe (ring_profile (diameter, z, up), n, tiles=k)
	bl = None
	if bolts:
		bl = bolts_on_circle ((R + kd.RING_PROFILE[2][0]) * math.cos (math.pi / n), kd.ring_bolts (diameter), z + (kd.RING_BOLT_DZ if up else -kd.RING_BOLT_DZ),
			r=0.0075, h=0.006, outward=True, a0=180.0 / n)
		uv_box (bl)
	return ring, bl

def tiles_about (R):
	"""whole tiles of a shared material about a circle of radius R"""
	return max (1, round (2 * math.pi * R / T))

def uv_box (bm, tile=T):
	"""a shared material's UVs by each face's main direction, in world units"""
	uvl, chl, _ = _layers (bm)
	bm.normal_update ()
	for f in bm.faces:
		n = f.normal
		a = max (range (3), key=lambda i: abs (n[i]))
		for loop in f.loops:
			c = loop.vert.co
			loop[uvl].uv = ((c.y, c.z) if a == 0 else (c.x, c.z) if a == 1 else (c.x, c.y))
			loop[uvl].uv = (loop[uvl].uv[0] / tile, loop[uvl].uv[1] / tile)
		f[chl] = 2
	return bm

def decal_patch (name, bottom, top, reps=1.0, lift=0.003):
	"""a mark from the decal sheet on a strip: bottom and top are rows of points (the strip's two long
	edges, left to right as the mark is read from outside IN THE GAME); lifted off the skin, outwards;
	reps: the mark repeated along the strip (tileable marks only)"""
	u0, v0, u1, v1 = kd.decal_uv (name)
	bm = new_bm ()
	uvl, chl, _ = _layers (bm)
	bot, tp = [Vector (p) for p in bottom], [Vector (p) for p in top]
	n = len (bot)
	for k in range (n - 1):
		# (the game's frame is left-handed: what reads left to right there runs clockwise in these
		# right-handed numbers, so the face is wound the other way and its normal is up x right)
		nrm = (tp[k] - bot[k]).cross (bot[k + 1] - bot[k]).normalized ()
		quad = [bot[k + 1], bot[k], tp[k], tp[k + 1]]
		fs = [(k + 1) / (n - 1), k / (n - 1), k / (n - 1), (k + 1) / (n - 1)]
		vs = [1, 1, 0, 0]
		reps_k = None
		verts = [bm.verts.new (p + nrm * lift) for p in quad]
		f = bm.faces.new (verts)
		f[chl] = 2
		base = math.floor (min (fs) * reps + 1e-9) if reps != 1.0 else 0
		for loop, fr, vv in zip (f.loops, fs, vs):
			uu = fr * reps - base
			# (the scene's v runs up, the sheet's and the .msh's down: the exporter writes 1 - v)
			loop[uvl].uv = (u0 + min (max (uu, 0.0), 1.0) * (u1 - u0), 1.0 - (v0 + vv * (v1 - v0)))
	return bm

def decal_cyl (name, R, z, height, az, width=None, reps=1.0, lift=0.003, R1=None, wrap=False):
	"""a mark on a cylinder (or cone: R at its lower edge z, R1 at its upper) about z, centred at azimuth az [deg]
	(from +x towards +y), reading upright with +z up; width [m] (default by the mark's aspect); wrap: all round"""
	x, y, w, h = kd.DECALS[name]
	R1 = R if R1 is None else R1
	if wrap: width = 2 * math.pi * (R + R1) / 2
	elif width is None: width = height * w / h
	Rm = (R + R1) / 2
	half = width / (2 * Rm)
	n = max (2, int (math.degrees (2 * half) / 5.0) + 2)
	if wrap and reps > 1: n = int (round (reps)) * max (2, n // int (round (reps))) + 1
	bot, top = [], []
	for k in range (n):
		# (read from outside with +z up, left to right runs towards decreasing azimuth)
		a = math.radians (az) + half - 2 * half * k / (n - 1)
		bot.append ((R * math.cos (a), R * math.sin (a), z))
		top.append ((R1 * math.cos (a), R1 * math.sin (a), z + height))
	return decal_patch (name, bot, top, reps, lift)

def decal_flat (name, origin, right, up, height, width=None, lift=0.003):
	"""a mark on a flat face: its lower left corner, the reading direction and the up direction"""
	x, y, w, h = kd.DECALS[name]
	width = height * w / h if width is None else width
	o, r, u = Vector (origin), Vector (right).normalized (), Vector (up).normalized ()
	return decal_patch (name, [o, o + r * width], [o + u * height, o + r * width + u * height], 1.0, lift)


# ----------------------------------------------------------------------
# a part under construction: one size and look, one collection

class Part:
	def __init__ (self, ptype, size, look=None, mesh=None, cls='medium'):
		self.type, self.size, self.look, self.cls = ptype, size, look, cls
		self.mesh = mesh or ('%s_%s' % (ptype, size) + ('_' + look[0] if look else ''))
		self.col = bpy.data.collections.new (self.mesh)
		bpy.context.scene.collection.children.link (self.col)
		self.col['orb_mesh'] = self.mesh
		self.col['orb_class'] = cls
		self.high = bpy.data.collections.new ('high.' + self.mesh); self.col.children.link (self.high)
		self.hulls = bpy.data.collections.new ('hulls.' + self.mesh); self.col.children.link (self.hulls)
		self.count = 0
		self.sheet = None        # (name, size): the family sheet this part's zones are baked into
		self.hull_exempt = False

	def _object (self, bm, name, col, smooth=None):
		me = bpy.data.meshes.new (name)
		b = bm.copy ()
		# (to Blender's frame: y and z exchanged, a reflection, so the faces are turned over)
		bmesh.ops.transform (b, matrix=Matrix (((1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1))), verts=b.verts)
		bmesh.ops.reverse_faces (b, faces=b.faces[:])
		b.to_mesh (me); b.free ()
		ob = bpy.data.objects.new (name, me)
		col.objects.link (ob)
		if smooth is not None:
			me.shade_smooth ()
			me.set_sharp_from_angle (angle=math.radians (smooth))
		return ob

	def add (self, bm, mat, label=None, smooth=40.0, bevel=0.0, lod=True, detail=False, order=None, high=True):
		"""a drawn piece. label: its mesh group's label (pieces of one material and label are merged; an
		animation names the groups it moves by label). bevel: for a zone, the edge rounding [m] of its
		detailed twin in the bake. lod: kept in the quarter-detail mesh. high: False: the bake sees the
		piece as drawn (no twin). detail: thin detail the collision hulls need not cover (lines, brackets:
		the group is flagged MESHGRP_NOCOLLIDE; give such pieces a label of their own)."""
		self.count += 1
		ob = self._object (bm, '%03d.%s' % (self.count, label or mat.name), self.col, smooth)
		ob.data.materials.append (blender_material (mat))
		ob['orb_label'] = label or mat.name
		ob['orb_index'] = order if order is not None else (900 if mat.kind == 'decal' else 800 if mat.alpha < 0.999 else 100 if mat.kind == 'zone' else 200)
		ob['orb_lod'] = bool (lod)
		ob['orb_kind'] = mat.kind
		if detail: ob['orb_flag'] = GRP_NOCOLLIDE
		if mat.kind == 'zone':
			hi = self._object (bm, 'high.' + ob.name, self.high, smooth)
			hi.data.materials.append (blender_material (mat))
			if bevel > 0 and high:
				md = hi.modifiers.new ('bevel', 'BEVEL')
				md.width = bevel; md.segments = 2; md.limit_method = 'ANGLE'; md.angle_limit = math.radians (40); md.harden_normals = True
				md.miter_outer = 'MITER_ARC'
		return ob

	def add_high (self, bm, mat, smooth=40.0, bevel=0.0):
		"""detail that exists only in the bake (bolt heads, weld beads, ribs): its shape goes into the
		sheet's normal map, its shading into the colour"""
		self.count += 1
		hi = self._object (bm, 'high.%03d.detail' % self.count, self.high, smooth)
		hi.data.materials.append (blender_material (mat))
		if bevel > 0:
			md = hi.modifiers.new ('bevel', 'BEVEL'); md.width = bevel; md.segments = 2; md.limit_method = 'ANGLE'; md.angle_limit = math.radians (40)
		return hi

	def hull (self, points):
		"""a convex collision / water / structure shape: the hull of the points"""
		bm = bmesh.new ()
		for p in points: bm.verts.new (p)
		bmesh.ops.convex_hull (bm, input=bm.verts[:])
		for v in [v for v in bm.verts if not v.link_faces]: bm.verts.remove (v)
		ob = self._object (bm, 'hull.%02d' % len (self.hulls.objects), self.hulls)
		ob.display_type = 'WIRE'; ob.hide_render = True
		bm.free ()
		return ob

	def hull_lathe (self, profile, n=20, a0=0.0):
		"""the hull of a profile [(r, z), ...] turned about z (the profile must be convex)"""
		pts = []
		for r, z in profile:
			if r < 1e-9: pts.append ((0, 0, z)); continue
			# (circumscribed: the polygon's flats touch the circle, so the round part is not missed)
			rr = r / math.cos (math.pi / n)
			pts += [(rr * math.cos (math.radians (a0) + 2 * math.pi * i / n), rr * math.sin (math.radians (a0) + 2 * math.pi * i / n), z) for i in range (n)]
		return self.hull (pts)

	def hull_box (self, lo, hi, M=None):
		pts = [Vector ((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
		return self.hull ([M @ p for p in pts] if M else pts)

	def _empty (self, name, pos, zdir=(0, 0, 1), up=None, **props):
		e = bpy.data.objects.new (name, None)
		e.empty_display_type = 'SINGLE_ARROW'; e.empty_display_size = 0.3
		z = B (zdir).normalized ()
		upv = B (up) if up is not None else (Vector ((0, 0, 1)) if abs (z.z) < 0.9 else Vector ((0, 1, 0)))
		y = (upv - z * upv.dot (z)).normalized ()
		x = y.cross (z)
		M = Matrix ((x, y, z)).transposed ().to_4x4 ()
		M.translation = B (pos)
		e.matrix_world = M
		for k, v in props.items (): e[k] = v
		self.col.objects.link (e)
		return e

	def node (self, id, kind, pos, dir, size, up=None):
		assert kind in ('stack', 'side', 'mount')
		return self._empty ('node.%s.%s' % (id, kind), pos, dir, up, size=float (size))

	def thruster (self, id, pos, exhaust_dir, group='main', radius=None):
		"""an engine's point: at the nozzle's exit plane, z along the exhaust; radius: the nozzle's exit
		radius [m] (give it for small jets set in a hull: the validator looks for the exit plane within it)"""
		p = {'group': group}
		if radius is not None: p['radius'] = float (radius)
		return self._empty ('thr.%s' % id, pos, exhaust_dir, **p)

	def touchdown (self, id, pos): return self._empty ('td.%s' % id, pos)
	def dock (self, pos, dir, up=None): return self._empty ('dock', pos, dir, up)
	def light (self, id, pos, dir=(0, 0, 1), **props): return self._empty ('light.%s' % id, pos, dir, **props)
	def view (self, id, pos, dir): return self._empty ('view.%s' % id, pos, dir)
	def exhaust (self, id, pos, dir, **props): return self._empty ('exhaust.%s' % id, pos, dir, **props)
	def panel (self, id, pos, dir, up, width, height): return self._empty ('panel.%s' % id, pos, dir, up, width=width, height=height)

	def pivot (self, anim, comp, groups, ref, axis, angle=None, shift=None, range_=(0.0, 1.0), parent=None, scale=None):
		"""a moving piece's pivot: the groups (labels) turn about the axis through ref by angle [deg, Orbiter's
		sense], or move by shift, over the animation's states range_; parent: the component it rides on.
		scale [kit-structure]: (sx, sy, sz), the groups grow about ref from 1 at the range's start to these
		factors at its end (the mesh is modelled at the animation's modelled state, as always)"""
		p = {'groups': json.dumps (groups), 'range': list (range_)}
		if angle is not None: p['angle'] = float (angle)
		if shift is not None: p['shift'] = [float (c) for c in shift]
		if scale is not None: p['scale'] = [float (c) for c in scale]
		if parent: p['parent'] = parent
		return self._empty ('anim.%s.%s' % (anim, comp), ref, axis, **p)

	def volume (self, kind, bm):
		ob = self._object (bm, 'volume.%s' % kind, self.col)
		ob.display_type = 'WIRE'; ob.hide_render = True
		return ob

	def triangles (self):
		return sum (sum (len (p.vertices) - 2 for p in o.data.polygons) for o in self.col.objects if _drawn (o))


def _drawn (o):
	return o.type == 'MESH' and not o.name.startswith (('volume.', 'hull.', 'high.'))


# ----------------------------------------------------------------------
# baking a hero part's family sheet

def cycles_device ():
	"""PARTKIT_DEVICE=gpu: bake on the GPU (HIP) for a quick preview; anything else, or no HIP device: the CPU.
	A GPU bake is not the CPU's bytes, so partkit.py writes GPU builds to a preview folder, never the tree."""
	if os.environ.get ('PARTKIT_DEVICE', 'cpu') != 'gpu': return 'CPU'
	try:
		p = bpy.context.preferences.addons['cycles'].preferences
		p.compute_device_type = 'HIP'; p.refresh_devices ()
		gpus = [d for d in p.devices if d.type == 'HIP']
		for d in p.devices: d.use = d.type == 'HIP'
		if gpus:
			print ('PARTKIT device: GPU (%s)' % ', '.join (d.name for d in gpus))
			return 'GPU'
	except Exception as e:
		print ('PARTKIT device: no GPU (%s)' % e)
	print ('PARTKIT device: CPU (no HIP device)')
	return 'CPU'

def bake (part, sheet_name, size, work, samples=24, margin=6, region=(0.0, 0.0, 1.0, 1.0), extrusion=0.012, ray=0.035, ao_dist=0.6):
	"""Join the part's zone pieces into one object ('atlas'), lay their faces out on the sheet (the helpers'
	charts in metres, the rest unwrapped by angle; all packed at one texel density times each face's
	'dens'), and bake from the detailed twins (collection high): colour, normals, roughness, metalness,
	occlusion. Writes work/bake/<mesh>_<pass>.npy; partkit.py makes the sheet's maps from them.
	The atlas object replaces the zone pieces as the drawn mesh (its faces keep their labels)."""
	scn = bpy.context.scene
	lows = [o for o in part.col.objects if _drawn (o) and o.get ('orb_kind') == 'zone']
	lows.sort (key=lambda o: o.name)
	labels = []
	lflags = {}   # [fix by engine_kero_l] a label's flag (detail=True) survives the join into the atlas
	bm = bmesh.new ()
	lab = None
	for o in lows:
		l = o['orb_label']
		if l not in labels: labels.append (l)
		lflags[l] = lflags.get (l, int (o.get ('orb_flag', 0))) & int (o.get ('orb_flag', 0))
		n0 = len (bm.faces)
		bm.from_mesh (o.data)
		if lab is None: lab = bm.faces.layers.int.new ('label')
		bm.faces.ensure_lookup_table ()
		for f in bm.faces[n0:]: f[lab] = labels.index (l)
	lodkeep = bm.faces.layers.int.new ('lodkeep')
	bm.faces.ensure_lookup_table ()
	k = 0
	for o in lows:
		for f in range (len (o.data.polygons)):
			bm.faces[k][lodkeep] = 1 if o.get ('orb_lod', True) else 0
			k += 1
	me = bpy.data.meshes.new ('atlas')
	bm.to_mesh (me); bm.free ()
	for o in lows: bpy.data.objects.remove (o, do_unlink=True)
	at = bpy.data.objects.new ('atlas', me)
	part.col.objects.link (at)
	at['orb_groups'] = json.dumps (labels)
	at['orb_group_flags'] = json.dumps ([lflags.get (l, 0) for l in labels])   # [fix by engine_kero_l]
	at['orb_kind'] = 'sheet'; at['orb_index'] = 100
	sm = sheet (sheet_name)
	me.materials.clear (); me.materials.append (blender_material (sm))
	for p in me.polygons: p.material_index = 0
	part.sheet = (sheet_name, size)

	# the layout
	bpy.ops.object.select_all (action='DESELECT')
	at.select_set (True); bpy.context.view_layer.objects.active = at
	me.uv_layers.active = me.uv_layers['uv']
	bpy.ops.object.mode_set (mode='EDIT')
	b = bmesh.from_edit_mesh (me)
	chl = b.faces.layers.int['chart']
	any_free = False
	for f in b.faces:
		f.select = (f[chl] == 0)
		any_free = any_free or f.select
	b.select_flush_mode ()
	bmesh.update_edit_mesh (me)
	if any_free: bpy.ops.uv.smart_project (angle_limit=math.radians (66), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
	bpy.ops.mesh.select_all (action='SELECT')
	bpy.ops.uv.select_all (action='SELECT')
	bpy.ops.uv.average_islands_scale ()
	# (each face's density: its island scaled about its own centre - faces of one island share a value)
	b = bmesh.from_edit_mesh (me)
	uvl, dnl = b.loops.layers.uv['uv'], b.faces.layers.float['dens']
	if any (abs (f[dnl] - 1.0) > 1e-6 and f[dnl] > 0 for f in b.faces):
		seen = set ()
		for f0 in b.faces:
			if f0 in seen: continue
			isl, stack = [], [f0]
			seen.add (f0)
			while stack:
				f = stack.pop (); isl.append (f)
				for l in f.loops:
					for l2 in l.edge.link_loops:
						g = l2.face
						if g in seen: continue
						# (joined in the layout when the shared edge's ends agree)
						if (l2.vert == l.vert and (l2[uvl].uv - l[uvl].uv).length < 1e-6) or \
							(l2.link_loop_next.vert == l.vert and (l2.link_loop_next[uvl].uv - l[uvl].uv).length < 1e-6):
							seen.add (g); stack.append (g)
			d = isl[0][dnl]
			if d <= 0 or abs (d - 1.0) < 1e-6: continue
			us = [l[uvl].uv for f in isl for l in f.loops]
			c = sum (us, Vector ((0, 0))) / len (us)
			for f in isl:
				for l in f.loops: l[uvl].uv = c + (l[uvl].uv - c) * d
		bmesh.update_edit_mesh (me)
	bpy.ops.uv.pack_islands (rotate=True, margin=0.006, margin_method='FRACTION')
	bpy.ops.object.mode_set (mode='OBJECT')
	if region != (0.0, 0.0, 1.0, 1.0):
		x0, y0, x1, y1 = region
		for l in me.uv_layers['uv'].data: l.uv = (x0 + l.uv[0] * (x1 - x0), y0 + l.uv[1] * (y1 - y0))

	# the bakes
	scn.render.engine = 'CYCLES'
	scn.cycles.device = cycles_device ()
	scn.cycles.samples = samples
	scn.cycles.seed = 1; scn.cycles.use_animated_seed = False
	scn.cycles.use_denoising = False
	scn.cycles.use_adaptive_sampling = False
	scn.cycles.sampling_pattern = 'TABULATED_SOBOL' if 'TABULATED_SOBOL' in [e.identifier for e in type (scn.cycles).bl_rna.properties['sampling_pattern'].enum_items] else scn.cycles.sampling_pattern
	scn.render.threads_mode = 'FIXED'; scn.render.threads = int (os.environ.get ('PARTKIT_THREADS', 8))   # (PARTKIT_THREADS: lanes sharing a machine)
	rb = scn.render.bake
	rb.use_selected_to_active = True
	rb.cage_extrusion = extrusion; rb.max_ray_distance = ray
	rb.margin = margin; rb.margin_type = 'EXTEND'
	rb.use_clear = True
	rb.normal_space = 'TANGENT'
	bmat = at.data.materials[0]
	nt = bmat.node_tree
	tgt = nt.nodes.new ('ShaderNodeTexImage')
	nt.nodes.active = tgt
	highs = [o for o in part.high.objects if o.type == 'MESH']
	out = os.path.join (work, 'bake'); os.makedirs (out, exist_ok=True)
	import numpy as np
	def run (pass_name, btype, colour, **kw):
		img = bpy.data.images.new ('bake_' + pass_name, size, size, alpha=True, float_buffer=True)
		img.colorspace_settings.name = 'Non-Color'
		tgt.image = img
		bpy.ops.object.select_all (action='DESELECT')
		for o in highs: o.select_set (True)
		at.select_set (True); bpy.context.view_layer.objects.active = at
		if btype == 'DIFFUSE': rb.use_pass_direct = False; rb.use_pass_indirect = False; rb.use_pass_color = True
		bpy.ops.object.bake (type=btype, **kw)
		a = np.empty (size * size * 4, np.float32)
		img.pixels.foreach_get (a)
		a = a.reshape (size, size, 4)[::-1]          # (top row first)
		np.save (os.path.join (out, '%s_%s.npy' % (part.mesh, pass_name)), a if colour else a[..., :3].copy () if pass_name == 'normal' else a[..., [0, 3]].copy ())
		bpy.data.images.remove (img)
	def wire (node):
		for o in highs:
			for sl in o.material_slots:
				n = sl.material.node_tree
				src = n.nodes.get (node)
				outn = next (x for x in n.nodes if x.type == 'OUTPUT_MATERIAL')
				if src: n.links.new (src.outputs[0], outn.inputs['Surface'])
	run ('normal', 'NORMAL', False)
	run ('rough', 'ROUGHNESS', False)
	wire ('bake_colour'); run ('colour', 'EMIT', True)
	wire ('bake_metal'); run ('metal', 'EMIT', False)
	wire ('Principled BSDF')
	scn.cycles.samples = max (samples, 48)
	scn.world = scn.world or bpy.data.worlds.new ('w')
	scn.world.light_settings.distance = ao_dist
	run ('ao', 'AO', False)
	nt.nodes.remove (tgt)
	with open (os.path.join (out, part.mesh + '.json'), 'w') as f: json.dump ({'mesh': part.mesh, 'sheet': sheet_name, 'size': size, 'ao': kd.BAKED_AO}, f)
	return at


# ----------------------------------------------------------------------
# export: the scene's conventions to files

def _groups_of (col, lod):
	"""(label, material, vertices, triangles) lists of a collection's drawn objects, merged by material and
	label, in a fixed order"""
	deps = bpy.context.evaluated_depsgraph_get ()
	obs = sorted ((o for o in col.objects if _drawn (o)), key=lambda o: (o.get ('orb_index', 500), o.get ('orb_label', o.name), o.name))
	merged, order, flags = {}, [], {}
	def put (key, vtx, tri):
		if key not in merged: merged[key] = ([], []); order.append (key)
		gv, gt = merged[key]
		base = len (gv)
		gv.extend (vtx); gt.extend ((a + base, b + base, c + base) for a, b, c in tri)
	for ob in obs:
		if lod and not ob.get ('orb_lod', True): continue
		labels = json.loads (ob['orb_groups']) if 'orb_groups' in ob else None
		md = None
		if lod and len (ob.data.polygons) > 60 and ob.get ('orb_kind') != 'decal':
			if labels:
				# (pieces dropped at this level)
				bmx = bmesh.new (); bmx.from_mesh (ob.data)
				lk = bmx.faces.layers.int.get ('lodkeep')
				if lk: bmesh.ops.delete (bmx, geom=[f for f in bmx.faces if not f[lk]], context='FACES')
				tmp = bpy.data.meshes.new ('lodtmp'); bmx.to_mesh (tmp); bmx.free ()
				for m in ob.data.materials: tmp.materials.append (m)
				keep = ob.data; ob.data = tmp
			md = ob.modifiers.new ('lod', 'DECIMATE'); md.ratio = 0.25
			deps = bpy.context.evaluated_depsgraph_get ()
		mat = ob.material_slots[0].material if ob.material_slots else None
		if labels is None:
			g, _ = om._object_group (ob, deps)
			put ((ob.get ('orb_label', ob.name), mat), g.vtx, g.tri)
			flags[(ob.get ('orb_label', ob.name), mat)] = int (ob.get ('orb_flag', 0))
		else:
			gfl = json.loads (ob['orb_group_flags']) if 'orb_group_flags' in ob else [0] * len (labels)   # [fix by engine_kero_l]
			for label, fl, (vtx, tri) in zip (labels, gfl, _split_by_label (ob, deps, len (labels))):
				if tri: put ((label, mat), vtx, tri); flags[(label, mat)] = fl
		if md is not None:
			ob.modifiers.remove (md)
			if labels: old = ob.data; ob.data = keep; bpy.data.meshes.remove (old)
	return [(k[0], k[1], merged[k][0], merged[k][1], flags.get (k, 0)) for k in order]

def _split_by_label (ob, deps, n):
	"""an atlas object's triangles by its faces' label attribute (as om._object_group makes one group)"""
	ev = ob.evaluated_get (deps)
	me = ev.to_mesh ()
	me.calc_loop_triangles ()
	M = ob.matrix_world
	Nm = M.to_3x3 ().inverted_safe ().transposed ()
	uvl = me.uv_layers['uv'].data if 'uv' in me.uv_layers else me.uv_layers.active.data
	cn = me.corner_normals
	lab = me.attributes['label'].data
	out = [([], [], {}) for _ in range (n)]
	for t in me.loop_triangles:
		vtx, tris, index = out[lab[t.polygon_index].value]
		tri = []
		for li in t.loops:
			co = M @ me.vertices[me.loops[li].vertex_index].co
			nn = (Nm @ cn[li].vector).normalized ()
			u, v = uvl[li].uv
			key = (round (co.x, 5), round (co.y, 5), round (co.z, 5), round (nn.x, 3), round (nn.y, 3), round (nn.z, 3), round (u, 6), round (v, 6))
			k = index.get (key)
			if k is None:
				k = index[key] = len (vtx)
				vtx.append ((co.x, co.z, co.y, nn.x, nn.z, nn.y, u, 1.0 - v))
			tri.append (k)
		tris.append ((tri[0], tri[2], tri[1]))
	ev.to_mesh_clear ()
	return [(v, t) for v, t, _ in out]

def _clean (vtx, tri, min_area2=1e-14):
	"""degenerate triangles dropped (Orbiter does not draw them, and they break hull and tangent work)"""
	out = []
	for a, b, c in tri:
		if a == b or b == c or a == c: continue
		p, q, r = Vector (vtx[a][:3]), Vector (vtx[b][:3]), Vector (vtx[c][:3])
		if (q - p).cross (r - p).length_squared < min_area2: continue
		out.append ((a, b, c))
	return out

def write_mesh (col, path, lod=False):
	m = om.MeshFile ()
	mats, texs = {}, {}
	ntri = 0
	for label, bmat, vtx, tri, flag in _groups_of (col, lod):
		tri = _clean (vtx, tri)
		if not tri: continue
		g = om.Group ()
		g.label = label
		g.vtx = [tuple (v) for v in vtx]; g.tri = tri
		g.mat = g.tex = -1
		g.flag = flag
		if bmat is not None and bmat.get ('orb_mat_name'):
			name = bmat['orb_mat_name']
			if name not in mats:
				mt = om.Material (name)
				mt.diffuse, mt.ambient, mt.specular = list (bmat['orb_mat_diffuse']), list (bmat['orb_mat_ambient']), list (bmat['orb_mat_specular'])
				mt.power, mt.emissive = bmat['orb_mat_power'], list (bmat['orb_mat_emissive'])
				mats[name] = len (m.materials); m.materials.append (mt)
			g.mat = mats[name]
			t = bmat.get ('orb_tex')
			if t:
				if t not in texs: texs[t] = len (m.textures); m.textures.append ((t, ''))
				g.tex = texs[t]
			if list (bmat['orb_mat_diffuse'])[3] < 0.999: g.flag |= GRP_NOCOLLIDE
		if len (g.vtx) > kd.MAX_GROUP_VERTICES: raise SystemExit ('%s: group %s has %d vertices' % (col.name, label, len (g.vtx)))
		m.groups.append (g)
		ntri += len (tri)
	om.write_msh (path, m)
	return ntri, [g.label for g in m.groups]

def _frame (e):
	"""an empty's position, z axis and y axis in the part frame"""
	M = e.matrix_world
	R = M.to_3x3 ().normalized ()
	return rnd (B (M.translation)), rnd (B (R.col[2])), rnd (B (R.col[1]))

def export_collection (col):
	"""what the scene says about one size: nodes, hulls, volumes, element points, animations (the part
	file's fields that are read from the model)"""
	d = {}
	nodes, thr, td, lights, views, exh, panels, anims = [], [], [], [], [], [], [], {}
	for e in sorted ((o for o in col.objects if o.type == 'EMPTY'), key=lambda o: o.name):
		pos, z, y = _frame (e)
		p = e.name.split ('.')
		if p[0] == 'node': nodes.append ({'id': p[1], 'kind': p[2], 'pos': pos, 'dir': z, 'up': y, 'size': rnd (e['size'])})
		elif p[0] == 'thr':
			thr.append ({'id': p[1], 'pos': pos, 'dir': rnd ([-c for c in z]), 'group': e.get ('group', 'main')})
			if 'radius' in e: thr[-1]['radius'] = rnd (e['radius'])
		elif p[0] == 'td': td.append ({'id': p[1], 'pos': pos})
		elif p[0] == 'dock': d['dock'] = {'pos': pos, 'dir': z, 'up': y}
		elif p[0] == 'light': lights.append (dict ({'id': p[1], 'pos': pos, 'dir': z}, **{k: (list (e[k]) if hasattr (e[k], '__len__') and not isinstance (e[k], str) else e[k]) for k in e.keys () if not k.startswith ('_')}))
		elif p[0] == 'view': views.append ({'id': p[1], 'pos': pos, 'dir': z})
		elif p[0] == 'exhaust': exh.append ({'id': p[1], 'pos': pos, 'dir': z})
		elif p[0] == 'panel': panels.append ({'id': p[1], 'pos': pos, 'dir': z, 'up': y, 'size': [rnd (e['width']), rnd (e['height'])]})
		elif p[0] == 'anim':
			c = {'id': p[2], 'groups': json.loads (e['groups']), 'range': rnd (list (e['range']))}
			if 'angle' in e: c.update (type='rotate', ref=pos, axis=z, angle=rnd (e['angle']))
			elif 'scale' in e: c.update (type='scale', ref=pos, scale=rnd (list (e['scale'])))   # [kit-structure]
			else: c.update (type='translate', shift=rnd (list (e['shift'])))
			if 'parent' in e: c['parent'] = e['parent']
			anims.setdefault (p[1], []).append (c)
	if nodes: d['nodes'] = nodes
	if thr: d['thrusters'] = thr
	if td: d['touchdown'] = td
	if lights: d['lights'] = lights
	if views: d['views'] = views
	if exh: d['exhausts'] = exh
	if panels: d['panels'] = panels
	if anims: d['animations'] = [{'id': k, 'components': v} for k, v in sorted (anims.items ())]
	hulls = []
	for hc in col.children:
		if not hc.name.startswith ('hulls'): continue
		for o in sorted (hc.objects, key=lambda o: o.name):
			M = o.matrix_world
			hulls.append ([rnd (B (M @ v.co), 4) for v in o.data.vertices])
	d['hulls'] = hulls
	for o in col.objects:
		if o.type == 'MESH' and o.name.startswith ('volume.'):
			bm = bmesh.new (); bm.from_mesh (o.data)
			bmesh.ops.triangulate (bm, faces=bm.faces[:])
			d.setdefault ('volumes', {})[o.name.split ('.')[1]] = rnd (abs (bm.calc_volume ()), 3)
			bm.free ()
	return d

def export_part (part, out_root, work, data, lod1=False):
	"""a built part's files: Meshes/Kit/Stock/<mesh>.msh (and with lod1 its quarter-detail _lod1.msh: not part of
	the kit since M2a, the client draws none); returns its entry for the part file"""
	mdir = os.path.join (out_root, 'Meshes', 'Kit', kd.KIT)
	os.makedirs (mdir, exist_ok=True)
	tris, labels = write_mesh (part.col, os.path.join (mdir, part.mesh + '.msh'))
	e = export_collection (part.col)
	e['tris'] = tris
	if lod1: e['trisLod1'] = write_mesh (part.col, os.path.join (mdir, part.mesh + '_lod1.msh'), lod=True)[0]
	e['groups'] = labels
	if part.hull_exempt: e['hullExempt'] = True
	if part.sheet: e['sheet'] = part.sheet[0]
	e.update (data or {})
	return e

def reset_scene ():
	bpy.ops.wm.read_factory_settings (use_empty=True)
	for m in list (bpy.data.materials): bpy.data.materials.remove (m)

def run (module, out_root, work, blend_dir=None, only=None, lod1=False):
	"""build every size and look of a part type (parts/<type>.py): TYPE (the part file's type-level fields),
	REFS, sizes () -> [{id, title, ...}], build (part, size, look) -> the size's data"""
	global _work
	_work = work
	T_ = dict (module.TYPE)
	looks = list (T_.get ('looks', {None: None}).keys ())
	sizes = []
	for sz in module.sizes ():
		entry = {k: v for k, v in sz.items () if not k.startswith ('_')}
		meshes, per_look = {}, {}
		for look in looks:
			reset_scene ()
			for m in _all_mats: m._bl = None
			part = Part (T_['type'], sz['id'], look, cls=T_.get ('class', 'medium'))
			if only and only != part.mesh: continue
			data = module.build (part, sz, look)
			e = export_part (part, out_root, work, data, lod1)
			if blend_dir:
				os.makedirs (blend_dir, exist_ok=True)
				bpy.ops.wm.save_as_mainfile (filepath=os.path.join (blend_dir, part.mesh + '.blend'), compress=True)
			meshes[look] = 'Kit/%s/%s' % (kd.KIT, part.mesh)
			per_look[look] = e
			print ('PARTKIT %s: %d triangles%s, %d hulls' % (part.mesh, e['tris'], ' (lod1 %d)' % e['trisLod1'] if 'trisLod1' in e else '', len (e['hulls'])))
		if not per_look: continue
		if looks == [None]:
			entry.update (per_look[None])
			entry['mesh'] = meshes[None]
			entry['picture'] = '%s_%s.jpg' % (T_['type'], sz['id'])
		else:
			# (what differs between the looks is given per look, and listed)
			per = ['mesh', 'picture']
			entry['mesh'] = meshes
			entry['picture'] = {l: '%s_%s_%s.jpg' % (T_['type'], sz['id'], l[0]) for l in looks}
			for k in per_look[looks[0]]:
				vals = [per_look[l].get (k) for l in looks]
				if all (v == vals[0] for v in vals): entry[k] = vals[0]
				else: entry[k] = dict (zip (looks, vals)); per.append (k)
			entry['perLook'] = per
		sizes.append (entry)
	T_['version'] = kd.VERSION
	T_['refs'] = [{'title': t, 'url': u} for t, u in getattr (module, 'REFS', [])]
	T_['sizes'] = sizes
	return T_

_all_mats = []
_Mat_init = Mat.__init__
def _mat_init (self, *a, **k):
	_Mat_init (self, *a, **k)
	_all_mats.append (self)
Mat.__init__ = _mat_init
_all_mats.append (DECAL)


def dumps (o, ind=0):
	"""JSON as the part files are written: objects one key a line, arrays of numbers (and of short arrays) on one line"""
	sp = '  ' * ind
	def flat (x):
		return isinstance (x, (int, float, str, bool)) or x is None or (isinstance (x, list) and all (isinstance (c, (int, float)) for c in x))
	if isinstance (o, dict):
		if not o: return '{}'
		small = all (flat (v) and not isinstance (v, list) for v in o.values ()) and len (o) <= 4
		if small: return '{ ' + ', '.join ('%s: %s' % (json.dumps (str (k)), dumps (v)) for k, v in o.items ()) + ' }'
		return '{\n' + ',\n'.join ('%s  %s: %s' % (sp, json.dumps (str (k)), dumps (v, ind + 1)) for k, v in o.items ()) + '\n' + sp + '}'
	if isinstance (o, (list, tuple)):
		if all (flat (c) and not isinstance (c, list) for c in o): return '[' + ', '.join (dumps (c) for c in o) + ']'
		if all (isinstance (c, list) and flat (c) for c in o): return '[' + ', '.join (dumps (c) for c in o) + ']'
		return '[\n' + ',\n'.join (sp + '  ' + dumps (c, ind + 1) for c in o) + '\n' + sp + ']'
	if isinstance (o, float):
		r = repr (round (o, 6))
		return r[:-2] if r.endswith ('.0') else r
	return json.dumps (o)
