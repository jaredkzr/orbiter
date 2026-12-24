# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Pictures of the DG-V model from Blender (run inside Blender): the viewport's solid shading with the
materials' greys, from named cameras.

    import dgv_views; dgv_views.snap ('/tmp/a.png', 'concept')
    dgv_views.sheet ('/tmp/s.png', ['concept', 'side', 'top', 'front'])"""

import math, os
import bpy
from mathutils import Vector
from dgv_lib import B

# name: (eye direction in Orbiter's frame (x right, y up, z forward), target, distance, field of view or None = orthographic (distance = width in metres))
VIEWS = {
	'concept':  ((-0.5376, 0.349, 0.768), (-0.41, -1.07, -0.98), 25.56, 49.5),   # fitted to the concept picture's key points (square picture)
	'front34':  ((0.62, 0.35, 0.70), (0, -0.6, 0.6), 44.0, 30.0),
	'rear34':   ((0.60, 0.40, -0.70), (0, -0.6, 0.6), 44.0, 30.0),
	'rear34p':  ((-0.60, 0.40, -0.70), (0, -0.6, 0.6), 44.0, 30.0),
	'high':     ((-0.35, 0.80, 0.45), (0, -0.3, 0.6), 46.0, 30.0),
	'low':      ((-0.75, -0.02, 0.66), (0, -1.0, 0.6), 40.0, 30.0),
	'belly':    ((-0.45, -0.75, 0.50), (0, -0.6, 0.6), 44.0, 30.0),
	'bellyaft': ((0.45, -0.75, -0.50), (0, -0.6, 0.6), 44.0, 30.0),
	'side':     ((-1, 0, 0), (0, -0.5, 1.0), 21.0, None),
	'top':      ((0, 1, 0), (0, 0, 1.0), 27.0, None),
	'bottom':   ((0, -1, 0), (0, 0, 1.0), 27.0, None),
	'front':    ((0, 0, 1), (0, -0.5, 0), 21.0, None),
	'back':     ((0, 0, -1), (0, -0.5, 0), 21.0, None),
	'cabin':    ((-0.55, 0.35, 0.75), (0, 0.6, 6.0), 14.0, 30.0),
	'nose':     ((-0.45, 0.15, 0.88), (0, -0.4, 8.6), 11.0, 30.0),
	'tail':     ((-0.35, 0.45, -0.82), (0, 0.2, -5.5), 20.0, 30.0),
	'bay':      ((-0.50, 0.75, 0.25), (0, 0.6, -1.0), 24.0, 30.0),
	'gearmain': ((-0.70, -0.25, 0.55), (-2.0, -1.8, -0.6), 12.0, 30.0),
	'gearnose': ((-0.70, -0.20, 0.60), (0, -1.8, 6.5), 10.0, 30.0),
}

def _camera (view):
	eye, target, dist, fov = VIEWS[view] if isinstance (view, str) else view
	scn = bpy.context.scene
	o = bpy.data.objects.get ('ViewCam')
	if o is None:
		o = bpy.data.objects.new ('ViewCam', bpy.data.cameras.new ('ViewCam'))
		scn.collection.objects.link (o)
	c = o.data; c.clip_start = 0.1; c.clip_end = 1000
	t = B (target); d = B (eye).normalized ()
	if fov is None:
		c.type = 'ORTHO'; c.ortho_scale = dist
		o.location = t + d * 100.0
	else:
		c.type = 'PERSP'; c.angle = math.radians (fov)
		o.location = t + d * dist
	up = 'Y'
	q = (t - o.location).to_track_quat ('-Z', up)
	if abs (d.z) > 0.999:            # (straight down or up: the nose points up the picture)
		q = Vector ((0, 0, -d.z)).to_track_quat ('-Z', 'Y')
	o.rotation_euler = q.to_euler ()
	return o

def snap (path, view='concept', res=(1280, 960), colour='MATERIAL'):
	scn = bpy.context.scene
	old = scn.camera, scn.render.resolution_x, scn.render.resolution_y, scn.render.filepath, scn.render.engine, scn.render.film_transparent
	scn.camera = _camera (view)
	scn.render.resolution_x, scn.render.resolution_y = res
	scn.render.resolution_percentage = 100
	scn.render.filepath = path
	scn.render.image_settings.file_format = 'PNG'
	sh = scn.display.shading
	sh.light = 'STUDIO'; sh.color_type = colour; sh.show_cavity = True; sh.cavity_type = 'BOTH'
	sh.show_shadows = False; sh.show_object_outline = False
	try: scn.render.engine = 'BLENDER_WORKBENCH'
	except TypeError: pass
	scn.world = scn.world or bpy.data.worlds.new ('World')
	scn.world.color = (0.75, 0.76, 0.78)
	bpy.ops.render.render (write_still=True)
	scn.camera, scn.render.resolution_x, scn.render.resolution_y, scn.render.filepath, scn.render.engine, scn.render.film_transparent = old
	return path

def sheet (path, views, res=(960, 720), cols=2, colour='MATERIAL'):
	"""several views in one picture (numpy only: Blender's Python has no PIL)"""
	import numpy as np
	tiles = []
	for v in views:
		p = path + '.%s.png' % (v if isinstance (v, str) else 'v')
		snap (p, v, res, colour)
		im = bpy.data.images.load (p)
		a = np.array (im.pixels[:], dtype=np.float32).reshape (im.size[1], im.size[0], im.channels)
		bpy.data.images.remove (im); os.remove (p)
		tiles.append (a)
	rows = [np.concatenate (tiles[i:i + cols] + [np.ones_like (tiles[0])] * (cols - len (tiles[i:i + cols])), axis=1) for i in range (0, len (tiles), cols)]
	a = np.concatenate (rows[::-1], axis=0)
	im = bpy.data.images.new ('sheet', a.shape[1], a.shape[0])
	im.pixels[:] = a.ravel ().tolist ()
	im.filepath_raw = path; im.file_format = 'PNG'; im.save ()
	bpy.data.images.remove (im)
	return path
