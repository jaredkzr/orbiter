# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Pictures of the modelled panel with its painted textures (Cycles):
    blender -b dgv_panel.blend -P dgv_panel_view.py -- <work dir> <out.png> <view> [<width> <height> <samples>] [page=<main, rx, sys, dock, bar, seat; joined by +>] [frost=<opacity>]
views: seat (the 3D cockpit from the eye: `yaw=` `pitch=` `fov=` [degrees], `eye=x,y,z`), front (the pilot's), strip (the same with the strip below: page=main+bar), cabin (as it is placed, from the game's camera; `yaw=<degrees>` looks aside), angle, or px,py,span,yaw,pitch (a close-up round a place of the drawing); `sides` as the last
word paints faces seen from behind red."""

import math, os, sys
import bpy
import numpy as np
from mathutils import Vector, Matrix
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))

a = sys.argv[sys.argv.index ('--') + 1:]; work, out, view = a[:3]; W, H, N = (int (v) for v in (a[3:6] or (1920, 1080, 48))); sides = 'sides' in a; FROST = float (next ((v[6:] for v in a if v.startswith ('frost=')), 0)); PAGE = next ((v[5:] for v in a if v.startswith ('page=')), 'main')
S = 0.62e-3; sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.samples = N; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 5
sc.render.resolution_x, sc.render.resolution_y = W, H; sc.render.filepath = out; sc.view_settings.view_transform = 'AgX'; sc.view_settings.exposure = 0.0
if view == 'seat': from dgv_panel_kit import PLACE, axes, ORIGIN, FACE; PAGE = 'main+sys+dock+rx+seat'; word = lambda k, d: float (next ((v[len (k) + 1:] for v in a if v.startswith (k + '=')), d))
node = lambda m, t: next (n for n in m.node_tree.nodes if n.type == t)
for m in bpy.data.materials:
	nt = m.node_tree; b = node (m, 'BSDF_PRINCIPLED'); name = m['orb_mat_name']; tex = m.get ('orb_tex', '').split ('/')[-1][:-4]; L = nt.links.new
	def img (suffix, data=True):
		p = os.path.join (work, tex + suffix + '.png')
		if not os.path.exists (p): return None
		t = nt.nodes.new ('ShaderNodeTexImage'); t.image = bpy.data.images.load (p, check_existing=True); t.interpolation = 'Cubic'; t.extension = 'REPEAT'
		if data: t.image.colorspace_settings.name = 'Non-Color'
		return t.outputs['Color']
	if name == 'hud': b.inputs['Alpha'].default_value = 0
	elif name == 'frost':
		c = img ('', False); y = c.node.outputs['Alpha']          # (one sheet for the ten, 1 - (1 - alpha * opacity) ^ 10: Cycles would let them shade one another, the game's blending does not)
		for op, k, u in (('MULTIPLY', 1, FROST), ('SUBTRACT', 0, 1), ('POWER', 1, 10), ('SUBTRACT', 0, 1)): x = nt.nodes.new ('ShaderNodeMath'); x.operation = op; x.inputs[k].default_value = u; L (y, x.inputs[1 - k]); y = x.outputs[0]
		tr = nt.nodes.new ('ShaderNodeBsdfTranslucent'); tn = nt.nodes.new ('ShaderNodeBsdfTransparent'); d = nt.nodes.new ('ShaderNodeBsdfDiffuse'); L (c, d.inputs[0]); L (c, tr.inputs[0])
		m1, m2 = nt.nodes.new ('ShaderNodeMixShader'), nt.nodes.new ('ShaderNodeMixShader'); L (d.outputs[0], m1.inputs[1]); L (tr.outputs[0], m1.inputs[2]); L (x.outputs[0], m2.inputs[0]); L (tn.outputs[0], m2.inputs[1]); L (m1.outputs[0], m2.inputs[2]); L (m2.outputs[0], node (m, 'OUTPUT_MATERIAL').inputs[0]); continue
	elif name in ('ink', 'wear'): c = img ('', False); L (c, b.inputs['Base Color']); L (c.node.outputs['Alpha'], b.inputs['Alpha']); b.inputs['Roughness'].default_value = .6
	elif name == 'glass': b.inputs['Alpha'].default_value = .10; b.inputs['Base Color'].default_value = (.02, .02, .025, 1); b.inputs['Roughness'].default_value = .06
	elif tex in ('dgvp', 'dgvp_lining', 'dgvp_plate', 'dgvp_seat') and img ('', False):
		t = nt.nodes.new ('ShaderNodeVectorMath'); t.operation = 'MULTIPLY'; t.inputs[1].default_value = m['orb_mat_diffuse'][:3]; L (img ('', False), t.inputs[0]); L (t.outputs[0], b.inputs['Base Color'])
		r = nt.nodes.new ('ShaderNodeInvert'); L (img ('_rghn'), r.inputs['Color']); L (r.outputs[0], b.inputs['Roughness']); L (img ('_metal'), b.inputs['Metallic'])
		s = nt.nodes.new ('ShaderNodeSeparateColor'); c = nt.nodes.new ('ShaderNodeCombineColor'); i = nt.nodes.new ('ShaderNodeInvert'); n = nt.nodes.new ('ShaderNodeNormalMap')          # (green down -> up)
		L (img ('_norm'), s.inputs[0]); L (s.outputs[0], c.inputs[0]); L (s.outputs[1], i.inputs['Color']); L (i.outputs[0], c.inputs[1]); L (s.outputs[2], c.inputs[2]); L (c.outputs[0], n.inputs['Color']); L (n.outputs[0], b.inputs['Normal'])
	elif name == 'cabinlamp': b.inputs['Emission Color'].default_value = (1, .95, .86, 1); b.inputs['Emission Strength'].default_value = 3
	elif name == 'lit' and img ('', False): b.inputs['Base Color'].default_value = (0, 0, 0, 1); L (img ('', False), b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 1.8; mm = nt.nodes.new ('ShaderNodeVectorMath'); mm.operation = 'MULTIPLY'; mm.inputs[1].default_value = m['orb_mat_emissive'][:3]; L (img ('', False), mm.inputs[0]); L (mm.outputs[0], b.inputs['Emission Color'])
	else: b.inputs['Base Color'].default_value = (.003, .003, .004, 1); b.inputs['Roughness'].default_value = .4
	if sides:
		g = nt.nodes.new ('ShaderNodeNewGeometry'); e = nt.nodes.new ('ShaderNodeEmission'); e.inputs[0].default_value = (1, 0, 0, 1); mx = nt.nodes.new ('ShaderNodeMixShader')
		L (g.outputs['Backfacing'], mx.inputs[0]); L (b.outputs[0], mx.inputs[1]); L (e.outputs[0], mx.inputs[2]); L (mx.outputs[0], node (m, 'OUTPUT_MATERIAL').inputs[0])
ON = ('LitKeyLevel', 'LitKeyHrlvl', 'LitKeyHudSurf', 'LitKeyLanding', 'LitKeyNav', 'LitKeyStrobe', 'LitKeyCallouts', 'LampMasterCaution', 'LampGearNose', 'LampGearLeft', 'LampGearRight') + (('LampMasterWarning',) if 'all' in a else ())
for o in bpy.data.objects:
	pg, _, n = o.name.partition (':')
	if pg not in PAGE.split ('+'): o.hide_render = True; continue
	if view == 'seat':          # (the pages where the 3D cockpit has them)
		if n.startswith (('Side', 'Hud') + (('Wear', 'Ink', 'Glass') if sides else ())): o.hide_render = True; continue
		for key, mid, yaw, pit, sc_ in PLACE:
			if key == pg and pg != 'main':
				B = lambda v: (v[0], v[2], v[1]); X, V, Wp = (np.array (v) * sc_ for v in axes (yaw, pit)); t = np.array (mid) - V * 1.17 + Wp * FACE; X, Y, Z, t = B (X), B (-Wp), B (V), B (t); o.matrix_world = Matrix ([(X[i], Y[i], Z[i], t[i]) for i in range (3)] + [(0, 0, 0, 1)])
	elif view != 'cabin': o.matrix_world.identity (); o.hide_render = n.startswith ('Surround')          # (seen in the upright frame it is built in)
	if n == 'Frost' and not FROST: o.hide_render = True
	elif n == 'Frost':
		import bmesh
		b_ = bmesh.new (); b_.from_mesh (o.data); b_.normal_update (); side = lambda f: (lambda x: 0 if x < -.45 / .8 else 2 if x > .45 / .8 else 1) (f.calc_center_median ().x); ref = [max ((f for f in b_.faces if side (f) == k), key=lambda f: f.calc_area ()).normal.copy () for k in range (3)]
		dep = {f: f.calc_center_median ().dot (ref[side (f)]) for f in b_.faces}; lo = [min (v for f, v in dep.items () if side (f) == k) for k in range (3)]; bmesh.ops.delete (b_, geom=[f for f, v in dep.items () if v > lo[side (f)] + 1e-4], context='FACES'); print ('frost: %d faces kept' % len (b_.faces)); b_.to_mesh (o.data)
	if n.startswith (('Lit', 'Lamp')) and n not in ON + ('LampCabin',) and 'all' not in a: o.hide_render = True
cam = bpy.data.objects.new ('cam', bpy.data.cameras.new ('cam')); sc.collection.objects.link (cam); sc.camera = cam; cam.data.sensor_fit = 'VERTICAL'; cam.data.clip_start = .01
def aim (pos, at, fov): cam.location = pos; cam.rotation_euler = (Vector (at) - Vector (pos)).to_track_quat ('-Z', 'Y').to_euler (); cam.data.angle = math.radians (fov)
P = lambda x, y, h=0: Vector (((x - 960) * S, 6.42 - h, 1.17 - (y - 540) * S))
if view == 'front': aim ((0, 5.50, 1.17), (0, 6.42, 1.17), 2 * math.degrees (math.atan (540 * S / .92)))
elif view == 'strip': aim ((0, 5.50, 1.17 - 22 * S), (0, 6.42, 1.17 - 22 * S), 2 * math.degrees (math.atan (562 * S / .92)))
elif view == 'cabin':
	y = math.radians (float (next ((v[4:] for v in a if v.startswith ('yaw=')), 0))); e = Vector ((0, 5.75, 1.17)); aim (e, e + Vector ((math.sin (y), math.cos (y), -math.tan (math.radians (17)))), 40)
elif view == 'seat':          # (from the pilot's eye, or eye=x,y,z [vessel]: yaw to the right, pitch up)
	y, p = math.radians (word ('yaw', 0)), math.radians (word ('pitch', 0)); q = next ((v[4:] for v in a if v.startswith ('eye=')), '0,1.17,5.75').split (','); e = Vector ((float (q[0]), float (q[2]), float (q[1]))); aim (e, e + Vector ((math.sin (y) * math.cos (p), math.cos (y) * math.cos (p), math.sin (p))), word ('fov', 60))
elif view == 'angle': c = P (440, 790); aim (c + Vector ((.33, -.52, .20)), c, 33)
else:
	x, y, sp, yaw, pit = (float (v) for v in view.split (',')); c = P (x, y); d = Vector ((math.sin (math.radians (yaw)) * math.cos (math.radians (pit)), -math.cos (math.radians (yaw)) * math.cos (math.radians (pit)), math.sin (math.radians (pit)))); D = .6
	aim (c + d * D, c, 2 * math.degrees (math.atan (sp * S / 2 / D)))
def area (pos, at, size, w, col):
	if view == 'cabin': pos, size, w = (pos[0] * .9, 4.75, 1.40), (.6, .3), w * .35
	l = bpy.data.lights.new ('a', 'AREA'); l.shape = 'RECTANGLE'; l.size, l.size_y = size; l.energy = w; l.color = col; o = bpy.data.objects.new ('a', l); o.location = pos; o.rotation_euler = (Vector (at) - Vector (pos)).to_track_quat ('-Z', 'Y').to_euler (); sc.collection.objects.link (o)
if view == 'seat':          # (the two ceiling lamps, a little daylight through the panes)
	for x in (-.42, .42): l = bpy.data.lights.new ('a', 'AREA'); l.shape = 'RECTANGLE'; l.size, l.size_y = .10, .22; l.energy = 16; l.color = (1, .96, .9); o = bpy.data.objects.new ('a', l); o.location = (x, 4.75, 1.62); sc.collection.objects.link (o)
if view == 'seat': l = bpy.data.lights.new ('p', 'POINT'); l.energy = 5; l.shadow_soft_size = .25; o = bpy.data.objects.new ('p', l); o.location = (0, 5.15, 1.42); sc.collection.objects.link (o)          # (what the walls throw back)
else: area ((-.5, 5.0, 2.35), (-.3, 6.42, 1.0), (.9, .35), 26, (1, .95, .88)); area ((1.6, 4.9, 1.9), (0, 6.42, 1.0), (.7, 1.0), 15, (.86, .93, 1))
w = bpy.data.worlds.new ('w'); sc.world = w; w.use_nodes = True; bg = next (n for n in w.node_tree.nodes if n.type == 'BACKGROUND'); bg.inputs[0].default_value = (.55, .62, .72, 1); bg.inputs[1].default_value = (1.5 if view in ('cabin', 'seat') else .42)
g = w.node_tree.nodes.new ('ShaderNodeTexGradient'); mp = w.node_tree.nodes.new ('ShaderNodeMapping'); tc = w.node_tree.nodes.new ('ShaderNodeTexCoord'); cr = w.node_tree.nodes.new ('ShaderNodeValToRGB'); wl = w.node_tree.links.new
mp.inputs['Rotation'].default_value = (0, math.radians (90), 0); wl (tc.outputs['Generated'], mp.inputs[0]); wl (mp.outputs[0], g.inputs[0]); wl (g.outputs[0], cr.inputs[0]); wl (cr.outputs[0], bg.inputs[0])
cr.color_ramp.elements[0].color = (.10, .10, .11, 1); cr.color_ramp.elements[1].color = (.9, .95, 1, 1)
if FROST:          # (something to see through the pane: a runway to the horizon, a low sun)
	sc.cycles.transparent_max_bounces = 32
	for z, w2, col in ((-2.0, 2e4, (.045, .06, .025, 1)), (-1.98, 22, (.16, .16, .155, 1)), (-1.96, .5, (.7, .7, .68, 1))):
		me = bpy.data.meshes.new ('g'); me.from_pydata ([(-w2, 9, z), (w2, 9, z), (w2, 2e4, z), (-w2, 2e4, z)], [], [(0, 1, 2, 3)]); mt = bpy.data.materials.new ('g'); mt.use_nodes = True; node (mt, 'BSDF_PRINCIPLED').inputs['Base Color'].default_value = col; node (mt, 'BSDF_PRINCIPLED').inputs['Specular IOR Level'].default_value = 0; me.materials.append (mt); sc.collection.objects.link (bpy.data.objects.new ('g', me))
	l = bpy.data.lights.new ('s', 'SUN'); l.energy = 3; l.angle = .01; o = bpy.data.objects.new ('s', l); o.rotation_euler = Vector ((.35, -.75, -.55)).to_track_quat ('-Z', 'Y').to_euler (); sc.collection.objects.link (o)
	for q in w.node_tree.links[:]:
		if q.to_node == bg: w.node_tree.links.remove (q)
	bg.inputs[0].default_value = (.30, .48, .80, 1)
bpy.ops.render.render (write_still=True)
