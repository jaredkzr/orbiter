# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""Run inside Blender by panelart.py: models the classic panel style's hardware
from scanned CC0 materials and bakes each sprite's MATERIAL MAPS with Cycles,
orthographic, from the front. The panel is lit at run time (the Vulkan client,
art contract v2), so nothing here is a final lit picture: no key light, no
painted glare.

    blender -b --factory-startup -t N --python panelart_blender.py -- <work dir> <px per mm> <scans dir> <hdri> [name[#variant] ...]

Per sprite and variant, <work dir>/maps/<name>__v<k>.npz holds (float32, top row first):
    alpha      coverage of the part (the plate hidden)
    albedo     base colour (linear), premultiplied by alpha
    normal     the surface's normal with its fine relief (x right, y up, z to the viewer), premultiplied
    rough, metal, emit (colour), height [mm above the plate], premultiplied
    ao         ray-traced occlusion on the part, the plate present (contact darkening), premultiplied
    ao_plate   ray-traced occlusion on the plate round the part (its contact shadow under an even sky)
    beauty, beauty_plate   the same scene under the HDRI (alone; on the plate): a reference for what the
               run-time lighting should arrive at, and for look sheets. Never packed.

The scene: millimetres; the plate is the plane z = 0, +z towards the viewer; the cell's centre is the
origin, +x right, +y up. Materials: scanned sets (ambientCG, CC0) box-mapped in object space, tinted, with
scratch, dust and chipped-paint layers whose placement and strength come from the variant's seed, so no
two variants are clones. No text is modelled.
"""

import math, os, sys, random
import bpy, bmesh
import numpy as np
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
WORK, PPM, SCANS, HDRI = argv[0], float(argv[1]), argv[2], argv[3]
ONLY = argv[4:]
OUT = os.path.join(WORK, 'maps')
os.makedirs(OUT, exist_ok=True)
SAMPLES = int(os.environ.get('PANELART_SAMPLES', '64'))

def _lin(c): return tuple((v / 255.0 / 12.92) if v / 255.0 <= 0.04045 else ((v / 255.0 + 0.055) / 1.055) ** 2.4 for v in c)
LIGHT = {k: _lin(v) for k, v in {'green': (96, 236, 120), 'amber': (255, 176, 46), 'white': (244, 242, 228), 'red': (255, 66, 52), 'blue': (96, 170, 255)}.items()}     # a lit lens's colour
CAP = {'grey': (0.17, 0.18, 0.19), 'red': (0.36, 0.022, 0.018), 'green': (0.02, 0.21, 0.06), 'amber': (0.52, 0.24, 0.015), 'blue': (0.02, 0.09, 0.36)}
GLOW = {k: _lin(v) for k, v in {'grey': (255, 236, 196), 'red': (255, 92, 76), 'green': (120, 255, 150), 'amber': (255, 196, 70), 'blue': (130, 190, 255)}.items()}
PLATE_PAINT = (0.094, 0.105, 0.117)       # the plate's grey (#565B60), linear

RNG = random.Random(0)      # the variant's generator (set per sprite and variant)
VARIANT = 0
WEAR = 1.0                  # the variant's wear (0: as new .. about 1.5: well used)

# ----------------------------------------------------------------------
# the scene

def cycles_device():
    """PANELART_DEVICE=gpu: bake on the GPU (HIP) for a quick preview; anything else, or no HIP device: the CPU. A GPU
    bake is not the CPU's bytes, so panelart.py writes GPU builds to a preview folder, never the tree"""
    if os.environ.get('PANELART_DEVICE', 'cpu') != 'gpu': return 'CPU'
    try:
        p = bpy.context.preferences.addons['cycles'].preferences
        p.compute_device_type = 'HIP'; p.refresh_devices()
        gpus = [d for d in p.devices if d.type == 'HIP']
        for d in p.devices: d.use = d.type == 'HIP'
        if gpus:
            print('PANELART device: GPU (%s)' % ', '.join(d.name for d in gpus))
            return 'GPU'
    except Exception as e:
        print('PANELART device: no GPU (%s)' % e)
    print('PANELART device: CPU (no HIP device)')
    return 'CPU'

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scn = bpy.context.scene
    scn.render.engine = 'CYCLES'
    scn.cycles.device = cycles_device()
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
    try: scn.render.image_settings.media_type = 'MULTI_LAYER_IMAGE'      # (Blender 5: the format follows the media type)
    except (AttributeError, TypeError): pass
    scn.render.image_settings.file_format = 'OPEN_EXR_MULTILAYER'
    scn.render.image_settings.color_depth = '32'
    scn.view_settings.view_transform = 'Standard'
    scn.view_settings.look = 'None'
    vl = scn.view_layers[0]
    vl.use_pass_normal = True
    vl.use_pass_z = True
    vl.use_pass_ambient_occlusion = True
    for nm, ty in (('albedo', 'COLOR'), ('emit', 'COLOR'), ('rough', 'VALUE'), ('metal', 'VALUE')):
        a = vl.aovs.add()
        a.name = nm
        a.type = ty
    # the surround: the HDRI (the beauty reference only; the maps do not see it), turned so that its
    # brightest side is on the upper left
    w = bpy.data.worlds.new('w')
    scn.world = w
    w.use_nodes = True
    nt = w.node_tree
    bg = nt.nodes['Background']
    env = nt.nodes.new('ShaderNodeTexEnvironment')
    env.image = bpy.data.images.load(HDRI, check_existing=True)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    mp = nt.nodes.new('ShaderNodeMapping')
    mp.inputs['Rotation'].default_value = (math.radians(90), 0, math.radians(35))      # (the HDRI's up to the panel's +y)
    nt.links.new(tc.outputs['Generated'], mp.inputs['Vector'])
    nt.links.new(mp.outputs['Vector'], env.inputs['Vector'])
    nt.links.new(env.outputs['Color'], bg.inputs['Color'])
    bg.inputs[1].default_value = 1.0
    scn.world.light_settings.distance = 10.0       # (the occlusion pass looks 10 mm about)
    cam = bpy.data.cameras.new('cam')
    cam.type = 'ORTHO'
    cam.clip_start, cam.clip_end = 1.0, 1000.0
    co = bpy.data.objects.new('cam', cam)
    co.location = (0, 0, 400)
    scn.collection.objects.link(co)
    scn.camera = co
    return scn

_mats = {}
_imgs = {}
_means = {}

def scan_path(asset, kind):
    return os.path.join(SCANS, asset, '%s_1K-PNG_%s.png' % (asset, kind))

def image(asset, kind):
    p = scan_path(asset, kind)
    if not os.path.exists(p): return None
    key = (asset, kind)
    if key not in _imgs:
        im = bpy.data.images.load(p, check_existing=True)
        im.colorspace_settings.name = 'sRGB' if kind == 'Color' else 'Non-Color'
        _imgs[key] = im
    return _imgs[key]

def mean_rough(asset):
    if ('r', asset) not in _means:
        im = image(asset, 'Roughness')
        px = np.empty(im.size[0] * im.size[1] * 4, np.float32)
        im.pixels.foreach_get(px)
        _means[('r', asset)] = float(px.reshape(-1, 4)[::7, 0].mean())
    return _means[('r', asset)]

def mean_lum(asset):
    """a scan's mean luminance (linear): tints are applied to the scan's colour divided by it"""
    if asset not in _means:
        im = image(asset, 'Color')
        px = np.empty(im.size[0] * im.size[1] * 4, np.float32)
        im.pixels.foreach_get(px)
        px = px.reshape(-1, 4)[::7, :3]
        _means[asset] = float((px * np.array([0.2126, 0.7152, 0.0722], np.float32)).sum(axis=1).mean())
    return _means[asset]

class Tree:
    """small helpers over a material's node tree"""
    def __init__(self, nt): self.nt = nt
    def node(self, t): return self.nt.nodes.new(t)
    def link(self, a, b): self.nt.links.new(a, b)
    def sock(self, s, v):
        if hasattr(v, 'default_value') or hasattr(v, 'is_linked'): self.link(v, s)
        elif isinstance(v, (int, float)): s.default_value = v
        else: s.default_value = tuple(v) + ((1,) if len(v) == 3 and len(s.default_value) == 4 else ())
    def math(self, op, a, b=None, clamp=False):
        n = self.node('ShaderNodeMath'); n.operation = op; n.use_clamp = clamp
        self.sock(n.inputs[0], a)
        if b is not None: self.sock(n.inputs[1], b)
        return n.outputs[0]
    def mix(self, fac, a, b, blend='MIX'):
        n = self.node('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = blend
        self.sock(n.inputs[0], fac); self.sock(n.inputs[6], a); self.sock(n.inputs[7], b)
        return n.outputs[2]
    def mixv(self, fac, a, b):
        n = self.node('ShaderNodeMix'); n.data_type = 'FLOAT'
        self.sock(n.inputs[0], fac); self.sock(n.inputs[2], a); self.sock(n.inputs[3], b)
        return n.outputs[0]
    def tex(self, asset, kind, tile, seed):
        """a scan's map, box-projected in object space: one tile is `tile` mm; shifted and turned by the seed"""
        im = image(asset, kind)
        if im is None: return None
        r = random.Random(seed)
        tc = self.node('ShaderNodeTexCoord')
        mp = self.node('ShaderNodeMapping')
        mp.inputs['Scale'].default_value = (1.0 / tile,) * 3
        mp.inputs['Location'].default_value = (r.random() * 7.0, r.random() * 7.0, r.random() * 7.0)
        mp.inputs['Rotation'].default_value = (0, 0, math.radians(r.choice((0, 90, 180, 270)) + r.uniform(-8, 8)))
        t = self.node('ShaderNodeTexImage')
        t.image = im
        t.projection = 'BOX'; t.projection_blend = 0.25
        self.link(tc.outputs['Object'], mp.inputs['Vector'])
        self.link(mp.outputs['Vector'], t.inputs['Vector'])
        return t.outputs['Color']

def M(name, colour=(0.5, 0.5, 0.5), metallic=0.0, rough=0.5, emission=None, strength=0.0, coat=0.0, sss=0.0, spec=0.5, bump=None,
      transmission=0.0, alpha=1.0, scan=None, tile=40.0, tint=1.0, relief=0.02, rough_scan=1.0, scratch=0.0, dust=0.0, chips=0.0, under=(0.78, 0.79, 0.80), brushed=None,
      edge=0.0, edge_metal=True, pattern=None):
    """a material from a scanned set. colour: the tint (the scan's colour, divided by its mean, times this; tint: how
    much of the scan's own colour variation shows); rough: the surface's roughness, the scan's variation (times
    rough_scan) about it; relief:
    the scan's height as relief [mm]; scratch, dust, chips: layers of wear (times the variant's WEAR), chips baring
    the metal `under`; edge: edges and corners rubbed through to `under` (edge_metal False: a plastic polished lighter,
    not bared); pattern: a function (T, colour) -> (colour, height or None, relief) laid over the colour (a lens's
    structure); brushed: (tile, relief) of a brushing direction's fine lines (Metal009's height, stretched).
    Without scan: plain values. Every material also writes its albedo, roughness, metalness and emission as AOVs."""
    key = (name, RNG.random() if scan else 0)
    if not scan and name in _mats: return _mats[name]
    seed = RNG.randrange(1 << 30)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    T = Tree(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    def put(k, v):
        if k in b.inputs: T.sock(b.inputs[k], v)
    col, rgh, mtl = tuple(colour), rough, metallic
    height = None
    if scan:
        c = T.tex(scan, 'Color', tile, seed)
        bw = T.node('ShaderNodeRGBToBW'); T.link(c, bw.inputs[0])
        v = T.math('MULTIPLY', bw.outputs[0], 1.0 / max(mean_lum(scan), 1e-4))
        v = T.mixv(tint, 1.0, v)
        n = T.node('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = 'MULTIPLY'
        n.inputs[0].default_value = 1.0; T.sock(n.inputs[6], colour); T.link(v, n.inputs[7])
        col = n.outputs[2]
        r = T.tex(scan, 'Roughness', tile, seed)
        if r is not None: rgh = T.math('ADD', T.math('MULTIPLY', T.math('SUBTRACT', r, mean_rough(scan)), rough_scan), rough, clamp=True)     # (the stated roughness, with the scan's variation about it)
        height = T.tex(scan, 'Displacement', tile, seed)
    w = WEAR
    bumps = []
    if height is not None and relief > 0: bumps.append((height, relief))
    if brushed:
        tc = T.node('ShaderNodeTexCoord'); mp = T.node('ShaderNodeMapping')
        mp.inputs['Scale'].default_value = tuple(1.0 / s for s in brushed[0])
        mp.inputs['Rotation'].default_value = tuple(math.radians(a) for a in (brushed[2] if len(brushed) > 2 else (0, 0, 0)))
        ns = T.node('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 1.0; ns.inputs['Detail'].default_value = 5.0
        T.link(tc.outputs['Object'], mp.inputs['Vector']); T.link(mp.outputs['Vector'], ns.inputs['Vector'])
        bumps.append((ns.outputs['Fac'], brushed[1]))
        rgh = T.math('ADD', rgh, T.math('MULTIPLY', T.math('SUBTRACT', ns.outputs['Fac'], 0.5), 0.10), clamp=True)
    if scratch * w > 0:
        r_ = random.Random(seed + 1)
        s = T.tex(r_.choice(('Scratches003', 'Scratches005')), 'Opacity', r_.uniform(34.0, 60.0), seed + 1)
        s = T.math('MULTIPLY', s, min(1.0, scratch * w * 1.6), clamp=True)
        # a scratch: on a metal a brighter, sharper line; on paint or plastic a duller, lighter one
        rgh = T.mixv(s, rgh, 0.22 if metallic > 0.5 else 0.72)
        col = T.mix(T.math('MULTIPLY', s, 0.34), col, T.mix(1.0, col, (1.7, 1.7, 1.7), 'MULTIPLY') if not isinstance(col, tuple) else tuple(min(1.0, 1.7 * x + 0.02) for x in col))
        bumps.append((T.math('SUBTRACT', 1.0, s), 0.012))
    if dust * w > 0:
        r_ = random.Random(seed + 2)
        d = T.tex(r_.choice(('SurfaceImperfections014', 'SurfaceImperfections015', 'SurfaceImperfections016')), 'Color', r_.uniform(45.0, 80.0), seed + 2)
        bwd = T.node('ShaderNodeRGBToBW'); T.link(d, bwd.inputs[0])
        d = T.math('MULTIPLY', T.math('SUBTRACT', bwd.outputs[0], 0.22), 2.2, clamp=True)
        d = T.math('MULTIPLY', d, min(1.0, dust * w), clamp=True)
        rgh = T.math('ADD', rgh, T.math('MULTIPLY', d, 0.40), clamp=True)
        col = T.mix(T.math('MULTIPLY', d, 0.09), col, (0.30, 0.285, 0.26))
    if chips * w > 0:
        r_ = random.Random(seed + 3)
        cm = T.tex('PaintedMetal004', 'Metalness', r_.uniform(70.0, 120.0), seed + 3)
        th = 1.0 - 0.55 * min(1.0, chips * w)
        cmask = T.math('MULTIPLY', T.math('SUBTRACT', cm, th), 12.0, clamp=True)
        col = T.mix(cmask, col, under)
        mtl = T.mixv(cmask, mtl, 1.0)
        rgh = T.mixv(cmask, rgh, 0.38)
        bumps.append((T.math('SUBTRACT', 1.0, cmask), 0.03))
    if edge * w > 0:
        # rubbed edges: where the surface turns within a third of a millimetre (a rounded normal against the true one),
        # broken up so that no edge is worn evenly
        bv = T.node('ShaderNodeBevel'); bv.samples = 6; bv.inputs['Radius'].default_value = 0.32
        geo = T.node('ShaderNodeNewGeometry')
        dt = T.node('ShaderNodeVectorMath'); dt.operation = 'DOT_PRODUCT'
        T.link(bv.outputs['Normal'], dt.inputs[0]); T.link(geo.outputs['True Normal'], dt.inputs[1])
        e_ = T.math('MULTIPLY', T.math('SUBTRACT', 1.0, dt.outputs['Value']), 7.0 * edge * w, clamp=True)
        tc = T.node('ShaderNodeTexCoord'); mp = T.node('ShaderNodeMapping')
        r_ = random.Random(seed + 4)
        mp.inputs['Location'].default_value = (r_.random() * 9.0, r_.random() * 9.0, r_.random() * 9.0)
        ns = T.node('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 0.55; ns.inputs['Detail'].default_value = 5.0
        T.link(tc.outputs['Object'], mp.inputs['Vector']); T.link(mp.outputs['Vector'], ns.inputs['Vector'])
        e_ = T.math('MULTIPLY', e_, T.math('MULTIPLY', T.math('SUBTRACT', ns.outputs['Fac'], 0.38), 4.0, clamp=True), clamp=True)
        col = T.mix(e_, col, under)
        if edge_metal: mtl = T.mixv(e_, mtl, 1.0)
        rgh = T.mixv(e_, rgh, 0.32)
    if pattern:
        col, ph, pr = pattern(T, col)
        if ph is not None: bumps.append((ph, pr))
    if bump:    # (a plain material's fine noise, as before)
        tc = T.node('ShaderNodeTexCoord'); mp = T.node('ShaderNodeMapping')
        mp.inputs['Scale'].default_value = bump[2] if len(bump) > 2 else (1, 1, 1)
        ns = T.node('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = bump[0]; ns.inputs['Detail'].default_value = 4.0
        T.link(tc.outputs['Object'], mp.inputs['Vector']); T.link(mp.outputs['Vector'], ns.inputs['Vector'])
        bumps.append((ns.outputs['Fac'], bump[1]))
    nrm = None
    for hgt, dist in bumps:
        bp = T.node('ShaderNodeBump')
        bp.inputs['Strength'].default_value = 1.0
        bp.inputs['Distance'].default_value = dist
        T.link(hgt, bp.inputs['Height'])
        if nrm is not None: T.link(nrm, bp.inputs['Normal'])
        nrm = bp.outputs['Normal']
    put('Base Color', col); put('Metallic', mtl); put('Roughness', rgh)
    put('Coat Weight', coat); put('Coat Roughness', 0.08)
    put('Subsurface Weight', sss); put('Subsurface Radius', (0.6, 0.4, 0.3)); put('Subsurface Scale', 0.6)
    put('Specular IOR Level', spec); put('Transmission Weight', transmission); put('Alpha', alpha)
    if nrm is not None: T.link(nrm, b.inputs['Normal'])
    em = (0.0, 0.0, 0.0)
    if emission is not None:
        put('Emission Color', emission); put('Emission Strength', strength)
        em = tuple(c * strength for c in emission)
    for nm, v in (('albedo', col), ('emit', em), ('rough', rgh), ('metal', mtl)):
        a = T.node('ShaderNodeOutputAOV')
        a.aov_name = nm
        T.sock(a.inputs['Color' if nm in ('albedo', 'emit') else 'Value'], v)
    if not scan: _mats[name] = m
    return m

def mats():
    """the panel's materials: scanned sets with a little use on them (art contract v2). Each call of a key
    makes a fresh material with its own placement of grain and wear: m['paint'] twice is two pieces of paint"""
    class Mats(dict):
        def __getitem__(self, k): return MAKE[k]()
    MAKE = dict(
        # black anodised aluminium (smoothness 0.55, metalness 0.8); its chamfers bare and bright (0.75)
        anod=lambda: M('black_anodised', (0.017, 0.017, 0.019), 0.8, 0.45, scan='Metal012', tile=26.0, tint=0.35, relief=0.008, rough_scan=0.5, scratch=0.5, dust=0.6, edge=0.8),
        anod_soft=lambda: M('black_anodised_satin', (0.019, 0.019, 0.021), 0.8, 0.50, scan='Metal012', tile=26.0, tint=0.35, relief=0.010, rough_scan=0.5, scratch=0.4, dust=0.7, edge=0.7),
        chamfer=lambda: M('bare_chamfer', (0.80, 0.81, 0.83), 1.0, 0.25, scan='Metal009', tile=30.0, tint=0.4, relief=0.003, rough_scan=0.4, scratch=0.5),
        # the plate's paint: a satin orange-peel enamel (smoothness 0.35 to 0.45)
        paint=lambda: M('plate_paint', PLATE_PAINT, 0.0, 0.60, scan='Leather026', tile=64.0, tint=0.25, relief=0.030, rough_scan=0.5, scratch=0.35, dust=0.7, edge=0.5),
        paint_dark=lambda: M('dark_paint', (0.030, 0.032, 0.035), 0.0, 0.62, scan='Leather026', tile=64.0, tint=0.25, relief=0.03, rough_scan=0.5, dust=0.8),
        # black wrinkle-finish paint (instrument cases)
        case=lambda: M('wrinkle_black', (0.020, 0.021, 0.023), 0.0, 0.62, scan='Leather026', tile=150.0, tint=0.4, relief=0.10, rough_scan=0.6, scratch=0.25, dust=0.8, edge=0.6),
        black=lambda: M('matte_black', (0.014, 0.014, 0.014), 0.0, 0.85, scan='Paint004', tile=30.0, tint=0.3, relief=0.008, rough_scan=0.3, dust=0.5),
        well=lambda: M('well_black', (0.014, 0.014, 0.014), 0.0, 0.9),
        steel=lambda: M('brushed_stainless', (0.55, 0.56, 0.57), 1.0, 0.40, scan='Metal009', tile=34.0, tint=0.5, relief=0.005, rough_scan=0.5, scratch=0.5, dust=0.3),
        chrome=lambda: M('bright_nickel', (0.74, 0.73, 0.70), 1.0, 0.22, scan='Metal011', tile=30.0, tint=0.3, relief=0.003, rough_scan=0.3, scratch=0.6, dust=0.4),
        zinc=lambda: M('zinc_plate', (0.60, 0.61, 0.62), 1.0, 0.42, scan='Metal038', tile=24.0, tint=0.5, relief=0.006, rough_scan=0.5, scratch=0.4, dust=0.5),
        alu=lambda: M('satin_aluminium', (0.66, 0.67, 0.68), 1.0, 0.42, scan='Metal009', tile=30.0, tint=0.5, relief=0.005, rough_scan=0.5, scratch=0.5, dust=0.3),
        red=lambda: M('guard_red', (0.50, 0.016, 0.014), 0.0, 0.15, scan='Plastic013A', tile=30.0, tint=0.3, relief=0.006, rough_scan=0.5, scratch=0.6, dust=0.6, chips=0.05 if VARIANT else 0.0, under=(0.6, 0.6, 0.6), edge=0.5),     # (a chip or two on the used one: wear stays subtle)
        white=lambda: M('white_paint', (0.78, 0.78, 0.74), 0.0, 0.70, scan='Paint004', tile=30.0, tint=0.4, relief=0.01, rough_scan=0.5, dust=0.4),
        lume=lambda: M('lume_paint', (0.80, 0.86, 0.70), 0.0, 0.70, scan='Paint004', tile=30.0, tint=0.4, relief=0.02, rough_scan=0.5),
        yellow=lambda: M('yellow_paint', (0.80, 0.50, 0.03), 0.0, 0.70, scan='Paint004', tile=30.0, tint=0.4, relief=0.01, rough_scan=0.5, dust=0.4),
        orange=lambda: M('symbol_orange', (0.82, 0.36, 0.02), 0.0, 0.70, scan='Paint004', tile=30.0, tint=0.4, relief=0.01, rough_scan=0.5),
        knob=lambda: M('knob_black', (0.016, 0.016, 0.017), 0.0, 0.60, scan='Plastic006', tile=30.0, tint=0.4, relief=0.01, rough_scan=0.5, scratch=0.5, dust=0.8, edge=0.6, edge_metal=False, under=(0.07, 0.07, 0.075)),
        key=lambda: M('key_grey', (0.085, 0.09, 0.095), 0.0, 0.55, scan='Plastic010', tile=26.0, tint=0.4, relief=0.012, rough_scan=0.5, scratch=0.4, dust=0.7, edge=0.5, edge_metal=False, under=(0.19, 0.20, 0.21)),
        lens_off=lambda: lens('lens_unlit', (0.022, 0.022, 0.021), False),
        glassblack=lambda: M('black_glass', (0.014, 0.014, 0.015), 0.0, 0.06, scan='Plastic013A', tile=40.0, tint=0.2, relief=0.0, rough_scan=0.15, scratch=0.5, dust=0.7),
        # clear cover glass (the run time's rule: smoothness at least 0.9, alpha at most 0.15: reflection only)
        mirror=lambda: M('cover_glass', (0.10, 0.11, 0.11), 0.0, 0.04, scan='Plastic013A', tile=60.0, tint=0.1, relief=0.0, rough_scan=0.08, scratch=0.12, dust=0.10),
        rubber=lambda: M('rubber', (0.02, 0.02, 0.022), 0.0, 0.8, scan='Rubber004', tile=20.0, tint=0.5, relief=0.03, rough_scan=0.5, dust=0.8),
    )
    return Mats()

def lens(name, colour, lit, size=(20.0, 6.0), bulbs=2, gain=1.0, ribs=True):
    """a lamp's or legend window's lens: a smooth front over a ribbed diffuser, the bulbs behind it. Lit: its base colour
    is the light's own (the run time shows it unlit by anything), brighter over each bulb and falling off to the cell's
    walls; unlit: dark glass over the cell, the ribs and the bulbs' reflectors just to be made out. size: the lens
    [mm], about the cell's centre; gain: the light's strength in the base colour"""
    def pattern(T, col):
        tc = T.node('ShaderNodeTexCoord')
        sp = T.node('ShaderNodeSeparateXYZ'); T.link(tc.outputs['Object'], sp.inputs[0])
        x, y = sp.outputs['X'], sp.outputs['Y']
        # the bulbs: a soft spot each
        hot = None
        for b_ in range(bulbs):
            x0 = (b_ + 0.5) / bulbs * size[0] - size[0] / 2
            dx = T.math('DIVIDE', T.math('SUBTRACT', x, x0), 0.24 * size[0] / bulbs + 0.6)
            dy = T.math('DIVIDE', y, 0.30 * size[1])       # (down to the walls' level before the lens's edge: a 9-slice's fixed margins)
            g = T.math('POWER', 2.718, T.math('MULTIPLY', T.math('ADD', T.math('MULTIPLY', dx, dx), T.math('MULTIPLY', dy, dy)), -1.0))
            hot = g if hot is None else T.math('MAXIMUM', hot, g)
        # the diffuser's ribs: fine, across the lens
        rib = T.math('SINE', T.math('MULTIPLY', x, 2.0 * math.pi / 0.55))
        ribv = T.math('ADD', T.math('MULTIPLY', rib, 0.5 if ribs else 0.0), 0.5)       # (no ribs on a lens that is stretched: a lamp's)
        if lit:
            f = T.math('ADD', T.math('MULTIPLY', hot, 0.66 * gain), 0.40 * gain)       # (the cell's walls: well under the bulb's spot)
            f = T.math('MULTIPLY', f, T.math('ADD', T.math('MULTIPLY', ribv, 0.10), 0.92))
        else:
            f = T.math('ADD', T.math('MULTIPLY', hot, 0.9), T.math('ADD', T.math('MULTIPLY', ribv, 0.25), 0.75))
        n = T.node('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = 'MULTIPLY'
        n.inputs[0].default_value = 1.0; T.sock(n.inputs[6], col); T.link(f, n.inputs[7])
        return n.outputs[2], ribv, 0.006
    if lit: return M(name, colour, 0.0, 0.10, scan='Plastic013A', tile=18.0, tint=0.10, relief=0.004, rough_scan=0.2, scratch=0.25, dust=0.25, emission=colour, strength=1.0, pattern=pattern)
    return M(name, colour, 0.0, 0.09, scan='Plastic013A', tile=18.0, tint=0.2, relief=0.004, rough_scan=0.2, scratch=0.35, dust=0.4, pattern=pattern)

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

def screw(m, x, y, z, r=1.6, name='screw', slot_deg=25.0, turn=0.0):
    """a pan-head cross-recess screw standing on the plane z (its recess turned as the variant's seed says: no
    two screws sit alike)"""
    slot_deg = RNG.uniform(0.0, 90.0) if slot_deg is not None else 0.0
    head = lathe([(0, 0), (r, 0), (r, 0.35 * r), (0.82 * r, 0.62 * r), (0.5 * r, 0.74 * r), (0, 0.78 * r)], 40)
    o = obj(move(head, (x, y, z)), name, m['zinc'], smooth=50)
    # the recess: two dark slots let into the head
    for a in (0.0, 90.0):
        s = box(1.25 * r, 0.24 * r, 0.3 * r, (0, 0, 0.72 * r))
        rot(s, 'Z', slot_deg + turn + a)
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

def fastener(m, x, y, z, turn, k=1.28):
    """a quarter-turn fastener standing on the plane z: a dished grommet (5 mm across), a domed head with one slot"""
    obj(lathe([(0, 0), (1.95 * k, 0), (1.95 * k, 0.18 * k), (1.70 * k, 0.34 * k), (1.32 * k, 0.20 * k), (1.32 * k, 0.0)], 40, at=(x, y, z)), 'grommet', m['zinc'], smooth=50)
    obj(lathe([(0, 0.05), (1.22 * k, 0.05), (1.22 * k, 0.30 * k), (0.95 * k, 0.52 * k), (0.5 * k, 0.64 * k), (0, 0.68 * k)], 40, at=(x, y, z)), 'stud', m['steel'], smooth=50)
    sl = box(2.1 * k, 0.34 * k, 0.3 * k, (0, 0, 0.62 * k))
    rot(sl, 'Z', turn)
    obj(move(sl, (x, y, z)), 'stud_slot', m['well'], smooth=None)

def s_plate_fastener(m):
    fastener(m, 0, 0, 0.0, (0.0, 45.0, 90.0, 135.0)[VARIANT % 4] + RNG.uniform(-8, 8))

def s_subpanel(m):
    # a plate let into the main one: its raised edge with a rounded chamfer (panelart.py keeps the border band and
    # the fasteners), a quarter-turn fastener 4.06 mm in from each corner of the 16 mm cell (0.58 of the 7 mm margin; clear of the
    # slice lines, or the stretched edges smear its rim)
    obj(sweep(lambda d: rrect_loop(15.4, 15.4, 1.3, min(d, 7.5), 8), [(0.0, -0.6), (0.0, 0.30), (0.18, 0.55), (0.45, 0.70), (7.5, 0.70)], cap_last=True), 'slab', m['paint'], smooth=40)
    for sx in (-1, 1):
        for sy in (-1, 1): fastener(m, sx * 3.94, sy * 3.94, 0.70, RNG.uniform(0.0, 180.0))

def s_lamp_glass(m): glass_pane(m, 20.4, 5.4, 0.4)
def s_button_glass(m): glass_pane(m, 19.1, 11.1, 0.5)

def s_plate_screw(m):
    obj(lathe([(0, 0), (3.1, 0), (3.1, 0.25), (0, 0.25)], 48), 'washer', m['anod_soft'], smooth=40)
    screw(m, 0, 0, 0.25, r=2.45, slot_deg=None, turn=(0.0, 30.0, 60.0, 105.0)[VARIANT % 4])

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

def s_dial_flange(m):
    # the dial's mounting flange: a square black-anodised plate filling the dial's 64 mm cell (the dial itself is drawn
    # within 0.8 of it), a pan-head screw 6.4 mm in from each corner; its contact shadow inside the cell
    F, RC = 62.4, 5.0
    obj(sweep(lambda d: rrect_loop(F, F, RC, d, 10), [(0.0, 0.0), (0.0, 1.3), (0.35, 1.65), (10.0, 1.65), (31.0, 1.65)], cap_last=True), 'flange', m['anod_soft'], smooth=30)
    obj(sweep(lambda d: rrect_loop(F, F, RC, d, 10), [(0.02, 1.32), (0.35, 1.665)]), 'flange_chamfer', m['chamfer'], smooth=30)
    for sx in (-1, 1):
        for sy in (-1, 1): screw(m, sx * 25.6, sy * 25.6, 1.65, r=1.7)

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
    lens_ = lens('lens_' + (lit or 'off'), LIGHT[lit] if lit else (0.022, 0.022, 0.021), bool(lit), size=(20.4, 5.4), bulbs=2, ribs=False)
    # the lens: a pillow standing a little proud of the frame's opening
    loop = lambda d: rrect_loop(20.4, 5.4, 0.7, d, 6)
    obj(sweep(loop, [(0.0, 0.2), (0.0, 1.25), (0.35, 1.6), (2.7, 1.72)], cap_last=True), 'lens', lens_, smooth=40)

def s_lamp_off(m): lamp(m)
def s_warn_frame(m): frame9(m, 15.4, 15.4, 1.9, 1.3, r=1.2, floor='paint_dark', floor_z=0.75)

NUT = 8.5           # the nut's radius across flats / 2 [mm]

def s_switch_nut(m):
    # (the washer: dished towards its rolled edge, so that it catches a streak of the cabin's light)
    obj(lathe([(0, 0), (11.2, 0), (11.2, 0.25), (10.9, 0.52), (10.2, 0.72), (8.6, 0.95), (0, 0.95)], 72), 'washer', m['zinc'], smooth=60)
    # (the washer's locating tab at the top)
    obj(box(2.6, 2.6, 0.5, (0, 11.6, 0.25)), 'tab', m['zinc'], smooth=None, bevel=0.2)
    hexr = NUT / math.cos(math.radians(30))
    pts = [(hexr * math.cos(math.radians(60 * i)), hexr * math.sin(math.radians(60 * i))) for i in range(6)]
    # (the nut sits on the washer's flat)
    obj(rot(prism(pts, 0.95, 4.0), 'Z', (0.0, 20.0, 40.0)[VARIANT % 3]), 'nut', m['chrome'], smooth=None, bevel=1.25)      # (a broad rounded chamfer: a nut's crowned corners)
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
    cap = M('cap_' + style, CAP[style], 0.0, 0.50, scan='Plastic010', tile=24.0, tint=0.45, relief=0.012, rough_scan=0.6, scratch=0.6, dust=0.7, sss=0.15, edge=0.6, edge_metal=False, under=tuple(min(0.8, 1.9 * c + 0.03) for c in CAP[style]))
    # the legend window: x 6..26, y 10..22 mm of the 32 mm cell (from its top left) -> centred at (0, 0), 20 x 12
    WW, WH = 20.0, 12.0
    outer = lambda d: rrect_loop(22.2, 22.2, 1.8, d, 8)
    prof = [(0.0, -0.5), (0.0, zc - 0.7), (0.7, zc)]
    obj(sweep(outer, prof), 'cap_wall', cap, smooth=40)
    # (the cap's face with the window's opening: built as a frame from the cap's edge in to the window)
    bm = bmesh.new()
    lo = [bm.verts.new((x, y, zc)) for x, y in rrect_loop(22.2, 22.2, 1.8, 0.7, 8)]
    li = [bm.verts.new((x, y, zc)) for x, y in rrect_loop(WW, WH, 0.9, 0.0, 8)]
    n = len(lo)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([lo[i], lo[j], li[j], li[i]])
    obj(bm, 'cap_face', cap, smooth=30)
    # (the window's recess: a dark matte wall, so that its lower edge does not glint under the flood)
    bw = bmesh.new()
    wi = [bw.verts.new((x, y, zc)) for x, y in rrect_loop(WW, WH, 0.9, 0.0, 8)]
    wd = [bw.verts.new((x, y, zc - 0.55)) for x, y in rrect_loop(WW, WH, 0.9, 0.45, 8)]
    for i in range(n):
        j = (i + 1) % n
        bw.faces.new([wi[i], wi[j], wd[j], wd[i]])
    obj(bw, 'window_recess', m['well'], smooth=30)
    win = lens('win_' + style, tuple(0.02 + 0.10 * c for c in GLOW[style]) if state == 'lit' else (0.022, 0.022, 0.021), state == 'lit', size=(20.0, 12.0), bulbs=2, gain=1.25)     # (a backlit window: the run time writes the legend on it)
    bm = bmesh.new()
    bm.faces.new([bm.verts.new((x, y, zc - 0.55)) for x, y in rrect_loop(WW, WH, 0.9, 0.44, 8)])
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
    obj(sweep(lambda d: rrect_loop(11.4, 47.4, 1.6, d, 8), [(0.0, 0.0), (0.0, 0.7), (0.45, 1.15), (3.9, 1.15), (4.1, 0.95), (4.1, -6.0)]), 'trim', m['anod_soft'], smooth=30)
    obj(sweep(lambda d: rrect_loop(11.4, 47.4, 1.6, d, 8), [(0.02, 0.72), (0.45, 1.165)]), 'trim_chamfer', m['chamfer'], smooth=30)
    bm = bmesh.new()
    bm.faces.new([bm.verts.new((x, y, -6.0)) for x, y in rrect_loop(11.4, 47.4, 1.6, 4.05, 8)])       # (a deep slot: dark by its own occlusion)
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
    'subpanel': (16, 16, s_subpanel), 'plate_fastener': (8, 8, s_plate_fastener), 'lamp_glass': (24, 9, s_lamp_glass), 'button_glass': (32, 32, s_button_glass),
    'dial_bezel': (64, 64, s_dial_bezel), 'dial_flange': (64, 64, s_dial_flange), 'dial_face': (64, 64, s_dial_face), 'dial_needle': (64, 64, s_dial_needle), 'dial_hub': (16, 16, s_dial_hub),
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

# ----------------------------------------------------------------------
# the bake

def read_exr(path):
    """a multilayer EXR's channels by name, over all its parts (top row first)"""
    import OpenImageIO as oiio
    inp = oiio.ImageInput.open(path)
    out = {}
    sub = 0
    while inp.seek_subimage(sub, 0):
        spec = inp.spec()
        px = np.asarray(inp.read_image(sub, 0, 0, spec.nchannels, 'float')).reshape(spec.height, spec.width, spec.nchannels)
        part = spec.get_string_attribute('name') or spec.get_string_attribute('oiio:subimagename') or ''
        for c, n in enumerate(spec.channelnames):
            out[(part + '.' + n) if part and not n.startswith(part) else n] = px[..., c]
        sub += 1
    inp.close()
    return out

def chan(ch, layer, comps):
    out = []
    for c in comps:
        k = [n for n in ch if n.endswith('.%s.%s' % (layer, c)) or n == '%s.%s' % (layer, c)]
        if not k: raise KeyError('%s.%s among %s' % (layer, c, sorted(ch)[:40]))
        out.append(ch[k[0]])
    return np.dstack(out) if len(out) > 1 else out[0]

def bake(name, variant, wear):
    global RNG, WEAR, VARIANT
    w, h, fn = SPRITES[name]
    _mats.clear(); _imgs.clear()
    scn = reset()
    # (a button's wear is its style's and the variant's, the same off, lit and pressed; a lamp's frame the same lit or not)
    fam = '_'.join(name.split('_')[:2]) if name.startswith('button_') else 'lamp' if name.startswith('lamp_') else name
    RNG = random.Random('%s#%d' % (fam, variant))
    WEAR, VARIANT = wear, variant
    m = mats()
    fn(m)
    scn.camera.data.ortho_scale = float(max(w, h))
    scn.render.resolution_x = int(round(w * PPM))
    scn.render.resolution_y = int(round(h * PPM))
    scn.render.resolution_percentage = 100
    out = {}
    # 1: the part alone
    scn.render.filepath = os.path.join(OUT, '_a.exr')
    bpy.ops.render.render(write_still=True)
    ch = read_exr(scn.render.filepath)
    al = np.clip(chan(ch, 'Combined', 'A'), 0, 1)
    out['alpha'] = al
    out['beauty'] = chan(ch, 'Combined', 'RGBA')
    out['albedo'] = chan(ch, 'albedo', 'RGB')
    out['emit'] = chan(ch, 'emit', 'RGB')
    out['rough'] = chan(ch, 'rough', ('X',)) if any(n.endswith('rough.X') for n in ch) else chan(ch, 'rough', ('R',))
    out['metal'] = chan(ch, 'metal', ('X',)) if any(n.endswith('metal.X') for n in ch) else chan(ch, 'metal', ('R',))
    out['normal'] = chan(ch, 'Normal', 'XYZ')
    z = chan(ch, 'Depth', ('Z',))
    out['height'] = np.where(al > 1e-3, (400.0 - z), 0.0) * al
    # 2: on the plate (a large painted sheet at z = 0): occlusion on the part and round it, the beauty reference
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=400.0)
    me = bpy.data.meshes.new('plate'); bm.to_mesh(me); bm.free()
    po = bpy.data.objects.new('plate', me)
    RNG = random.Random('%s#%d#plate' % (name, variant))
    me.materials.append(M('plate_under', PLATE_PAINT, 0.0, 0.60, scan='Leather026', tile=64.0, tint=0.25, relief=0.030, rough_scan=0.5))
    scn.collection.objects.link(po)
    for o in scn.objects: o.is_holdout = False
    scn.render.filepath = os.path.join(OUT, '_b.exr')
    bpy.ops.render.render(write_still=True)
    ch = read_exr(scn.render.filepath)
    ao = chan(ch, 'Ambient Occlusion', 'RGB')[..., 0]
    out['ao'] = ao * al
    out['ao_plate'] = ao
    out['beauty_plate'] = chan(ch, 'Combined', 'RGB')
    np.savez(os.path.join(OUT, '%s__v%d.npz' % (name, variant)), **{k: v.astype(np.float32) for k, v in out.items()})
    for f in ('_a.exr', '_b.exr'):
        try: os.remove(os.path.join(OUT, f))
        except OSError: pass
    print('PANELART baked %s v%d' % (name, variant))

jobs = []
for a in ONLY:
    n, _, v = a.partition('#')
    jobs.append((n, int(v or 0)))
if not jobs: jobs = [(n, 0) for n in sorted(SPRITES)]
for n, v in jobs:
    # (variant 0 is the cleanest; later ones carry more use)
    bake(n, v, 0.95 + 0.30 * v)       # (round 3: wear that reads at normal zoom)
print('PANELART done')
