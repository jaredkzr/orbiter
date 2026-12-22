# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Pictures of the modelled panel with its painted textures (Cycles):
    blender -b dgv_panel.blend -P dgv_panel_view.py -- <work dir> <out.png> <view> [<width> <height> <samples>] [page=<main, rx, sys, dock>]
views: front (the pilot's), cabin (as it is placed, from the game's camera; `yaw=<degrees>` looks aside), angle, or px,py,span,yaw,pitch (a close-up round a place of the drawing); `sides` as the last
word paints faces seen from behind red."""

import math, os, sys
import bpy
from mathutils import Vector

a = sys.argv[sys.argv.index ('--') + 1:]; work, out, view = a[:3]; W, H, N = (int (v) for v in (a[3:6] or (1920, 1080, 48))); sides = 'sides' in a; PAGE = next ((v[5:] for v in a if v.startswith ('page=')), 'main')
S = 0.62e-3; sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.samples = N; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 5
sc.render.resolution_x, sc.render.resolution_y = W, H; sc.render.filepath = out; sc.view_settings.view_transform = 'AgX'; sc.view_settings.exposure = 0.0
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
	elif name in ('ink', 'wear'): c = img ('', False); L (c, b.inputs['Base Color']); L (c.node.outputs['Alpha'], b.inputs['Alpha']); b.inputs['Roughness'].default_value = .6
	elif name == 'glass': b.inputs['Alpha'].default_value = .10; b.inputs['Base Color'].default_value = (.02, .02, .025, 1); b.inputs['Roughness'].default_value = .06
	elif tex in ('dgvp', 'dgvp_lining', 'dgvp_plate') and img ('', False):
		t = nt.nodes.new ('ShaderNodeVectorMath'); t.operation = 'MULTIPLY'; t.inputs[1].default_value = m['orb_mat_diffuse'][:3]; L (img ('', False), t.inputs[0]); L (t.outputs[0], b.inputs['Base Color'])
		r = nt.nodes.new ('ShaderNodeInvert'); L (img ('_rghn'), r.inputs['Color']); L (r.outputs[0], b.inputs['Roughness']); L (img ('_metal'), b.inputs['Metallic'])
		s = nt.nodes.new ('ShaderNodeSeparateColor'); c = nt.nodes.new ('ShaderNodeCombineColor'); i = nt.nodes.new ('ShaderNodeInvert'); n = nt.nodes.new ('ShaderNodeNormalMap')          # (green down -> up)
		L (img ('_norm'), s.inputs[0]); L (s.outputs[0], c.inputs[0]); L (s.outputs[1], i.inputs['Color']); L (i.outputs[0], c.inputs[1]); L (s.outputs[2], c.inputs[2]); L (c.outputs[0], n.inputs['Color']); L (n.outputs[0], b.inputs['Normal'])
	elif name == 'lit' and img ('', False): b.inputs['Base Color'].default_value = (0, 0, 0, 1); L (img ('', False), b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 1.8; mm = nt.nodes.new ('ShaderNodeVectorMath'); mm.operation = 'MULTIPLY'; mm.inputs[1].default_value = m['orb_mat_emissive'][:3]; L (img ('', False), mm.inputs[0]); L (mm.outputs[0], b.inputs['Emission Color'])
	else: b.inputs['Base Color'].default_value = (.003, .003, .004, 1); b.inputs['Roughness'].default_value = .4
	if sides:
		g = nt.nodes.new ('ShaderNodeNewGeometry'); e = nt.nodes.new ('ShaderNodeEmission'); e.inputs[0].default_value = (1, 0, 0, 1); mx = nt.nodes.new ('ShaderNodeMixShader')
		L (g.outputs['Backfacing'], mx.inputs[0]); L (b.outputs[0], mx.inputs[1]); L (e.outputs[0], mx.inputs[2]); L (mx.outputs[0], node (m, 'OUTPUT_MATERIAL').inputs[0])
ON = ('LitKeyLevel', 'LitKeyHrlvl', 'LitKeyHudSurf', 'LitKeyLanding', 'LitKeyNav', 'LitKeyStrobe', 'LitKeyCallouts', 'LampMasterCaution', 'LampGearNose', 'LampGearLeft', 'LampGearRight') + (('LampMasterWarning',) if 'all' in a else ())
for o in bpy.data.objects:
	pg, _, n = o.name.partition (':')
	if pg != PAGE: o.hide_render = True; continue
	if view != 'cabin': o.matrix_world.identity (); o.hide_render = n.startswith ('Surround')          # (seen in the upright frame it is built in)
	if n.startswith (('Lit', 'Lamp')) and n not in ON and 'all' not in a: o.hide_render = True
cam = bpy.data.objects.new ('cam', bpy.data.cameras.new ('cam')); sc.collection.objects.link (cam); sc.camera = cam; cam.data.sensor_fit = 'VERTICAL'; cam.data.clip_start = .01
def aim (pos, at, fov): cam.location = pos; cam.rotation_euler = (Vector (at) - Vector (pos)).to_track_quat ('-Z', 'Y').to_euler (); cam.data.angle = math.radians (fov)
P = lambda x, y, h=0: Vector (((x - 960) * S, 6.42 - h, 1.17 - (y - 540) * S))
if view == 'front': aim ((0, 5.50, 1.17), (0, 6.42, 1.17), 2 * math.degrees (math.atan (540 * S / .92)))
elif view == 'cabin':
	y = math.radians (float (next ((v[4:] for v in a if v.startswith ('yaw=')), 0))); e = Vector ((0, 5.30, 1.20)); aim (e, e + Vector ((math.sin (y), math.cos (y), -math.tan (math.radians (17)))), 40)
elif view == 'angle': c = P (440, 790); aim (c + Vector ((.33, -.52, .20)), c, 33)
else:
	x, y, sp, yaw, pit = (float (v) for v in view.split (',')); c = P (x, y); d = Vector ((math.sin (math.radians (yaw)) * math.cos (math.radians (pit)), -math.cos (math.radians (yaw)) * math.cos (math.radians (pit)), math.sin (math.radians (pit)))); D = .6
	aim (c + d * D, c, 2 * math.degrees (math.atan (sp * S / 2 / D)))
def area (pos, at, size, w, col):
	if view == 'cabin': pos, size, w = (pos[0] * .9, 4.75, 1.40), (.6, .3), w * .35
	l = bpy.data.lights.new ('a', 'AREA'); l.shape = 'RECTANGLE'; l.size, l.size_y = size; l.energy = w; l.color = col; o = bpy.data.objects.new ('a', l); o.location = pos; o.rotation_euler = (Vector (at) - Vector (pos)).to_track_quat ('-Z', 'Y').to_euler (); sc.collection.objects.link (o)
area ((-.5, 5.0, 2.35), (-.3, 6.42, 1.0), (.9, .35), 26, (1, .95, .88)); area ((1.6, 4.9, 1.9), (0, 6.42, 1.0), (.7, 1.0), 15, (.86, .93, 1))
w = bpy.data.worlds.new ('w'); sc.world = w; w.use_nodes = True; bg = next (n for n in w.node_tree.nodes if n.type == 'BACKGROUND'); bg.inputs[0].default_value = (.55, .62, .72, 1); bg.inputs[1].default_value = (1.5 if view == 'cabin' else .42)
g = w.node_tree.nodes.new ('ShaderNodeTexGradient'); mp = w.node_tree.nodes.new ('ShaderNodeMapping'); tc = w.node_tree.nodes.new ('ShaderNodeTexCoord'); cr = w.node_tree.nodes.new ('ShaderNodeValToRGB'); wl = w.node_tree.links.new
mp.inputs['Rotation'].default_value = (0, math.radians (90), 0); wl (tc.outputs['Generated'], mp.inputs[0]); wl (mp.outputs[0], g.inputs[0]); wl (g.outputs[0], cr.inputs[0]); wl (cr.outputs[0], bg.inputs[0])
cr.color_ramp.elements[0].color = (.10, .10, .11, 1); cr.color_ramp.elements[1].color = (.9, .95, 1, 1)
bpy.ops.render.render (write_still=True)
