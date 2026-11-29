# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""Run inside Blender by panelart.py: models the classic panel style's hardware
and renders each sprite with Cycles, orthographic, from the front.

    blender -b --factory-startup -t N --python panelart_blender.py -- <work dir> <px per mm> [name ...]

One PNG (16 bit RGBA, straight from the renderer: premultiplied by its alpha
when read back) per rendered sprite goes to <work dir>/render/<name>.png.
Shadows on the plate, glows, glass overlays' alpha, the 9-slice clean-up, the
packing and the encoding are panelart.py's (no Blender).

The scene, for every sprite: millimetres; the plate is the plane z = 0, +z
towards the viewer; the cell's centre is the origin, +x right, +y up. One key
light from the upper left (azimuth 135 deg, elevation 40 deg, a 15 deg soft
sun), an even fill from a neutral surround that is brighter towards the key, and two soft boxes for the
metals to reflect (art contract, section 2). No text is modelled.
"""

import math, os, sys
import bpy, bmesh
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
WORK, PPM = argv[0], float(argv[1])
ONLY = set(argv[2:])
OUT = os.path.join(WORK, 'render')
os.makedirs(OUT, exist_ok=True)
SAMPLES = int(os.environ.get('PANELART_SAMPLES', '96'))

LIGHT = {'green': (0.10, 0.85, 0.20), 'amber': (1.0, 0.42, 0.03), 'white': (0.95, 0.90, 0.72), 'red': (1.0, 0.05, 0.03), 'blue': (0.10, 0.38, 1.0)}
CAP = {'grey': (0.17, 0.18, 0.19), 'red': (0.36, 0.022, 0.018), 'green': (0.02, 0.21, 0.06), 'amber': (0.52, 0.24, 0.015), 'blue': (0.02, 0.09, 0.36)}
GLOW = {'grey': (1.0, 0.82, 0.52), 'red': (1.0, 0.10, 0.06), 'green': (0.15, 1.0, 0.28), 'amber': (1.0, 0.50, 0.05), 'blue': (0.18, 0.48, 1.0)}

# ----------------------------------------------------------------------
# the scene

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scn = bpy.context.scene
    scn.render.engine = 'CYCLES'
    scn.cycles.device = 'CPU'
    scn.cycles.samples = SAMPLES
    scn.cycles.seed = 1
    scn.cycles.use_animated_seed = False
    scn.cycles.use_denoising = False
    scn.cycles.use_adaptive_sampling = False
    scn.cycles.max_bounces = 6
    scn.cycles.caustics_reflective = False
    scn.cycles.caustics_refractive = False
    scn.render.threads_mode = 'FIXED'
    scn.render.threads = int(os.environ.get('PANELART_THREADS', '8'))
    scn.render.film_transparent = True
    scn.render.image_settings.file_format = 'OPEN_EXR'
    scn.render.image_settings.color_mode = 'RGBA'
    scn.render.image_settings.color_depth = '32'
    scn.view_settings.view_transform = 'Standard'
    scn.view_settings.look = 'None'
    scn.view_settings.exposure = 0.0
    scn.view_settings.gamma = 1.0
    # the surround: a neutral grey
    w = bpy.data.worlds.new('w')
    scn.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes['Background']
    bg.inputs[0].default_value = (1, 1, 1, 1)
    # the key: from the upper left, 40 deg above the plate, soft
    L = Vector((math.cos(math.radians(40)) * math.cos(math.radians(135)), math.cos(math.radians(40)) * math.sin(math.radians(135)), math.sin(math.radians(40))))
    # (the surround is brighter towards the key, dark opposite: what the metals mirror, as in a studio)
    nt = w.node_tree
    tc = nt.nodes.new('ShaderNodeTexCoord')
    dot = nt.nodes.new('ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
    dot.inputs[1].default_value = L
    nt.links.new(tc.outputs['Generated'], dot.inputs[0])
    mr = nt.nodes.new('ShaderNodeMapRange')
    mr.inputs['From Min'].default_value = -0.2; mr.inputs['From Max'].default_value = 1.0
    mr.inputs['To Min'].default_value = 0.0; mr.inputs['To Max'].default_value = 1.0
    nt.links.new(dot.outputs['Value'], mr.inputs['Value'])
    pw = nt.nodes.new('ShaderNodeMath'); pw.operation = 'POWER'; pw.inputs[1].default_value = 3.4
    nt.links.new(mr.outputs['Result'], pw.inputs[0])
    ml = nt.nodes.new('ShaderNodeMath'); ml.operation = 'MULTIPLY_ADD'; ml.inputs[1].default_value = 0.42; ml.inputs[2].default_value = 0.15
    nt.links.new(pw.outputs[0], ml.inputs[0])
    nt.links.new(ml.outputs[0], bg.inputs[1])
    sun = bpy.data.lights.new('key', 'SUN')
    sun.energy = 3.0
    sun.angle = math.radians(15)
    so = bpy.data.objects.new('key', sun)
    so.rotation_euler = L.to_track_quat('Z', 'Y').to_euler()
    scn.collection.objects.link(so)
    # (the fill is the surround's even floor: a frontal lamp would be mirrored white by every flat metal face)
    # soft boxes for the metals: a large one on the key's side, a dim one in front (glowing discs far behind
    # the camera: seen in reflections, and a little soft light)
    for name, d, size, strength in (('box_key', (L + Vector((0, 0, 0.25))).normalized(), 300.0, 4.0), ('box_front', Vector((0.36, -0.30, 1)).normalized(), 380.0, 0.35)):
        bm = bmesh.new()
        bmesh.ops.create_circle(bm, cap_ends=True, radius=size, segments=48)
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new(name, me)
        mt = bpy.data.materials.new(name)
        mt.use_nodes = True
        nt = mt.node_tree
        em = nt.nodes.new('ShaderNodeEmission')
        em.inputs['Strength'].default_value = strength
        nt.links.new(em.outputs[0], nt.nodes['Material Output'].inputs['Surface'])
        me.materials.append(mt)
        o.location = d * 1500.0
        o.rotation_euler = (-d).to_track_quat('Z', 'Y').to_euler()
        o.visible_camera = False
        o['softbox'] = True
        scn.collection.objects.link(o)
    cam = bpy.data.cameras.new('cam')
    cam.type = 'ORTHO'
    cam.clip_start, cam.clip_end = 1.0, 1000.0
    co = bpy.data.objects.new('cam', cam)
    co.location = (0, 0, 400)
    scn.collection.objects.link(co)
    scn.camera = co
    return scn

_mats = {}

def M(name, colour=(0.5, 0.5, 0.5), metallic=0.0, rough=0.5, emission=None, strength=0.0, coat=0.0, sss=0.0, spec=0.5, bump=None, transmission=0.0, alpha=1.0):
    """a material. bump: (scale, strength [mm]) of a fine noise in the surface; (scale, strength, (sx, sy, sz)): stretched (brushing)"""
    if name in _mats: return _mats[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes['Principled BSDF']
    def put(key, v):
        if key in b.inputs:
            b.inputs[key].default_value = v
    put('Base Color', tuple(colour) + (1,))
    put('Metallic', metallic)
    put('Roughness', rough)
    put('Coat Weight', coat)
    put('Coat Roughness', 0.08)
    put('Subsurface Weight', sss)
    put('Subsurface Radius', (0.6, 0.4, 0.3))
    put('Subsurface Scale', 0.6)
    put('Specular IOR Level', spec)
    put('Transmission Weight', transmission)
    put('Alpha', alpha)
    if emission is not None:
        put('Emission Color', tuple(emission) + (1,))
        put('Emission Strength', strength)
    if bump:
        tc = nt.nodes.new('ShaderNodeTexCoord')
        mp = nt.nodes.new('ShaderNodeMapping')
        mp.inputs['Scale'].default_value = bump[2] if len(bump) > 2 else (1, 1, 1)
        ns = nt.nodes.new('ShaderNodeTexNoise')
        ns.inputs['Scale'].default_value = bump[0]
        ns.inputs['Detail'].default_value = 4.0
        bp = nt.nodes.new('ShaderNodeBump')
        bp.inputs['Strength'].default_value = 1.0
        bp.inputs['Distance'].default_value = bump[1]
        nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
        nt.links.new(mp.outputs['Vector'], ns.inputs['Vector'])
        nt.links.new(ns.outputs['Fac'], bp.inputs['Height'])
        nt.links.new(bp.outputs['Normal'], b.inputs['Normal'])
    _mats[name] = m
    return m

def mats():
    """the panel's materials (art contract, section 2: factory clean)"""
    return dict(
        anod=M('black_anodised', (0.012, 0.012, 0.013), 0.85, 0.42, bump=(6.0, 0.004)),
        anod_soft=M('black_anodised_satin', (0.016, 0.016, 0.018), 0.6, 0.55, bump=(6.0, 0.004)),
        chamfer=M('bare_chamfer', (0.80, 0.81, 0.83), 1.0, 0.22),
        paint=M('plate_paint', (0.094, 0.105, 0.117), 0.0, 0.55, bump=(9.0, 0.006)),
        paint_dark=M('dark_paint', (0.030, 0.032, 0.035), 0.0, 0.5, bump=(9.0, 0.005)),
        black=M('matte_black', (0.008, 0.008, 0.008), 0.0, 0.85),
        well=M('well_black', (0.003, 0.003, 0.003), 0.0, 0.9),
        steel=M('brushed_stainless', (0.72, 0.73, 0.74), 1.0, 0.26, bump=(40.0, 0.006, (0.04, 0.04, 1.0))),
        chrome=M('bright_nickel', (0.62, 0.61, 0.58), 1.0, 0.12),
        zinc=M('zinc_plate', (0.42, 0.43, 0.44), 1.0, 0.30),
        alu=M('satin_aluminium', (0.74, 0.75, 0.76), 1.0, 0.36, bump=(30.0, 0.004, (1.0, 0.03, 0.03))),
        red=M('guard_red', (0.55, 0.012, 0.010), 0.0, 0.16, coat=0.6, sss=0.25),
        white=M('white_paint', (0.82, 0.82, 0.78), 0.0, 0.5),
        lume=M('lume_paint', (0.78, 0.86, 0.66), 0.0, 0.55, emission=(0.6, 0.9, 0.5), strength=0.05),
        yellow=M('yellow_paint', (0.95, 0.62, 0.03), 0.0, 0.42, emission=(1.0, 0.6, 0.03), strength=0.12),
        orange=M('symbol_orange', (0.95, 0.42, 0.02), 0.0, 0.4, emission=(1.0, 0.45, 0.02), strength=0.06),
        knob=M('knob_black', (0.014, 0.014, 0.015), 0.0, 0.34, coat=0.25),
        key=M('key_grey', (0.085, 0.09, 0.095), 0.0, 0.5, bump=(12.0, 0.004)),
        lens_off=M('lens_unlit', (0.030, 0.030, 0.028), 0.0, 0.34, sss=0.3, coat=0.15),
        glassblack=M('black_glass', (0.004, 0.004, 0.005), 0.0, 0.30, spec=0.25),
        case=M('case_grey', (0.022, 0.024, 0.027), 0.0, 0.48, bump=(9.0, 0.005)),
        mirror=M('glass_probe', (0.0, 0.0, 0.0), 0.0, 0.07, spec=1.0, coat=1.0),
    )

def obj(bm, name, mat, smooth=35.0, bevel=0.0, holdout=False, shadow_only=False):
    me = bpy.data.meshes.new(name)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(mat)
    if smooth is not None:
        me.shade_smooth()
        me.set_sharp_from_angle(angle=math.radians(smooth))
    if bevel > 0:
        md = o.modifiers.new('bevel', 'BEVEL')
        md.width = bevel
        md.segments = 3
        md.limit_method = 'ANGLE'
        md.angle_limit = math.radians(35)
        md.harden_normals = True
    if holdout: o.is_holdout = True
    if shadow_only: o.visible_camera = False
    return o

# ----------------------------------------------------------------------
# shapes

def rrect_loop(w, h, r, d=0.0, seg=8):
    """a rounded rectangle about the origin, inset by d: points, counter-clockwise (the same count for any d)"""
    hw, hh, rr = w / 2 - d, h / 2 - d, max(r - d, 0.0)
    pts = []
    for cx, cy, a0 in ((hw - rr, hh - rr, 0), (-(hw - rr), hh - rr, 90), (-(hw - rr), -(hh - rr), 180), (hw - rr, -(hh - rr), 270)):
        for i in range(seg + 1):
            a = math.radians(a0 + 90.0 * i / seg)
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return pts

def circ_loop(R, d=0.0, n=128):
    return [((R - d) * math.cos(2 * math.pi * i / n), (R - d) * math.sin(2 * math.pi * i / n)) for i in range(n)]

def sweep(loop, profile, cap_first=False, cap_last=False, at=(0, 0, 0)):
    """a section [(d, z), ...] (d: inwards from the outline, z: height) swept round an outline loop (d) -> points;
    cap_first / cap_last close the first / last loop with a face"""
    bm = bmesh.new()
    rings = [[bm.verts.new((x + at[0], y + at[1], z + at[2])) for x, y in loop(d)] for d, z in profile]
    n = len(rings[0])
    for a, b in zip(rings[:-1], rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            try: bm.faces.new([a[i], a[j], b[j], b[i]])
            except ValueError: pass
    if cap_first: bm.faces.new(rings[0][::-1])
    if cap_last: bm.faces.new(rings[-1])
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    return bm

def lathe(profile, n=96, at=(0, 0, 0), axis='z'):
    """a profile [(r, z)] turned about z through `at` (a closed solid when it starts and ends on the axis)"""
    bm = bmesh.new()
    rings = []
    for r, z in profile:
        if r < 1e-9: rings.append([bm.verts.new((0, 0, z))] * n)
        else: rings.append([bm.verts.new((r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n), z)) for i in range(n)])
    for a, b in zip(rings[:-1], rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            vs = []
            for v in (a[i], a[j], b[j], b[i]):
                if v not in vs: vs.append(v)
            if len(vs) >= 3:
                try: bm.faces.new(vs)
                except ValueError: pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if axis != 'z' or any(at): pass
    bmesh.ops.translate(bm, verts=bm.verts[:], vec=Vector(at))
    return bm

def box(sx, sy, sz, c=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts[:])
    bmesh.ops.translate(bm, vec=Vector(c), verts=bm.verts[:])
    return bm

def prism(pts, z0, z1):
    """an outline [(x, y)] (counter-clockwise) from z0 to z1"""
    bm = bmesh.new()
    lo = [bm.verts.new((x, y, z0)) for x, y in pts]
    hi = [bm.verts.new((x, y, z1)) for x, y in pts]
    n = len(pts)
    bm.faces.new(lo[::-1]); bm.faces.new(hi)
    for i in range(n): bm.faces.new([lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    return bm

def xform(bm, M_):
    bmesh.ops.transform(bm, matrix=M_, verts=bm.verts[:])
    return bm

def rot(bm, axis, deg, about=(0, 0, 0)):
    p = Vector(about)
    return xform(bm, Matrix.Translation(p) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-p))

def move(bm, v):
    bmesh.ops.translate(bm, vec=Vector(v), verts=bm.verts[:])
    return bm

def screw(m, x, y, z, r=1.6, name='screw', slot_deg=25.0):
    """a pan-head cross-recess screw standing on the plane z"""
    head = lathe([(0, 0), (r, 0), (r, 0.35 * r), (0.82 * r, 0.62 * r), (0.5 * r, 0.74 * r), (0, 0.78 * r)], 40)
    o = obj(move(head, (x, y, z)), name, m['zinc'], smooth=50)
    # the recess: two dark slots let into the head
    for a in (0.0, 90.0):
        s = box(1.25 * r, 0.24 * r, 0.3 * r, (0, 0, 0.72 * r))
        rot(s, 'Z', slot_deg + a)
        obj(move(s, (x, y, z)), name + '_slot', m['well'], smooth=None)
    return o

def frame9(m, w, h, t, depth, r=1.2, mat='anod', lip=0.35, inner_r=0.5, floor=None, floor_z=None):
    """a rectangular instrument window's case: a raised frame t wide round an opening, its outer edge and its
    opening chamfered bright; floor: a material closing the opening at floor_z (a black glass, a back plate)"""
    loop = lambda d: rrect_loop(w, h, r if d < t * 0.5 else r, d, 6)
    prof = [(0.0, 0.0), (0.0, depth - lip), (lip, depth), (t - lip, depth), (t, depth - lip), (t, -0.5)]
    obj(sweep(lambda d: rrect_loop(w, h, r, d, 6), prof), 'frame', m[mat], smooth=30)
    # (the bright chamfers: thin rings a hair above the edges)
    for d0, d1, z0, z1 in ((0.02, lip + 0.02, depth - lip + 0.02, depth + 0.012), (t - lip - 0.02, t - 0.02, depth + 0.012, depth - lip + 0.02)):
        obj(sweep(lambda d: rrect_loop(w, h, r, d, 6), [(d0, z0), (d1, z1)]), 'chamfer', m['chamfer'], smooth=30)
    if floor:
        z = depth - 1.2 if floor_z is None else floor_z
        bm = bmesh.new()
        vs = [bm.verts.new((x, y, z)) for x, y in rrect_loop(w, h, r, t - 0.01, 6)]
        bm.faces.new(vs)
        obj(bm, 'floor', m[floor], smooth=None)

# ----------------------------------------------------------------------
# the sprites: name -> (cell w, h [mm], build function)

def s_plate_edge(m):
    # the plate's outer edge: a slab with a chamfer (panelart.py keeps the border band only)
    obj(sweep(lambda d: rrect_loop(15.2, 15.2, 2.0, min(d, 7.5), 8), [(0.0, -1.0), (0.0, 0.25), (0.75, 1.0), (7.5, 1.0)], cap_last=True), 'slab', m['paint'], smooth=30)

def s_plate_screw(m):
    obj(lathe([(0, 0), (3.1, 0), (3.1, 0.25), (0, 0.25)], 48), 'washer', m['anod_soft'], smooth=40)
    screw(m, 0, 0, 0.25, r=2.45, slot_deg=18.0)

RD = 32.0           # the dial's cell radius
RO = 0.905 * RD     # its opening

def dial_ring(m, holdout=False):
    prof = [(RD - 0.45, 0.0), (RD - 0.45, 2.6), (RD - 0.95, 3.2), (RO + 0.9, 3.2), (RO + 0.35, 2.75), (RO, 1.2), (RO, -3.5)]
    bm = lathe(prof, 160)
    o = obj(bm, 'bezel', m['anod'], smooth=30, holdout=holdout)
    if not holdout:
        obj(lathe([(RD - 0.47, 2.62), (RD - 0.93, 3.215)], 160), 'chamfer_o', m['chamfer'], smooth=30)
        obj(lathe([(RO + 0.88, 3.215), (RO + 0.37, 2.77)], 160), 'chamfer_i', m['chamfer'], smooth=30)
    return o

def s_dial_bezel(m):
    dial_ring(m)

def s_dial_face(m):
    dial_ring(m, holdout=True)        # (the ring's shadow falls on the face; the ring itself is the bezel's sprite)
    obj(lathe([(0, -3.0), (RO + 0.3, -3.0)], 160), 'face', m['black'], smooth=None)

def needle(m):
    # pointing up: the tip 0.84 R above the pivot, the tail 0.16 R below; a tapered blade, lume on its outer part
    tip, tail = 0.84 * RD, 0.16 * RD
    z0, z1 = 1.2, 1.55
    blade = [(-0.85, 0.0), (0.85, 0.0), (0.42, tip * 0.55), (-0.42, tip * 0.55)]
    obj(prism(blade, z0, z1), 'needle', m['white'], smooth=None, bevel=0.06)
    lume = [(-0.42, tip * 0.55), (0.42, tip * 0.55), (0.22, tip - 0.8), (0.0, tip), (-0.22, tip - 0.8)]
    obj(prism(lume, z0, z1), 'needle_lume', m['lume'], smooth=None, bevel=0.06)
    tl = [(-0.85, 0.0), (-1.1, -tail * 0.55), (-0.8, -tail), (0.8, -tail), (1.1, -tail * 0.55), (0.85, 0.0)]
    obj(prism(tl, z0, z1), 'needle_tail', m['white'], smooth=None, bevel=0.06)

def s_dial_needle(m):
    needle(m)

def s_dial_hub(m):
    # (the cell is drawn at 0.17 of the dial's diameter: the cap fills most of it)
    obj(lathe([(0, 0), (6.3, 0), (6.3, 1.6), (5.6, 2.5), (2.2, 3.0), (0, 3.0)], 72), 'hub', m['anod'], smooth=40)
    obj(lathe([(6.32, 1.62), (5.62, 2.52)], 72), 'hub_chamfer', m['chamfer'], smooth=40)
    screw(m, 0, 0, 2.95, r=1.5, slot_deg=40.0)

def glass_disc(m, R, sag):
    # a gently convex pane: only what it mirrors is kept (panelart.py turns its light into a faint overlay)
    n = 24
    prof = [(R * i / n, sag * (1 - (i / n) ** 2)) for i in range(n + 1)]
    obj(lathe(prof[::-1], 160), 'glass', m['mirror'], smooth=180)

def glass_pane(m, w, h, sag):
    # a pane bowed about its diagonal: it mirrors the long soft box as a band across its upper left
    g = 0.5 * math.hypot(2.0 / w, 2.0 / h)
    k = math.tan(math.radians(10.0)) / (2.0 * g)
    bm = bmesh.new()
    nx, ny = 32, 32
    def z(x, y):
        u = (x / (w / 2) - y / (h / 2)) / 2.0
        return k * (1.0 - u * u)
    vs = [[bm.verts.new(((i / nx - 0.5) * w, (j / ny - 0.5) * h, z((i / nx - 0.5) * w, (j / ny - 0.5) * h))) for i in range(nx + 1)] for j in range(ny + 1)]
    for j in range(ny):
        for i in range(nx): bm.faces.new([vs[j][i], vs[j][i + 1], vs[j + 1][i + 1], vs[j + 1][i]])
    obj(bm, 'glass', m['mirror'], smooth=180)

def s_dial_glass(m): glass_disc(m, RO, 2.6)

def s_tape_bezel(m): frame9(m, 19.3, 39.3, 1.65, 1.5)
def s_tape_glass(m): glass_pane(m, 14.0, 34.0, 1.0)

def s_tape_pointer(m):
    # the yellow index: its tip at the cell's right-centre
    pts = [(-3.7, -2.2), (0.6, -2.2), (4.0, 0.0), (0.6, 2.2), (-3.7, 2.2)]
    obj(prism(pts, 0.3, 0.9), 'pointer', m['yellow'], smooth=None, bevel=0.12)

def s_bar_slot(m): frame9(m, 11.4, 39.4, 1.4, 1.3, r=1.0)
def s_bar_glass(m): glass_pane(m, 7.0, 35.0, 0.6)
def s_readout_window(m): frame9(m, 31.4, 11.4, 1.5, 1.3, r=1.0, floor='glassblack', floor_z=0.75)
def s_readout_glass(m): glass_pane(m, 27.0, 7.0, 0.5)

def lamp(m, lit=None):
    frame9(m, 23.4, 8.4, 1.5, 1.7, r=0.9, lip=0.28)
    if lit: lens = M('lens_' + lit, tuple(0.30 * c + 0.02 for c in LIGHT[lit]), 0.0, 0.32, emission=LIGHT[lit], strength=1.0, sss=0.2)
    else: lens = m['lens_off']
    # the lens: a pillow standing a little proud of the frame's opening
    loop = lambda d: rrect_loop(20.4, 5.4, 0.7, d, 6)
    obj(sweep(loop, [(0.0, 0.2), (0.0, 1.25), (0.35, 1.6), (2.7, 1.72)], cap_last=True), 'lens', lens, smooth=40)

def s_lamp_off(m): lamp(m)
def s_warn_frame(m): frame9(m, 15.4, 15.4, 1.9, 1.3, r=1.2, floor='paint_dark', floor_z=0.75)

NUT = 8.5           # the nut's radius across flats / 2 [mm]

def s_switch_nut(m):
    obj(lathe([(0, 0), (11.2, 0), (11.2, 0.5), (0, 0.5)], 72), 'washer', m['zinc'], smooth=40)
    # (the washer's locating tab at the top)
    obj(box(2.6, 2.6, 0.5, (0, 11.6, 0.25)), 'tab', m['zinc'], smooth=None, bevel=0.1)
    hexr = NUT / math.cos(math.radians(30))
    pts = [(hexr * math.cos(math.radians(60 * i)), hexr * math.sin(math.radians(60 * i))) for i in range(6)]
    obj(prism(pts, 0.5, 3.6), 'nut', m['chrome'], smooth=None, bevel=0.45)
    # the threaded bushing through the nut, the boot the bat pivots in
    z = 3.6
    prof = [(6.2, 3.4)]
    for i in range(7):
        prof += [(6.2, z), (5.75, z + 0.14), (5.75, z + 0.24), (6.2, z + 0.38)]
        z += 0.38
    prof += [(6.2, z), (5.4, z + 0.5), (3.6, z + 0.5), (3.6, z - 1.4), (0, z - 1.4)]
    obj(lathe(prof, 64), 'bushing', m['zinc'], smooth=30)

def bat(m, tilt):
    """the toggle's bat: pivoting in the bushing at z = 5.5, tilted `tilt` degrees towards +y (0: at the viewer)"""
    L_ = 25.5
    prof = [(0, -1.0), (2.9, -1.0), (2.9, 0.0), (2.55, 3.0), (2.5, 9.0), (2.9, 15.0), (3.55, 21.0), (3.6, L_ - 2.0), (3.1, L_ - 0.7), (2.0, L_), (0, L_)]
    b = lathe(prof, 48)
    # (the paddle: the outer half flattened across the throw)
    for v in b.verts:
        if v.co.z > 9.0:
            f = min(1.0, (v.co.z - 9.0) / 9.0)
            v.co.y *= 1.0 - 0.38 * f
            v.co.x *= 1.0 + 0.10 * f
    rot(b, 'X', -tilt)
    move(b, (0, 0, 5.2))
    obj(b, 'bat', m['steel'], smooth=45)
    obj(lathe([(0, 0), (3.4, 0), (3.4, 0.9), (2.9, 1.5), (0, 1.5)], 40, at=(0, 0, 5.6)), 'boot', m['zinc'], smooth=40)

TILT = math.degrees(math.asin(22.0 / 25.5))     # the thrown bat's tip 2.6 nut radii from the centre, seen from the front

def s_switch_bat_up(m): bat(m, TILT)
def s_switch_bat_centre(m): bat(m, 0.0)
def s_switch_bat_down(m): bat(m, -TILT)

def guard(m, opened):
    # a red flip cover: a channel over the bat, hinged above the nut
    HY, HZ = 18.5, 3.2            # (open, the cover stands between about 1.3 and 2.6 nut radii above the centre: under the label)
    W_, Lg, Dp = 15.0, 36.0, 22.0
    # the hinge: a base on the plate with two ears and the pin
    obj(box(17.0, 6.4, 1.2, (0, HY + 0.3, 0.6)), 'hinge_base', m['anod_soft'], smooth=None, bevel=0.3)
    for sx in (-1, 1):
        obj(box(1.4, 5.0, 4.6, (sx * 8.6, HY, 2.6)), 'hinge_ear', m['anod_soft'], smooth=None, bevel=0.3)
        screw(m, sx * 5.4, HY + 1.2, 1.2, r=1.05, name='hinge_screw', slot_deg=30.0 + 40.0 * sx)
    obj(xform(lathe([(0, -9.6), (1.0, -9.6), (1.0, 9.6), (0, 9.6)], 20), Matrix.Translation((0, HY, HZ)) @ Matrix.Rotation(math.radians(90), 4, 'Y')), 'hinge_pin', m['steel'], smooth=50)
    # the cover, modelled closed: its top face at z = Dp, from the hinge down past the nut; open: turned up about the pin
    t = 1.5
    outer = sweep(lambda d: rrect_loop(W_, Lg, 3.2, d, 8), [(0.0, 0.0), (0.0, Dp - 1.2), (1.2, Dp), (W_ / 2, Dp)], cap_last=False)
    bm = outer
    # (close the top, and give the walls their inside)
    inner = sweep(lambda d: rrect_loop(W_ - 2 * t, Lg - 2 * t, 2.0, d, 8), [(0.0, 0.0), (0.0, Dp - t)], cap_last=True)
    move(bm, (0, HY - Lg / 2 - 1.0, HZ - 1.0))
    move(inner, (0, HY - Lg / 2 - 1.0, HZ - 1.0))
    # the hinge end: a barrel across the cover's upper edge
    barrel = xform(lathe([(0, -7.4), (2.1, -7.4), (2.1, 7.4), (0, 7.4)], 24), Matrix.Translation((0, HY, HZ)) @ Matrix.Rotation(math.radians(90), 4, 'Y'))
    for b_, nm in ((bm, 'guard'), (inner, 'guard_inside'), (barrel, 'guard_barrel')):
        if opened: rot(b_, 'X', -97.0, (0, HY, HZ))
        obj(b_, nm, m['red'], smooth=40)

def s_guard_closed(m): guard(m, False)
def s_guard_open(m): guard(m, True)

def button(m, style, state):
    # a square legend push button: a black housing, a coloured cap, the legend window let into the cap
    obj(sweep(lambda d: rrect_loop(27.0, 27.0, 2.2, d, 8), [(0.0, 0.0), (0.0, 2.0), (0.5, 2.5), (2.0, 2.5), (2.2, 2.2), (2.2, -1.0)]), 'housing', m['anod'], smooth=30)
    obj(sweep(lambda d: rrect_loop(27.0, 27.0, 2.2, d, 8), [(0.02, 2.02), (0.5, 2.515)]), 'housing_chamfer', m['chamfer'], smooth=30)
    zc = 4.6 - (1.0 if state == 'pressed' else 0.0)
    cap = M('cap_' + style, CAP[style], 0.0, 0.42, sss=0.15, bump=(20.0, 0.003))
    # the legend window: x 6..26, y 10..22 mm of the 32 mm cell (from its top left) -> centred at (0, 0), 20 x 12
    WW, WH = 20.0, 12.0
    outer = lambda d: rrect_loop(22.2, 22.2, 1.8, d, 8)
    prof = [(0.0, -0.5), (0.0, zc - 0.7), (0.7, zc)]
    obj(sweep(outer, prof), 'cap_wall', cap, smooth=40)
    # (the cap's face with the window's opening: built as a frame from the cap's edge in to the window)
    bm = bmesh.new()
    lo = [bm.verts.new((x, y, zc)) for x, y in rrect_loop(22.2, 22.2, 1.8, 0.7, 8)]
    li = [bm.verts.new((x, y, zc)) for x, y in rrect_loop(WW, WH, 0.9, 0.0, 8)]
    ld = [bm.verts.new((x, y, zc - 0.55)) for x, y in rrect_loop(WW, WH, 0.9, 0.25, 8)]
    n = len(lo)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([lo[i], lo[j], li[j], li[i]])
        bm.faces.new([li[i], li[j], ld[j], ld[i]])
    obj(bm, 'cap_face', cap, smooth=30)
    if state == 'lit': win = M('win_' + style, tuple(0.06 * c + 0.01 for c in GLOW[style]), 0.0, 0.35, emission=GLOW[style], strength=0.11, sss=0.2)     # (a backlit window: the run time writes the legend on it in the light's colour, so the window itself stays dim)
    else: win = m['lens_off']
    bm = bmesh.new()
    bm.faces.new([bm.verts.new((x, y, zc - 0.55)) for x, y in rrect_loop(WW, WH, 0.9, 0.24, 8)])
    obj(bm, 'window', win, smooth=None)

def s_knob_skirt(m):
    obj(lathe([(0, 0), (15.0, 0), (15.0, 1.0), (14.3, 1.7), (11.6, 3.0), (0, 3.0)], 128), 'skirt', m['anod'], smooth=30)
    obj(lathe([(15.02, 1.02), (14.32, 1.72)], 128), 'skirt_chamfer', m['chamfer'], smooth=30)

def s_knob_cap(m):
    # a fluted cap about 0.72 of the cell across, a white index line on its top and down its side
    R, H, n = 11.5, 14.0, 36
    bm = bmesh.new()
    prof = [(R, 3.2), (R, H - 1.6), (R - 1.2, H - 0.4), (R - 2.6, H), (0, H)]
    rings = []
    for r, z in prof:
        if r < 1e-9: rings.append([bm.verts.new((0, 0, z))] * (n * 4)); continue
        ring = []
        for i in range(n * 4):
            a = 2 * math.pi * i / (n * 4)
            flute = 0.42 * (0.5 - 0.5 * math.cos(a * n)) if r >= R - 1.3 else 0.0
            ring.append(bm.verts.new(((r - flute) * math.cos(a), (r - flute) * math.sin(a), z)))
        rings.append(ring)
    N = n * 4
    for a, b in zip(rings[:-1], rings[1:]):
        for i in range(N):
            j = (i + 1) % N
            vs = []
            for v in (a[i], a[j], b[j], b[i]):
                if v not in vs: vs.append(v)
            if len(vs) >= 3: bm.faces.new(vs)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    obj(bm, 'cap', m['knob'], smooth=60)
    obj(box(1.1, 6.4, 0.12, (0, R - 2.6 - 3.2 + 0.3, H + 0.05)), 'index', m['white'], smooth=None)
    obj(box(1.1, 0.5, H - 4.6, (0, R - 0.36, (H + 3.2) / 2 - 0.4)), 'index_side', m['white'], smooth=None)

def s_lever_slot(m):
    # a trim plate with the slot down its middle (its rounded ends inside the fixed margins)
    obj(sweep(lambda d: rrect_loop(11.4, 47.4, 1.6, d, 8), [(0.0, 0.0), (0.0, 0.7), (0.45, 1.15), (3.9, 1.15), (4.1, 0.95), (4.1, -1.5)]), 'trim', m['anod_soft'], smooth=30)
    obj(sweep(lambda d: rrect_loop(11.4, 47.4, 1.6, d, 8), [(0.02, 0.72), (0.45, 1.165)]), 'trim_chamfer', m['chamfer'], smooth=30)
    bm = bmesh.new()
    bm.faces.new([bm.verts.new((x, y, -1.2)) for x, y in rrect_loop(11.4, 47.4, 1.6, 4.05, 8)])
    obj(bm, 'slot', m['well'], smooth=None)

def s_lever_handle(m):
    # a T-handle seen from the front: a grip bar across the slot on its shank
    obj(lathe([(0, 0), (2.4, 0), (2.4, 9.0), (0, 9.0)], 32), 'shank', m['steel'], smooth=50)
    grip = xform(lathe([(0, -13.2), (3.0, -13.2), (4.0, -12.2), (4.0, 12.2), (3.0, 13.2), (0, 13.2)], 40), Matrix.Rotation(math.radians(90), 4, 'Y'))
    for v in grip.verts: v.co.z *= 0.8
    move(grip, (0, 0, 11.0))
    obj(grip, 'grip', m['alu'], smooth=50)
    for i in range(-4, 5):
        g = xform(lathe([(4.08, -0.35), (4.08, 0.35)], 40), Matrix.Rotation(math.radians(90), 4, 'Y'))
        for v in g.verts: v.co.z *= 0.8
        obj(move(g, (i * 2.4, 0, 11.0)), 'grip_ring', m['anod_soft'], smooth=50)

def s_mfd_bezel(m):
    # the display's case, 150 x 138 mm; the screen's opening at x 21..129, y 7.5..115.5 from the top left
    W_, H_ = 150.0, 138.0
    ox, oy = 0.0, H_ / 2 - (7.5 + 115.5) / 2          # the opening's centre in the cell
    obj(sweep(lambda d: rrect_loop(W_ - 1.2, H_ - 1.2, 6.0, d, 10), [(0.0, 0.0), (0.0, 4.2), (1.2, 5.4), (1.3, 5.4)]), 'case', m['case'], smooth=30)
    # (the case's face is one sheet with the opening cut: build it as a frame from the opening out to the case's edge)
    bm = bmesh.new()
    seg = 10
    lo = [bm.verts.new((x, y, 5.4)) for x, y in rrect_loop(W_ - 3.6, H_ - 3.6, 4.8, 0.0, seg)]
    li = [bm.verts.new((x + ox, y + oy, 5.4)) for x, y in rrect_loop(111.0, 111.0, 2.4, 0.0, seg)]
    n = len(lo)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([lo[i], lo[j], li[j], li[i]])
    obj(bm, 'face', m['case'], smooth=30)
    # the screen's raised rim: a bright chamfer outside, a slope down to the glass
    rim = lambda d: [(x + ox, y + oy) for x, y in rrect_loop(111.0, 111.0, 2.4, d, seg)]
    obj(sweep(rim, [(0.0, 5.4), (0.0, 6.3), (0.35, 6.65), (0.9, 6.65), (1.5, 5.0), (1.5, 2.0)]), 'rim', m['anod'], smooth=30)
    obj(sweep(rim, [(0.02, 6.32), (0.35, 6.665)]), 'rim_chamfer', m['chamfer'], smooth=30)
    obj(sweep(lambda d: rrect_loop(W_ - 1.2, H_ - 1.2, 6.0, d, 10), [(0.02, 4.22), (1.2, 5.415)]), 'case_chamfer', m['chamfer'], smooth=30)
    # wells for the keys: six down each side (x = 0.07 u, 0.93 u; y = 0.05 u + (i + 0.5) 0.12 u), three under the screen
    for sx in (-1, 1):
        for i in range(6):
            y = H_ / 2 - (7.5 + (i + 0.5) * 18.0)
            obj(sweep(lambda d, x=sx * (75.0 - 10.5), y=y: [(px + x, py + y) for px, py in rrect_loop(17.4, 11.4, 1.6, d, 6)], [(0.0, 5.42), (0.5, 5.42), (0.8, 4.6), (9.0, 4.6)], cap_last=True),
                'well', m['well'], smooth=30)
    for f in (0.2, 0.5, 0.8):
        x, y = -75.0 + 21.0 + 108.0 * f, H_ / 2 - 0.8375 * 150.0
        obj(sweep(lambda d, x=x, y=y: [(px + x, py + y) for px, py in rrect_loop(17.4, 11.4, 1.6, d, 6)], [(0.0, 5.42), (0.5, 5.42), (0.8, 4.6), (9.0, 4.6)], cap_last=True), 'well', m['well'], smooth=30)
    for sx in (-1, 1):
        for sy in (-1, 1): screw(m, sx * 69.0, sy * 63.0, 5.4, r=1.9, slot_deg=20.0 + 35.0 * sx * sy + 10.0 * sy)

def mfd_key(m, pressed):
    z = 2.6 if pressed else 3.6
    obj(sweep(lambda d: rrect_loop(15.0, 9.0, 1.3, d, 6), [(0.0, 0.0), (0.0, z - 0.6), (0.6, z), (2.4, z + 0.12), (4.5, z + 0.16)], cap_last=True), 'key', m['key'], smooth=40)

def s_mfd_button(m): mfd_key(m, False)
def s_mfd_button_pressed(m): mfd_key(m, True)

RA = 64.0           # the ADI's cell radius
RH = 0.84 * RA      # its hole

def s_adi_case(m):
    prof = [(RA - 0.6, 0.0), (RA - 0.6, 4.0), (RA - 1.5, 5.0), (RH + 2.2, 5.0), (RH + 1.4, 4.4), (RH, 1.5), (RH, -4.0)]
    obj(lathe(prof, 192), 'case', m['anod'], smooth=30)
    obj(lathe([(RA - 0.62, 4.02), (RA - 1.48, 5.015)], 192), 'chamfer_o', m['chamfer'], smooth=30)
    obj(lathe([(RH + 2.18, 5.015), (RH + 1.42, 4.42)], 192), 'chamfer_i', m['chamfer'], smooth=30)
    # the bank scale: engraved white marks on the ring (0, 10, 20, 30, 45, 60, 90 degrees each side of the top)
    for a in (0, 10, 20, 30, 45, 60, 90):
        for sg in ((1,) if a == 0 else (-1, 1)):
            long_ = a in (0, 30, 60, 90)
            l_ = 5.2 if long_ else 3.0
            w_ = 1.5 if a == 0 else 0.95 if long_ else 0.7
            r0 = RH + 2.6
            b = box(w_, l_, 0.1, (0, r0 + l_ / 2, 5.03))
            rot(b, 'Z', sg * a)
            obj(b, 'bank_mark', m['white'], smooth=None)
    for k in range(4): screw(m, (RA - 4.6) * math.cos(math.radians(45 + 90 * k)), (RA - 4.6) * math.sin(math.radians(45 + 90 * k)), 5.0, r=1.7, slot_deg=15.0 + 50.0 * k)

def s_adi_symbol(m):
    # the fixed aircraft symbol: two wings with dropped inner ends, a centre dot; standing just over the ball
    z0, z1 = 0.4, 1.1
    for sg in (-1, 1):
        pts = [(sg * RH * 0.46, 0.8), (sg * RH * 0.15, 0.8), (sg * RH * 0.15, -3.6), (sg * (RH * 0.15 + 1.6), -3.6), (sg * (RH * 0.15 + 1.6), -0.8), (sg * RH * 0.46, -0.8)]
        if sg > 0: pts = pts[::-1]
        obj(prism(pts, z0, z1), 'wing', m['orange'], smooth=None, bevel=0.12)
    obj(lathe([(0, z0), (1.5, z0), (1.5, z1), (0, z1)], 32), 'dot', m['orange'], smooth=None, bevel=0.12)

def s_adi_bank_pointer(m):
    pts = [(-2.6, RH - 5.2), (2.6, RH - 5.2), (0.0, RH - 0.5)]
    obj(prism(pts, 0.5, 1.0), 'pointer', m['white'], smooth=None, bevel=0.1)

def s_adi_glass(m): glass_disc(m, RH, 6.0)

SPRITES = {
    'plate_edge': (16, 16, s_plate_edge), 'plate_screw': (8, 8, s_plate_screw),
    'dial_bezel': (64, 64, s_dial_bezel), 'dial_face': (64, 64, s_dial_face), 'dial_needle': (64, 64, s_dial_needle), 'dial_hub': (16, 16, s_dial_hub),
    'dial_glass': (64, 64, s_dial_glass),
    'tape_bezel': (20, 40, s_tape_bezel), 'tape_glass': (20, 40, s_tape_glass), 'tape_pointer': (8, 6, s_tape_pointer),
    'bar_slot': (12, 40, s_bar_slot), 'bar_glass': (12, 40, s_bar_glass),
    'readout_window': (32, 12, s_readout_window), 'readout_glass': (32, 12, s_readout_glass),
    'lamp_off': (24, 9, s_lamp_off), 'warn_frame': (16, 16, s_warn_frame),
    'switch_nut': (32, 64, s_switch_nut), 'switch_bat_up': (32, 64, s_switch_bat_up), 'switch_bat_centre': (32, 64, s_switch_bat_centre), 'switch_bat_down': (32, 64, s_switch_bat_down),
    'guard_closed': (32, 64, s_guard_closed), 'guard_open': (32, 64, s_guard_open),
    'knob_skirt': (32, 32, s_knob_skirt), 'knob_cap': (32, 32, s_knob_cap),
    'lever_slot': (12, 48, s_lever_slot), 'lever_handle': (32, 12, s_lever_handle),
    'mfd_bezel': (150, 138, s_mfd_bezel), 'mfd_button': (16, 10, s_mfd_button), 'mfd_button_pressed': (16, 10, s_mfd_button_pressed),
    'adi_case': (128, 128, s_adi_case), 'adi_symbol': (128, 128, s_adi_symbol), 'adi_bank_pointer': (128, 128, s_adi_bank_pointer), 'adi_glass': (128, 128, s_adi_glass),
}
for c in ('amber', 'red', 'green', 'white', 'blue'):
    SPRITES['lamp_%s_on' % c] = (24, 9, lambda m, c=c: lamp(m, c))
for st in ('grey', 'red', 'green', 'amber', 'blue'):
    for state in ('off', 'lit', 'pressed'):
        SPRITES['button_%s_%s' % (st, state)] = (32, 32, lambda m, st=st, state=state: button(m, st, state))

# glass overlays are rendered alone under the soft boxes only: no sun, a black surround
GLASS = {'dial_glass', 'tape_glass', 'bar_glass', 'readout_glass', 'adi_glass'}

for name in sorted(SPRITES):
    if ONLY and name not in ONLY: continue
    w, h, fn = SPRITES[name]
    _mats.clear()
    scn = reset()
    m = mats()
    fn(m)
    if name in GLASS:
        for l_ in list(scn.world.node_tree.links):
            if l_.to_node.type == 'BACKGROUND': scn.world.node_tree.links.remove(l_)
        scn.world.node_tree.nodes['Background'].inputs[1].default_value = 0.0
        for o in scn.objects:
            if (o.type == 'LIGHT' and o.data.type == 'SUN') or o.get('softbox'): o.hide_render = True
        # (what a cover glass mirrors: one long soft box, a window's worth, a little off the upper left)
        d = Vector((-0.15, 0.15, 1.0)).normalized()
        bm = bmesh.new()
        bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=1.0)
        bmesh.ops.scale(bm, vec=(520.0, 120.0, 1.0), verts=bm.verts[:])
        me = bpy.data.meshes.new('box_glass')
        bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new('box_glass', me)
        mt = bpy.data.materials.new('box_glass')
        mt.use_nodes = True
        em = mt.node_tree.nodes.new('ShaderNodeEmission')
        em.inputs['Strength'].default_value = 4.0
        mt.node_tree.links.new(em.outputs[0], mt.node_tree.nodes['Material Output'].inputs['Surface'])
        me.materials.append(mt)
        o.location = d * 1500.0
        o.rotation_euler = ((-d).to_track_quat('Z', 'Y').to_matrix().to_4x4() @ Matrix.Rotation(math.radians(45), 4, 'Z')).to_euler()
        o.visible_camera = False
        scn.collection.objects.link(o)
        scn.render.film_transparent = False
    scn.camera.data.ortho_scale = float(max(w, h))
    scn.render.resolution_x = int(round(w * PPM))
    scn.render.resolution_y = int(round(h * PPM))
    scn.render.resolution_percentage = 100
    scn.render.filepath = os.path.join(OUT, name + '.exr')
    bpy.ops.render.render(write_still=True)
    # (the picture as numbers for panelart.py: linear light, premultiplied by its alpha, top row first)
    import numpy as np
    img = bpy.data.images.load(scn.render.filepath)
    px = np.empty(img.size[0] * img.size[1] * 4, np.float32)
    img.pixels.foreach_get(px)
    np.save(os.path.join(OUT, name + '.npy'), px.reshape(img.size[1], img.size[0], 4)[::-1].copy())
    bpy.data.images.remove(img)
    os.remove(scn.render.filepath)
    print('PANELART rendered %s' % name)
print('PANELART done')
