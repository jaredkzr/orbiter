# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The cabin's mascot: a small stuffed capybara in a space helmet, hung on a cord. Modelled in centimetres, face to -y, z up.
blender -b --factory-startup -P dgv_capybara.py -- <work dir>   (writes capybara.blend and the pictures)"""

import math, os, sys
import bpy, bmesh
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree

work = os.path.abspath (sys.argv[sys.argv.index ('--') + 1]); os.makedirs (work, exist_ok=True)
bpy.ops.wm.read_factory_settings (use_empty=True); sc = bpy.context.scene; sc.render.threads_mode = 'FIXED'; sc.render.threads = 6

def add (name, bm):
	me = bpy.data.meshes.new (name); bm.to_mesh (me); bm.free (); ob = bpy.data.objects.new (name, me); sc.collection.objects.link (ob)
	for p in me.polygons: p.use_smooth = True
	return ob
def ball (bm, c, r, e=1.0, seg=32, rot=None):
	"""an ellipsoid; e < 1: squarer"""
	g = bmesh.ops.create_uvsphere (bm, u_segments=seg, v_segments=seg // 2, radius=1)['verts']; p = lambda v: math.copysign (abs (v) ** e, v)
	for v in g:
		q = Vector ((p (v.co.x) * r[0], p (v.co.y) * r[1], p (v.co.z) * r[2]))
		if rot: q.rotate (rot)
		v.co = q + Vector (c)
	return g
def limb (bm, a, b, ra, rb, n=14):
	for i in range (n + 1): t = i / n; c = Vector (a).lerp (Vector (b), t); r = ra + (rb - ra) * t; ball (bm, c, (r, r, r), seg=20)
def mat (name, col, rough=.8, **k):
	m = bpy.data.materials.new (name); m.use_nodes = True; b = next (n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'); b.inputs['Base Color'].default_value = (*col, 1); b.inputs['Roughness'].default_value = rough
	for q, v in k.items (): b.inputs[q.replace ('_', ' ')].default_value = v
	return m

# ---------------------------------------------------------------- the toy: soft shapes grown together
from mathutils import Euler
bm = bmesh.new ()
ball (bm, (0, -.05, 3.35), (3.35, 2.95, 3.35)); ball (bm, (0, -.5, 2.9), (3.15, 2.9, 2.75))          # body, belly
limb (bm, (0, -.3, 6.0), (0, -.4, 7.6), 2.2, 2.2, 6)          # neck
ball (bm, (0, -.5, 8.75), (2.35, 2.75, 2.15), .92); ball (bm, (0, -3.0, 8.25), (1.72, 1.75, 1.50), .72, rot=Euler ((.10, 0, 0)))          # head, and the long blunt muzzle that makes it a capybara
ball (bm, (0, -1.9, 8.55), (1.95, 1.7, 1.75), .85)
for s in (-1, 1):
	ball (bm, (s * 1.72, .85, 10.55), (.62, .38, .72), rot=Euler ((-.25, s * .35, s * .5)))
	limb (bm, (s * 2.45, -.7, 5.5), (s * 2.75, -3.0, 3.9), 1.12, .92)
	limb (bm, (s * 1.9, -1.8, 1.45), (s * 2.55, -4.7, 1.35), 1.45, 1.20); ball (bm, (s * 2.62, -5.2, 1.75), (1.12, .85, 1.45))
body = add ('Plush', bm)
def apply (ob, kind, **k):
	bpy.context.view_layer.objects.active = ob; ob.select_set (True); m = ob.modifiers.new (kind, kind)
	for q, v in k.items (): setattr (m, q, v)
	bpy.ops.object.modifier_apply (modifier=m.name); ob.select_set (False)
apply (body, 'REMESH', mode='VOXEL', voxel_size=.13); apply (body, 'SMOOTH', factor=.6, iterations=9)
me = body.data
for v in me.vertices:          # stuffing: a little lumpy; a seam down the middle and round the neck drawn in
	n = v.normal; c = v.co; d = .05 * noise.noise (c * .55) + .022 * noise.noise (c * 1.7)
	d -= .085 * math.exp (-(c.x / .10) ** 2) * (1 if c.z < 7 or c.y > -1.5 or n.z > .2 else 0)
	v.co = c + n * d
apply (body, 'DECIMATE', ratio=min (1, 11000 / max (1, len (me.polygons) * 2)))
for p in body.data.polygons: p.use_smooth = True
tree = BVHTree.FromObject (body, bpy.context.evaluated_depsgraph_get ())
def on (o, d, up=0):
	h = tree.ray_cast (Vector (o), Vector (d).normalized ()); return h[0] + h[1] * up, h[1]

# colours: reddish brown, the muzzle's front and the paws dark, belly and cheeks lighter
at = body.data.color_attributes.new ('Col', 'FLOAT_COLOR', 'POINT'); mixc = lambda a, b, t: [p + (q - p) * max (0, min (1, t)) for p, q in zip (a, b)]
for i, v in enumerate (body.data.vertices):
	c = v.co; k = [.300, .150, .068]
	k = mixc (k, (.43, .255, .135), (1.6 - abs (c.x)) * .55 * (1 if c.y < -.5 and 1.2 < c.z < 6 else 0)); k = mixc (k, (.38, .215, .11), (c.y * -1 - .5) * .35 if 7 < c.z < 8.2 and c.y > -3 else 0)
	k = mixc (k, (.075, .040, .024), (-c.y - 3.35) * .9 if c.z > 6.8 else 0); k = mixc (k, (.085, .045, .026), (-c.y - 4.55) * 1.1 if c.z < 4 else 0); k = mixc (k, (.085, .045, .026), (3.95 - c.z) * 1.2 - abs (c.y + 3.2) * .5 if abs (c.x) > 2 and c.z > 2.9 and c.y < -2.2 else 0)
	k = mixc (k, (.12, .06, .035), .7 if c.z > 10.55 and abs (c.x) > 1.2 and v.normal.y < -.2 else 0); s = 1 + .22 * noise.noise (c * 1.1); at.data[i].color = [q * s for q in k] + [1]
fur = mat ('Plush', (1, 1, 1), .95, Sheen_Weight=.55, Sheen_Roughness=.45); N = fur.node_tree.nodes; L = fur.node_tree.links; bs = next (n for n in N if n.type == 'BSDF_PRINCIPLED')
a = N.new ('ShaderNodeVertexColor'); a.layer_name = 'Col'; tc = N.new ('ShaderNodeTexCoord'); nz = N.new ('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 7.5; nz.inputs['Detail'].default_value = 5; L.new (tc.outputs['Object'], nz.inputs['Vector'])
mr = N.new ('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = .3; mr.inputs['From Max'].default_value = .7; mr.inputs['To Min'].default_value = .62; mr.inputs['To Max'].default_value = 1.25; L.new (nz.outputs['Fac'], mr.inputs['Value'])
mu = N.new ('ShaderNodeVectorMath'); mu.operation = 'SCALE'; L.new (a.outputs['Color'], mu.inputs[0]); L.new (mr.outputs['Result'], mu.inputs['Scale']); L.new (mu.outputs[0], bs.inputs['Base Color'])
bp = N.new ('ShaderNodeBump'); bp.inputs['Strength'].default_value = .55; bp.inputs['Distance'].default_value = .08; L.new (nz.outputs['Fac'], bp.inputs['Height']); L.new (bp.outputs['Normal'], bs.inputs['Normal']); body.data.materials.append (fur)

# ---------------------------------------------------------------- what is sewn on
thread, bead, dark = mat ('Thread', (.045, .024, .016), .8), mat ('Bead', (.006, .005, .005), .12), mat ('Nose', (.018, .011, .009), .6)
bm = bmesh.new ()
for s in (-1, 1): p, n = on ((s * 6, -2.05, 9.42), (-1 * s, .12, 0)); ball (bm, p - n * .06, (.31, .31, .31), seg=24)
add ('Eyes', bm).data.materials.append (bead)
bm = bmesh.new ()
for s in (-1, 1): p, n = on ((s * .62, -8, 8.95), (0, 1, 0)); ball (bm, p, (.27, .10, .17), seg=16, rot=Euler ((0, s * .5, 0)))
add ('Nostrils', bm).data.materials.append (dark)
def sew (name, pts, m, r=.055, long=.30, gap=.12):
	"""stitches along points on the cloth"""
	bm = bmesh.new (); run = 0.0
	for (p, n), (q, k) in zip (pts, pts[1:]):
		d = (q - p).length
		if run % (long + gap) < long: limb (bm, p + n * .02, q + k * .02, r, r, 1) if d < .5 else None
		run += d
	o = add (name, bm); o.data.materials.append (m)
sew ('Mouth', [on ((0, -8, z), (0, 1, 0)) for z in [8.75 - i * .06 for i in range (13)]], thread, .05, 9, 0)
for s in (-1, 1): sew ('Smile%d' % s, [on ((s * t, -8, 8.0 - .28 * math.sin (t * 2.3)), (0, 1, 0)) for t in [i * .06 for i in range (19)]], thread, .05, 9, 0)
sew ('Belly', [on ((0, -9, 5.2 - i * .06), (0, 1, 0)) for i in range (62)], mat ('SeamThread', (.16, .085, .045), .9), .042, .22, .13)
for s in (-1, 1):
	for k in (-.42, 0, .42): sew ('Toe%d%.1f' % (s, k), [on ((s * 2.62 + k, -9, 2.35 - i * .06), (0, 1, 0)) for i in range (9)], thread, .045, 9, 0)

# ---------------------------------------------------------------- the helmet
C, R = Vector ((0, -.95, 9.05)), 4.75; Z0 = 5.95; white, clear, ring, orange, cord = mat ('Shell', (.80, .80, .78), .35), mat ('Visor', (1, 1, 1), .02, Transmission_Weight=1, IOR=1.03), mat ('Ring', (.45, .46, .48), .28, Metallic=1), mat ('Orange', (.80, .17, .02), .5), mat ('Cord', (.65, .62, .52), .9)
FN = Vector ((0, -.93, .37)).normalized (); CUT = -.05          # (the visor: what looks ahead of this plane)
def dome (name, r, ahead, m):
	bm = bmesh.new (); bmesh.ops.create_uvsphere (bm, u_segments=72, v_segments=44, radius=r)
	for v in bm.verts: v.co += C
	for co, no in ((C + FN * CUT, FN * (-1 if ahead else 1)), (Vector ((0, 0, Z0)), Vector ((0, 0, -1)))): bmesh.ops.bisect_plane (bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=co, plane_no=no, clear_outer=True)
	o = add (name, bm); o.data.materials.append (m); return o
apply (dome ('Shell', R, False, white), 'SOLIDIFY', thickness=.22); dome ('Visor', R - .06, True, clear)
def hoop (name, c, n, r, sec, m, keep=None, k=96):
	"""a ring of a section (out, along) about n"""
	u = n.orthogonal ().normalized (); w = n.cross (u); bm = bmesh.new (); V = []
	for i in range (k): t = 2 * math.pi * i / k; d = u * math.cos (t) + w * math.sin (t); V.append ([bm.verts.new (c + d * (r + a) + n * b) for a, b in sec])
	for i in range (k):
		for j in range (len (sec)): a, b = V[i], V[(i + 1) % k]; q = (j + 1) % len (sec); bm.faces.new ((a[j], b[j], b[q], a[q]))
	if keep: bmesh.ops.bisect_plane (bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=keep[0], plane_no=keep[1], clear_outer=True)
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:]); o = add (name, bm); o.data.materials.append (m)
soft = lambda a, b, n=16: [(a * math.copysign (abs (math.cos (t)) ** .6, math.cos (t)), b * math.copysign (abs (math.sin (t)) ** .6, math.sin (t))) for t in [2 * math.pi * i / n for i in range (n)]]
hoop ('Rim', C + FN * CUT, FN, R * math.sqrt (1 - (CUT / R) ** 2) + .02, soft (.20, .26), ring, (Vector ((0, 0, Z0)), Vector ((0, 0, -1))))
rn = math.sqrt (R * R - (C.z - Z0) ** 2); nc = Vector ((0, C.y, Z0)); up = Vector ((0, 0, 1))
hoop ('Neck', nc, up, rn, soft (.36, .42), white); hoop ('NeckBand', nc - up * .52, up, rn - .04, soft (.30, .22), orange); hoop ('NeckLow', nc - up * .82, up, rn - .12, soft (.28, .14), ring)
for s in (-1, 1):          # the ear pieces, turned
	bm = bmesh.new (); c = C + Vector ((s * (R - .12), .75, .1)); prof = ((1.15, 0), (1.15, .32), (1.02, .46), (.62, .46), (.58, .36), (.0, .36)); V = []
	for r, h in prof: V.append ([bm.verts.new (c + Vector ((s * h, r * math.cos (t), r * math.sin (t)))) for t in [2 * math.pi * i / 40 for i in range (40)]] if r else [bm.verts.new (c + Vector ((s * h, 0, 0)))])
	for a, b in zip (V, V[1:]):
		for i in range (40): j = (i + 1) % 40; bm.faces.new ((a[i], a[j], b[j], b[i]) if len (b) > 1 else (a[i], a[j], b[0]))
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:]); o = add ('Ear%d' % s, bm); o.data.materials.append (white); apply (o, 'BEVEL', width=.05, segments=2, limit_method='ANGLE')
top = C + Vector ((0, .55, R * .993)); hoop ('Eyelet', top + Vector ((0, 0, .38)), Vector ((0, 1, 0)), .36, soft (.09, .09, 10), ring, k=32)
bm = bmesh.new (); limb (bm, top + Vector ((0, 0, .72)), top + Vector ((0, 0, 9)), .085, .085, 60); add ('Cord', bm).data.materials.append (cord)
# a stripe over the shell, and a patch on the chest side of it
hoop ('Stripe', C + Vector ((0, 0, 0)), Vector ((1, 0, 0)), R + .012, [(0, -.42), (.012, -.42), (.012, .42), (0, .42)], orange, (C + FN * (CUT - .25), FN))
tri = sum (len (p.vertices) - 2 for o in bpy.data.objects for p in o.data.polygons); print ('capybara: %d triangles, %d of them cloth' % (tri, len (body.data.polygons)))
bpy.ops.wm.save_as_mainfile (filepath=os.path.join (work, 'capybara.blend'), compress=True)

# ---------------------------------------------------------------- pictures
w = bpy.data.worlds.new ('w'); sc.world = w; w.use_nodes = True; next (n for n in w.node_tree.nodes if n.type == 'BACKGROUND').inputs[0].default_value = (.30, .33, .37, 1)
def lamp (loc, e, size, col=(1, 1, 1)): l = bpy.data.lights.new ('l', 'AREA'); l.energy = e; l.size = size; l.color = col; o = bpy.data.objects.new ('l', l); o.location = loc; o.rotation_euler = (Vector ((0, -1, 7)) - Vector (loc)).to_track_quat ('-Z', 'Y').to_euler (); sc.collection.objects.link (o)
lamp ((-22, -26, 28), 9000, 12, (1, .95, .88)); lamp ((28, -14, 12), 3000, 16, (.8, .9, 1)); lamp ((6, 26, 24), 6000, 10)
cam = bpy.data.cameras.new ('c'); co = bpy.data.objects.new ('c', cam); sc.collection.objects.link (co); sc.camera = co; cam.lens = 70
sc.render.engine = 'CYCLES'; sc.cycles.samples = 48; sc.cycles.use_denoising = True; sc.render.resolution_x, sc.render.resolution_y = 720, 900
for n, p in (('front', (0, -46, 11)), ('three', (-29, -36, 15)), ('side', (-46, -4, 10)), ('back', (26, 38, 17))):
	co.location = p; co.rotation_euler = (Vector ((0, -1, 7.4)) - Vector (p)).to_track_quat ('-Z', 'Y').to_euler (); sc.render.filepath = os.path.join (work, n + '.png'); bpy.ops.render.render (write_still=True)
