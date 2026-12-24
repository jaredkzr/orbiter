# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The mascot for the game: Meshes/DeltaGliderV/loose_capybara.msh and Textures/DeltaGliderV/dgvl_capybara*.dds, from capybara.blend
(dgv_capybara.py): each piece made light, all on one sheet, colour, relief and gloss baked from the full one.
blender -b --factory-startup -P dgv_capybara_game.py -- <work dir>, then ddsenc.py on the four pictures (see README.md)

The mesh's frame: metres, x right, y up, z ahead (its face looks aft), 0 its centre of mass."""

import math, os, sys
import bpy
import numpy as np
from mathutils import Vector
HERE = os.path.dirname (os.path.abspath (__file__)); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..')); sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om

work = os.path.abspath (sys.argv[sys.argv.index ('--') + 1]); bpy.ops.wm.open_mainfile (filepath=os.path.join (work, 'capybara.blend')); sc = bpy.context.scene
SIZE, MID, SCALE = 1024, Vector ((0, -.75, 6.3)), .0080          # (cm to m, and a little smaller: 11 cm from its seat to the helmet's top)
O = bpy.data.objects; CLOTH = [o.name for o in O if o.name.startswith (('Mouth', 'Smile', 'Belly', 'Toe', 'Nostrils'))]
KEEP = {'Plush': 3600, 'Eyes': 260, 'Shell': 1500, 'Rim': 1100, 'Neck': 900, 'NeckBand': 620, 'NeckLow': 620, 'Ear1': 340, 'Ear-1': 340, 'Eyelet': 260, 'Stripe': 260}
for o in list (O):
	if o.type != 'MESH': O.remove (o)
def select (l, act): [x.select_set (x in l) for x in bpy.context.view_layer.objects]; bpy.context.view_layer.objects.active = act
low = {}
for n, k in KEEP.items ():
	o = O[n].copy (); o.data = O[n].data.copy (); o.name = 'low.' + n; sc.collection.objects.link (o); select ([o], o); bpy.ops.object.convert (target='MESH')
	m = o.modifiers.new ('t', 'TRIANGULATE'); bpy.ops.object.modifier_apply (modifier=m.name); t = len (o.data.polygons)
	if t > k: m = o.modifiers.new ('d', 'DECIMATE'); m.ratio = k / t; m.use_symmetry = n == 'Plush'; m.symmetry_axis = 'X'; bpy.ops.object.modifier_apply (modifier=m.name)
	m = o.modifiers.new ('t', 'TRIANGULATE'); bpy.ops.object.modifier_apply (modifier=m.name); low[n] = o
	for p in o.data.polygons: p.use_smooth = True
	if n in ('Rim', 'Stripe', 'Shell') or n.startswith ('Ear'): bpy.ops.object.shade_smooth_by_angle (angle=math.radians (50))
	[o.data.uv_layers.remove (u) for u in list (o.data.uv_layers)]; o.data.uv_layers.new (name='UV')
# one sheet: the cloth and the shell get the room, the rings what is left
L = list (low.values ()); select (L, low['Plush']); bpy.ops.object.mode_set (mode='EDIT'); bpy.ops.mesh.select_all (action='SELECT'); bpy.ops.uv.smart_project (angle_limit=math.radians (62), island_margin=.004); bpy.ops.object.mode_set (mode='OBJECT')
for n, o in low.items ():
	k = {'Plush': 1.5, 'Shell': .55, 'Eyes': 1.2}.get (n, .8); u = o.data.uv_layers[0].data
	for d in u: d.uv = d.uv * k
bpy.ops.object.mode_set (mode='EDIT'); bpy.ops.mesh.select_all (action='SELECT'); bpy.ops.uv.select_all (action='SELECT'); bpy.ops.uv.pack_islands (margin=.005); bpy.ops.object.mode_set (mode='OBJECT')
img = {k: bpy.data.images.new (k, SIZE, SIZE, float_buffer=True, is_data=k != 'col') for k in ('col', 'norm', 'rough')}
bm = bpy.data.materials.new ('bake'); bm.use_nodes = True; tn = bm.node_tree.nodes.new ('ShaderNodeTexImage'); bm.node_tree.nodes.active = tn
for o in L: o.data.materials.clear (); o.data.materials.append (bm); [setattr (p, 'material_index', 0) for p in o.data.polygons]
sc.render.engine = 'CYCLES'; sc.cycles.samples = 8; sc.render.threads_mode = 'FIXED'; sc.render.threads = 6; b = sc.render.bake; b.use_selected_to_active = True; b.margin = 6; b.use_clear = False; b.normal_g = 'NEG_Y'; b.use_pass_direct = b.use_pass_indirect = False; b.use_pass_color = True
METAL = ('Rim', 'NeckLow', 'Eyelet')
for m in bpy.data.materials:          # (a metal has no diffuse colour to bake: baked as paint, its metalness is written below)
	if m.use_nodes:
		for q in m.node_tree.nodes:
			if q.type == 'BSDF_PRINCIPLED': q.inputs['Metallic'].default_value = 0; q.inputs['Sheen Weight'].default_value = 0
for n, o in low.items ():
	hi = [O[n]] + ([O[c] for c in CLOTH] if n == 'Plush' else []); select (hi + [o], o); b.cage_extrusion = .16 if n == 'Plush' else .06; b.max_ray_distance = .40 if n == 'Plush' else .15
	for k, t in (('col', 'DIFFUSE'), ('norm', 'NORMAL'), ('rough', 'ROUGHNESS')): tn.image = img[k]; bpy.ops.object.bake (type=t)
px = {k: np.array (i.pixels[:], np.float32).reshape (SIZE, SIZE, 4)[::-1, :, :3] for k, i in img.items ()}          # (top row first)
# metalness: the triangles of the metal rings on the sheet
metal = np.zeros ((SIZE, SIZE), np.float32); yy, xx = np.mgrid[0:SIZE, 0:SIZE]
def fill (a, uv):
	p = np.array ([(u * SIZE, (1 - v) * SIZE) for u, v in uv]); lo = np.maximum (p.min (0).astype (int) - 3, 0); hi = np.minimum (p.max (0).astype (int) + 4, SIZE); X, Y = xx[lo[1]:hi[1], lo[0]:hi[0]] + .5, yy[lo[1]:hi[1], lo[0]:hi[0]] + .5
	d = [((p[(i + 1) % 3][0] - p[i][0]) * (Y - p[i][1]) - (p[(i + 1) % 3][1] - p[i][1]) * (X - p[i][0])) / (np.hypot (*(p[(i + 1) % 3] - p[i])) + 1e-9) for i in range (3)]; s = np.sign (np.cross (p[1] - p[0], p[2] - p[0])) or 1; a[lo[1]:hi[1], lo[0]:hi[0]][np.min ([q * s for q in d], 0) > -2.5] = 1
for n in METAL:
	o = low[n]; u = o.data.uv_layers[0].data
	for p in o.data.polygons: fill (metal, [u[i].uv for i in p.loop_indices])
srgb = lambda c: np.where (c <= .0031308, c * 12.92, 1.055 * np.clip (c, 1e-9, None) ** (1 / 2.4) - .055)
def save (name, a):
	i = bpy.data.images.new (name, SIZE, SIZE, is_data=True); q = np.ones ((SIZE, SIZE, 4), np.float32); q[..., :3] = np.clip (a if a.ndim == 3 else np.stack ([a] * 3, -1), 0, 1); i.pixels.foreach_set (q[::-1].ravel ()); i.filepath_raw = os.path.join (work, name + '.png'); i.file_format = 'PNG'; i.save ()
flat = px['norm'].sum (-1) < .1; px['norm'][flat] = (.5, .5, 1)
bare = px['rough'].sum (-1) <= 0; px['col'][bare] = px['col'][~bare].mean (0); px['rough'][bare] = .7          # (nothing dark to bleed in from between the pieces)
save ('dgvl_capybara', srgb (px['col'])); save ('dgvl_capybara_norm', px['norm']); save ('dgvl_capybara_rghn', 1 - px['rough'].mean (-1)); save ('dgvl_capybara_metal', metal)

# ---------------------------------------------------------------- the mesh: the toy, the visor
m = om.MeshFile ()
def group (label, objs, mat, tex, near=None):
	g = om.Group (); g.label = label; g.flag = 0x08000000; g.mat, g.tex = mat, tex; ix = {}
	for o in objs:
		me = o.data; uv = me.uv_layers[0].data if me.uv_layers else None; me.calc_loop_triangles (); nn = me.corner_normals
		for t in me.loop_triangles:
			q = []
			for l in t.loops:
				c = (me.vertices[me.loops[l].vertex_index].co - MID) * SCALE; n = nn[l].vector; w = uv[l].uv if uv else (0, 0); v = tuple (round (float (a), 6) + 0.0 for a in (c.x, c.z, c.y, n.x, n.z, n.y, w[0], 1 - w[1])); q.append (ix.setdefault (v, len (ix)))
			if len (set (q)) == 3: g.tri.append ((q[0], q[2], q[1]))          # (y and z changed places: a mirror)
	g.vtx = list (ix); m.groups.append (g); print ('%s: %d corners, %d triangles' % (label, len (g.vtx), len (g.tri)))
def material (name, d, a, s, p): q = om.Material (name); q.diffuse = q.ambient = [*d, a]; q.specular = [*s, 1.0]; q.power = p; q.emissive = [0, 0, 0, 1.0]; m.materials.append (q)
material ('toy', (1, 1, 1), 1, (.2, .2, .2), 20); material ('visor', (.10, .11, .12), .05, (1, 1, 1), 80); m.textures.append (('DeltaGliderV/dgvl_capybara.dds', ''))
group ('Toy', L, 0, 0)
v = O['Visor']; select ([v], v); bpy.ops.object.convert (target='MESH'); q = v.modifiers.new ('t', 'TRIANGULATE'); bpy.ops.object.modifier_apply (modifier=q.name); q = v.modifiers.new ('d', 'DECIMATE'); q.ratio = min (1, 1000 / len (v.data.polygons)); bpy.ops.object.modifier_apply (modifier=q.name)
[v.data.uv_layers.remove (u) for u in list (v.data.uv_layers)]; group ('Visor', [v], 1, -1); om.write_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'loose_capybara.msh'), m)
# where its cord is tied, in that frame
C, R = Vector ((0, -.95, 9.05)), 4.75; e = (C + Vector ((0, .55, R * .993 + .70)) - MID) * SCALE; print ('EYE {%.4f, %.4f, %.4f}' % (e.x, e.z, e.y))
a = np.array ([x[:3] for g in m.groups for x in g.vtx]); print ('from', a.min (0), 'to', a.max (0))
