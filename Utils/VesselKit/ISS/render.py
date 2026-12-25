# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A picture of the station without the game (Blender in the background, Cycles on the CPU):

    blender -b --factory-startup -P Utils/VesselKit/ISS/render.py -- <iss.npz> <png dir> <out dir> [view ..]

iss.npz: build.py --npz; the pictures of the textures: paint.py --work."""

import bpy, math, os, sys
import numpy as np
from mathutils import Vector

npz, tex, out, *want = sys.argv[sys.argv.index ('--') + 1:]
VIEWS = {   # eye, target (Orbiter's frame), lens angle, sun direction (towards it)
	'front': ((14, 10, 95), (0, -3, 0), 40, (0.3, 0.7, 0.65)), 'near': ((9, -2, 31), (0, -5, 5), 50, (0.5, 0.7, 0.5)), 'dock': ((3, -8, 24), (0, -5.6, 8), 50, (0.4, 0.7, 0.6)),
	'below': ((14, -45, 25), (0, -5, -5), 45, (0.45, -0.7, 0.5)), 'rus': ((-22, 6, -50), (0, -6, -22), 50, (-0.6, 0.6, -0.5)), 'top': ((-25, 50, 30), (0, 0, 0), 50, (0.3, 0.8, 0.4)),
	'truss': ((14, 3, 15), (12, -1, 0), 55, (0.2, 0.6, 0.7)), 'cupola': ((4, -15, 8), (0, -11.5, -2), 50, (0.4, -0.3, 0.8)), 'kibo': ((-14, -1, 24), (-9, -4, 10), 55, (0.3, 0.6, 0.7)), 'quest': ((13, -3, 6), (4, -5, -3.8), 50, (0.4, 0.6, 0.7)),
	'wing': ((22, 14, 30), (40, -1, 12), 50, (0.3, 0.8, 0.4)), 'nauka': ((9, -17, -38), (0, -11, -24), 50, (0.5, 0.3, -0.7)), 'rad': ((20, 14, -32), (12, -1, -10), 50, (0.3, 0.8, -0.4)),
}
C = lambda v: Vector ((v[0], v[2], v[1]))
bpy.ops.wm.read_factory_settings (use_empty=True); S = bpy.context.scene; S.render.engine = 'CYCLES'; S.cycles.device = 'CPU'; S.cycles.samples = 24; S.cycles.use_denoising = True; S.cycles.max_bounces = 4
S.render.resolution_x, S.render.resolution_y = 1600, 900; S.view_settings.view_transform = 'AgX'; S.view_settings.look = 'AgX - Medium High Contrast'
W = bpy.data.worlds.new ('w'); S.world = W; W.use_nodes = True; nt = W.node_tree; bg = next (n for n in nt.nodes if n.type == 'BACKGROUND')
g = nt.nodes.new ('ShaderNodeTexGradient'); t = nt.nodes.new ('ShaderNodeTexCoord'); m = nt.nodes.new ('ShaderNodeMapping'); m.inputs['Rotation'].default_value = (0, math.pi / 2, 0); r = nt.nodes.new ('ShaderNodeValToRGB')
nt.links.new (t.outputs['Generated'], m.inputs['Vector']); nt.links.new (m.outputs['Vector'], g.inputs['Vector']); nt.links.new (g.outputs['Color'], r.inputs['Fac']); r.color_ramp.elements[0].color = (0.004, 0.004, 0.004, 1); r.color_ramp.elements[1].color = (0.25, 0.4, 0.65, 1); r.color_ramp.elements[0].position = 0.25; r.color_ramp.elements[1].position = 0.4
nt.links.new (r.outputs['Color'], bg.inputs['Color']); bg.inputs['Strength'].default_value = 1.0
D = np.load (npz); mats = {}
def material (name, sm, me):
	if name in mats: return mats[name]
	M = mats[name] = bpy.data.materials.new (name); M.use_nodes = True; n = M.node_tree; b = next (x for x in n.nodes if x.type == 'BSDF_PRINCIPLED'); M.use_backface_culling = False
	def img (tag, data):
		p = os.path.join (tex, name + tag + '.png')
		if not os.path.exists (p): return None
		i = n.nodes.new ('ShaderNodeTexImage'); i.image = bpy.data.images.load (p); i.image.colorspace_settings.is_data = data; return i
	c = img ('', False); n.links.new (c.outputs['Color'], b.inputs['Base Color']); b.inputs['Metallic'].default_value = me; b.inputs['Roughness'].default_value = 1 - sm
	q = img ('_norm', True)
	if q:   # (+v points down in the picture: Blender's +y is up)
		sep = n.nodes.new ('ShaderNodeSeparateColor'); com = n.nodes.new ('ShaderNodeCombineColor'); inv = n.nodes.new ('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0; nm = n.nodes.new ('ShaderNodeNormalMap')
		n.links.new (q.outputs['Color'], sep.inputs[0]); n.links.new (sep.outputs[0], com.inputs[0]); n.links.new (sep.outputs[1], inv.inputs[1]); n.links.new (inv.outputs[0], com.inputs[1]); n.links.new (sep.outputs[2], com.inputs[2]); n.links.new (com.outputs[0], nm.inputs['Color']); n.links.new (nm.outputs[0], b.inputs['Normal'])
	q = img ('_rghn', True)
	if q: inv = n.nodes.new ('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0; n.links.new (q.outputs['Color'], inv.inputs[1]); n.links.new (inv.outputs[0], b.inputs['Roughness'])
	q = img ('_metal', True)
	if q: n.links.new (q.outputs['Color'], b.inputs['Metallic'])
	return M
for i in range (int (D['n'])):
	v, t = D['v%d' % i], D['t%d' % i][:, ::-1]; me = bpy.data.meshes.new ('g%d' % i); me.from_pydata (v[:, [0, 2, 1]].tolist (), [], t.tolist ()); uv = me.uv_layers.new (); q = v[t.ravel (), 6:8].copy (); q[:, 1] = 1 - q[:, 1]
	if len (uv.data) != len (q): print ('group', i, 'lost triangles'); continue
	uv.data.foreach_set ('uv', q.astype (np.float32).ravel ()); me.polygons.foreach_set ('use_smooth', [True] * len (me.polygons)); me.normals_split_custom_set_from_vertices (v[:, [3, 5, 4]].tolist ()); me.materials.append (material (str (D['tex'][i]), *map (float, D['mat'][i]))); o = bpy.data.objects.new (me.name, me); S.collection.objects.link (o)
sun = bpy.data.lights.new ('sun', 'SUN'); sun.energy = 5; sun.angle = 0.0093; so = bpy.data.objects.new ('sun', sun); S.collection.objects.link (so); cam = bpy.data.cameras.new ('cam'); cam.clip_end = 1000; co = bpy.data.objects.new ('cam', cam); S.collection.objects.link (co); S.camera = co
for k in want or VIEWS:
	e, a, f, d = VIEWS[k]; e, a = C (e), C (a); co.location = e; co.rotation_euler = (a - e).to_track_quat ('-Z', 'Y').to_euler (); cam.angle = math.radians (f); so.rotation_euler = C (d).to_track_quat ('Z', 'Y').to_euler (); S.render.filepath = os.path.join (out, k + '.png'); bpy.ops.render.render (write_still=True)
