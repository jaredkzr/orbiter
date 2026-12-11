#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""The classic panel style's art (art contract v2: out/vessel-format/impl9-panels/ART-SPEC-v2.md; the sprite
list: sprites.py): every sprite's MATERIAL MAPS, modelled from scanned CC0 materials and baked in Blender
(panelart_blender.py: Cycles, orthographic, from the front), finished here and packed into the page sets the
run time lights live.

    panelart.py fetch                 download the CC0 sources (sources.json: URL, SHA-256) and unpack them
    panelart.py build [name ...]      bake (all, or the named sprites: a name bakes all its variants), then pack
    panelart.py pack                  finish, pack and encode from the bakes in the work folder:
                                      Textures/Panels/Classic/page<N>.dds       colour (DXT5, sRGB): albedo; alpha = coverage and contact shadow
                                                              page<N>_norm.dds  normal (BC5): x right, y up, z to the viewer; stored with green flipped, as the kit's
                                                              page<N>_rghn.dds  (DXT5, linear, half size): R occlusion, G smoothness, B metalness, A emission
                                                              atlas.json        the index, with the variants' counts
    panelart.py verify                two full builds into scratch folders: the same bytes (a page whose picture
                                      differs by at most one 8-bit step per texel before encoding is reported
                                      and passes, as partkit's normal maps); and the same as the tree's
    panelart.py preview <out.jpg> [name ...]   sprites relit by the contract's model (section 5): sun from the upper
                                      left, sun from the right, shade, night with the flood; and the Cycles
                                      reference under the HDRI

Options: --out DIR (default Textures/Panels/Classic), --work DIR (default out/panelart-work), --src DIR (default
out/panelart-src), --ppm N (default 8), --threads N (default: PANELART_THREADS, else all cores but two when no
Orbiter run holds its lock as the run starts, else 8), --blender PATH. PANELART_LOCK names a lock file the Blender
run waits on (flock).
Quick looks: --device gpu (or PANELART_DEVICE=gpu) bakes on the GPU (HIP). A GPU bake is not the CPU's bytes, so
it never writes the tree: it goes to out/panelart-preview (its own work folder, seeded once from the CPU's), and
each GPU Blender run waits on the Orbiter lock (the GPU is shared with the Vulkan tests: do not hold that lock
yourself; a run started under it is noticed and does not take it again). What is committed, and verify, are always the CPU's. While iterating: build the sprites that changed
and run check_atlas.py; verify once, before handing back. Run with the asset environment (numpy, scipy,
pillow, quicktex): out/assetvenv/bin/python Utils/PanelKit/panelart.py build

Nothing lit is baked: the colour pages are albedo, the only light kept is ray-traced occlusion under an even
dome (on the parts: the _rghn pages' R; on the plate round a part: its contact shadow, in the colour's alpha,
centred, at most 0.5, within 3 mm). Made here without Blender: the plate's tile (the paint scan itself, so that it
tiles exactly), the seven-segment glyphs (flat emitting shapes), the ADI ball's dome (a sphere's normals and its
rim's occlusion), the rotating parts' separate shadows.
"""

import argparse, filecmp, hashlib, json, math, os, shutil, subprocess, sys, tempfile, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'Utils', 'BlenderMsh'))
from sprites import sprites  # noqa: E402

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

PAGE = 2048
GUTTER = 16
PLATE = (86, 91, 96)        # the plate's paint, sRGB (#565B60)
SEG = {'green': (96, 236, 120), 'amber': (255, 176, 46), 'white': (244, 242, 228), 'red': (255, 66, 52), 'blue': (96, 170, 255)}
HDRI = 'studio_small_09_1k.hdr'

# the variants' counts (art contract v2, section 3; sprites.py); a name not here has one
from sprites import VARIANTS  # noqa: E402

ORBITER_LOCK = os.environ.get('PANELART_ORBITER_LOCK', '/home/jared/projects/orbiter/out/perf-review/.orbiter.lock')


def default_threads():
    """PANELART_THREADS; else all cores but two when no Orbiter run holds its lock right now, else 8"""
    if os.environ.get('PANELART_THREADS'): return int(os.environ['PANELART_THREADS'])
    n = os.cpu_count() or 8
    try:
        import fcntl
        with open(ORBITER_LOCK, 'a') as f:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB); fcntl.flock(f, fcntl.LOCK_UN)
        return max(8, n - 2)
    except (OSError, BlockingIOError):
        return 8


def holds_orbiter_lock():
    """True when a parent process is already a flock on ORBITER_LOCK: taking it again would wait on ourselves forever"""
    pid = os.getppid()
    while pid > 1:
        try:
            with open('/proc/%d/cmdline' % pid, 'rb') as f: argv = f.read().split(b'\0')
            with open('/proc/%d/stat' % pid) as f: ppid = int(f.read().rsplit(')', 1)[1].split()[1])
        except (OSError, ValueError, IndexError):
            return False
        if argv and os.path.basename(argv[0]) == b'flock':
            i = 1       # (flock's lock file is its first argument that is not an option)
            while i < len(argv) and argv[i].startswith(b'-'):
                i += 2 if argv[i] in (b'-w', b'--timeout', b'-E', b'--conflict-exit-code') else 1
            if i < len(argv) and os.path.abspath(argv[i].decode(errors='replace')) == os.path.abspath(ORBITER_LOCK):
                return True
        pid = ppid
    return False


def preview_dirs(a):
    """a GPU build: its own output and work folders, the bakes seeded once from the CPU work folder"""
    root = os.path.join(ROOT, 'out', 'panelart-preview')
    if os.path.abspath(a.out) == os.path.abspath(os.path.join(ROOT, 'Textures', 'Panels', 'Classic')): a.out = os.path.join(root, 'Classic')
    cpu_work = a.work
    a.work = os.path.join(root, 'work')
    s_, d_ = os.path.join(cpu_work, 'maps'), os.path.join(a.work, 'maps')
    if os.path.isdir(s_) and not os.path.isdir(d_): shutil.copytree(s_, d_)
    os.makedirs(a.work, exist_ok=True)
    print('PANELART GPU preview: writing to %s (not the tree)' % a.out)


GLASS = {'dial_glass', 'adi_glass', 'tape_glass', 'bar_glass', 'readout_glass', 'lamp_glass', 'button_glass'}
ROTATING = ('dial_needle', 'knob_cap', 'adi_bank_pointer')


def no_blender(n): return n in ('plate_grey', 'adi_shade', 'subpanel_tone') or n.startswith('seg_') or n.endswith('_shadow')


def all_sprites():
    """the contract's list with v2's additions: name -> spec"""
    s = dict(sprites())
    if 'dial_flange' not in s: s['dial_flange'] = dict(mm=(64, 64), rotates=False, slice=None, content=None, tile=False)
    return s


def vname(n, k): return n if k == 0 else '%s~%d' % (n, k)
def srgb(c): return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.clip(c, 0, None), 1 / 2.4) - 0.055)
def lin(c): return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def blur(m, sigma_px): return ndimage.gaussian_filter(m, sigma_px, mode='constant')
def blur_wrap(x, sigma): return ndimage.gaussian_filter(x, sigma, mode='wrap')


# ----------------------------------------------------------------------
# sources

def fetch(a):
    with open(os.path.join(HERE, 'sources.json')) as f: src = json.load(f)
    os.makedirs(os.path.join(a.src, 'x'), exist_ok=True)
    for s in src['files']:
        path = os.path.join(a.src, s['file'])
        if not os.path.exists(path):
            print('fetching', s['url'])
            req = urllib.request.Request(s['url'], headers={'User-Agent': 'panelart'})
            with urllib.request.urlopen(req) as r, open(path, 'wb') as o: shutil.copyfileobj(r, o)
        h = hashlib.sha256(open(path, 'rb').read()).hexdigest()
        if h != s['sha256']: raise SystemExit('%s: SHA-256 %s, expected %s' % (s['file'], h, s['sha256']))
        if path.endswith('.zip'):
            d = os.path.join(a.src, 'x', s['asset'])
            if not os.path.isdir(d):
                os.makedirs(d)
                with zipfile.ZipFile(path) as z:
                    for m in z.namelist():
                        if m.endswith('.png') and '/' not in m and '..' not in m: z.extract(m, d)
    print('%d sources verified in %s' % (len(src['files']), a.src))


def scan(a, asset, kind, n):
    """a scan's map at n x n (a whole tile: it still tiles), float 0..1"""
    im = Image.open(os.path.join(a.src, 'x', asset, '%s_1K-PNG_%s.png' % (asset, kind)))
    im = im.convert('RGB' if kind in ('Color', 'NormalGL') else 'L').resize((n, n), Image.LANCZOS)
    return np.asarray(im, np.float64) / 255.0


# ----------------------------------------------------------------------
# the bake (Blender)

def jobs_for(names):
    out = []
    for n in sorted(all_sprites()):
        if no_blender(n): continue
        if names and n not in names: continue
        for k in range(VARIANTS.get(n, 1)): out.append('%s#%d' % (n, k))
    return out


def bake(a, names):
    fetch(a)
    cmd = [a.blender, '-b', '--factory-startup', '-t', str(a.threads), '--python', os.path.join(HERE, 'panelart_blender.py'), '--', a.work, str(a.ppm),
           os.path.join(a.src, 'x'), os.path.join(a.src, HDRI)] + jobs_for(names)
    if a.device == 'gpu' and not holds_orbiter_lock(): cmd = ['flock', ORBITER_LOCK] + cmd       # (the GPU is shared with the Vulkan tests)
    if os.environ.get('PANELART_LOCK'): cmd = ['flock', os.environ['PANELART_LOCK']] + cmd
    log = os.path.join(a.work, 'bake.log')
    with open(log, 'w') as f: rc = subprocess.call(cmd, stdout=f, stderr=subprocess.STDOUT, env=dict(os.environ, PANELART_THREADS=str(a.threads), PANELART_DEVICE=a.device))
    txt = open(log, errors='replace').read()
    if rc != 0 or 'PANELART done' not in txt:
        print('\n'.join(txt.splitlines()[-30:]))
        raise SystemExit('the bake failed (log: %s)' % log)
    print('%d sprites baked' % txt.count('PANELART baked'))


# ----------------------------------------------------------------------
# finishing a sprite: a dict of float maps, top row first
#   colour (h, w, 3: sRGB-encoded albedo), alpha, normal (h, w, 3), smooth, ao, metal, emis

def blank(h, w):
    n = np.zeros((h, w, 3)); n[..., 2] = 1.0
    return dict(colour=np.zeros((h, w, 3)), alpha=np.zeros((h, w)), normal=n, smooth=np.zeros((h, w)), ao=np.ones((h, w)), metal=np.zeros((h, w)), emis=np.zeros((h, w)))


def load(a, name, k):
    """a bake as straight maps"""
    z = np.load(os.path.join(a.work, 'maps', '%s__v%d.npz' % (name, k)))
    al = np.clip(z['alpha'].astype(np.float64), 0, 1)
    h, w = al.shape
    d = np.maximum(al, 1e-6)
    m = blank(h, w)
    vis = al > 1e-4
    m['alpha'] = al
    m['colour'] = srgb(np.clip(np.where(vis[..., None], z['albedo'] / d[..., None], 0.0), 0, 1))
    nr = np.where(vis[..., None], z['normal'] / d[..., None], np.array([0.0, 0.0, 1.0]))
    nr[..., 2] = np.maximum(nr[..., 2], 0.25)         # (what faces away at a silhouette is drawn in to the viewer's side)
    m['normal'] = nr / np.maximum(np.linalg.norm(nr, axis=2, keepdims=True), 1e-6)
    m['smooth'] = np.clip(1.0 - np.where(vis, z['rough'] / d, 1.0), 0, 1)
    m['metal'] = np.clip(np.where(vis, z['metal'] / d, 0.0), 0, 1)
    m['ao'] = np.clip(np.where(vis, z['ao'] / d, 1.0), 0, 1)
    m['emis'] = np.where(vis & (z['emit'].max(axis=2) / d > 0.02) & (al > 0.5), 1.0, 0.0)
    m['_ao_plate'] = np.clip(z['ao_plate'].astype(np.float64), 0, 1)
    m['_beauty'] = z['beauty_plate'].astype(np.float64)
    m['_height'] = np.where(vis, z['height'] / d, 0.0)
    return m


def contact(m, ppm, amax=0.5, reach=3.0):
    """the part over the shadow it casts on the plate under an even dome: black, by alpha, centred, within `reach` mm"""
    al = m['alpha']
    sil = al > 0.5
    dist = ndimage.distance_transform_edt(~sil) / ppm if sil.any() else np.full(al.shape, 1e3)
    sh = np.clip((1.0 - m['_ao_plate']) * 0.95, 0, amax) * np.clip(1.0 - dist / reach, 0, 1) ** 0.8
    out = dict(m)
    a2 = al + (1 - al) * sh
    k = np.where(a2 > 1e-6, al / np.maximum(a2, 1e-6), 0.0)
    out['alpha'] = a2
    out['colour'] = m['colour'] * k[..., None]          # (the shadow's colour is black)
    for c in ('smooth', 'metal', 'emis'): out[c] = m[c] * k
    out['ao'] = m['ao'] * k + (1 - k)
    n = m['normal'] * k[..., None]; n[..., 2] += (1 - k)
    out['normal'] = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    return out


def circle(m):
    h, w = m['alpha'].shape
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2)
    m['alpha'] = m['alpha'] * np.clip(min(w, h) / 2 - 1.5 - r, 0, 1)
    return m


def uniform9(m, mg, centre=True):
    """a 9-slice's edges and centre made constant along the direction they stretch (every channel); centre False:
    the centre kept as baked (a lamp's lens: its bulbs' spots stretch with the lamp)"""
    out = {}
    for c, img in m.items():
        if c.startswith('_'): out[c] = img; continue
        h, w = img.shape[:2]
        o = img.copy()
        o[:mg, mg:w - mg] = img[:mg, w // 2][:, None]
        o[h - mg:, mg:w - mg] = img[h - mg:, w // 2][:, None]
        o[mg:h - mg, :mg] = img[h // 2, :mg][None, :]
        o[mg:h - mg, w - mg:] = img[h // 2, w - mg:][None, :]
        if centre: o[mg:h - mg, mg:w - mg] = img[h // 2, w // 2]
        out[c] = o
    return out


def plate_grey(a, n):
    """the plate's paint: scans themselves, one of their tiles to the sprite (so it tiles exactly), its colour
    brought to the contract's grey with a little of its own fine variation; its relief and sheen from the scan"""
    m = blank(n, n)
    c = lin(scan(a, 'Plastic010', 'Color', n))
    lum = c @ np.array([0.2126, 0.7152, 0.0722])
    v = 1.0 + 0.5 * (lum / lum.mean() - 1.0)
    v = 1.0 + (v - blur_wrap(v, n / 24.0))      # (the scan's coarse mottle would show the tile's repeat: its fine grain only)
    rgb = np.array(PLATE, np.float64) / 255.0
    col = srgb(np.clip(lin(rgb)[None, None, :] * v[..., None], 0, 1))
    col += rgb - col.mean(axis=(0, 1))
    m['colour'] = col
    m['alpha'][:] = 1.0
    nm = scan(a, 'Leather026', 'NormalGL', n) * 2.0 - 1.0        # (a fine pebble: the enamel's orange peel)
    nm[..., :2] *= 0.6
    nm[..., 2] = np.sqrt(np.clip(1 - nm[..., 0] ** 2 - nm[..., 1] ** 2, 0.05, 1))
    m['normal'] = nm / np.linalg.norm(nm, axis=2, keepdims=True)
    r = scan(a, 'Plastic010', 'Roughness', n)
    r = r - blur_wrap(r, n / 24.0)
    m['smooth'] = np.clip(0.40 - 0.6 * r, 0.30, 0.50)
    return m


def seg_glyph(colour, glyph, ppm):
    """one seven-segment cell (6 x 10 mm): the lit segments (they emit; a soft glow about them); `ghost`: all seven, unlit"""
    SS = 6
    w, h = int(round(6 * ppm)), int(round(10 * ppm))
    k = ppm * SS
    segs = {'0': 'abcdef', '1': 'bc', '2': 'abged', '3': 'abgcd', '4': 'fgbc', '5': 'afgcd', '6': 'afgedc', '7': 'abc', '8': 'abcdefg', '9': 'abfgcd', 'minus': 'g', 'dp': '', 'ghost': 'abcdefg'}[glyph]
    x0, x1, yt, ym, yb, t = 1.05, 4.25, 1.5, 5.0, 8.5, 0.62
    sl = math.tan(math.radians(6.0))
    def P(x, y): return ((x + (5.0 - y) * sl) * k, y * k)
    def hseg(y):
        g = 0.14
        return [P(x0 + g + t / 2, y), P(x0 + g + t, y - t / 2), P(x1 - g - t, y - t / 2), P(x1 - g - t / 2, y), P(x1 - g - t, y + t / 2), P(x0 + g + t, y + t / 2)]
    def vseg(x, ya, yb_):
        g = 0.14
        return [P(x, ya + g + t / 2), P(x + t / 2, ya + g + t), P(x + t / 2, yb_ - g - t), P(x, yb_ - g - t / 2), P(x - t / 2, yb_ - g - t), P(x - t / 2, ya + g + t)]
    shapes = {'a': hseg(yt), 'g': hseg(ym), 'd': hseg(yb), 'f': vseg(x0 + t / 2, yt, ym), 'b': vseg(x1 - t / 2, yt, ym), 'e': vseg(x0 + t / 2, ym, yb), 'c': vseg(x1 - t / 2, ym, yb)}
    im = Image.new('L', (w * SS, h * SS), 0)
    d = ImageDraw.Draw(im)
    for s in segs: d.polygon(shapes[s], fill=255)
    if glyph == 'dp':
        cx, cy = P(5.15, 8.5)
        d.ellipse([cx - 0.36 * k, cy - 0.36 * k, cx + 0.36 * k, cy + 0.36 * k], fill=255)
    mask = np.asarray(im.resize((w, h), Image.LANCZOS), np.float64) / 255.0
    col = np.array(SEG[colour], np.float64) / 255.0
    m = blank(h, w)
    m['smooth'][:] = 0.5
    if glyph == 'ghost':
        m['colour'][:] = np.maximum(col * 0.30 + 0.05, 30 / 255.0)
        m['alpha'] = mask * 0.16
        return m
    halo = np.clip(blur(mask, 0.50 * ppm) * 0.85, 0, 1) * 0.42
    al = np.clip(mask + (1 - mask) * halo, 0, 1)
    edge = np.minimum.reduce(np.meshgrid(np.minimum(np.arange(w) + 0.5, w - np.arange(w) - 0.5), np.minimum(np.arange(h) + 0.5, h - np.arange(h) - 0.5)))
    m['colour'][:] = col
    m['alpha'] = al * np.clip(edge / (0.25 * ppm), 0, 1)
    m['emis'] = (m['alpha'] > 0).astype(np.float64)
    return m


def adi_shade(n):
    """over the ADI's hole: the ball's dome. Its normals are a sphere's (the run time's light makes the highlight);
    its alpha is only the occlusion of the ball's rim under the case (black), nothing lit"""
    R = 0.84 * n / 2
    yy, xx = np.mgrid[0:n, 0:n]
    x, y = (xx + 0.5 - n / 2) / R, -(yy + 0.5 - n / 2) / R
    r2 = x * x + y * y
    z = np.sqrt(np.clip(1 - r2, 0, 1))
    m = blank(n, n)
    inside = np.clip((1.012 - np.sqrt(r2)) / 0.012, 0, 1)
    m['alpha'] = np.clip(0.55 * (1 - z) ** 1.6, 0, 0.5) * inside
    nr = np.dstack([x * 0.85, y * 0.85, np.maximum(z, 0.3)])
    nr = np.where((r2 < 1)[..., None], nr, np.array([0.0, 0.0, 1.0]))
    m['normal'] = nr / np.linalg.norm(nr, axis=2, keepdims=True)
    m['smooth'][:] = 0.55
    m['ao'] = np.where(r2 < 1, np.clip(0.35 + 0.65 * z ** 0.7, 0, 1), 1.0)
    return m


def finish(a, name, k, spec):
    ppm = a.ppm
    w, h = int(round(spec['mm'][0] * ppm)), int(round(spec['mm'][1] * ppm))
    if name == 'plate_grey': return plate_grey(a, w)
    if name.startswith('seg_'):
        _, c, g = name.split('_')
        return seg_glyph(c, g, ppm)
    if name == 'adi_shade': return adi_shade(w)
    if name == 'subpanel_tone':
        # a sub-panel's tone: a flat overlay, darker or lighter by a few per cent (each variant another)
        black, al = ((True, 0.10), (True, 0.04), (False, 0.03), (False, 0.07))[k % 4]
        m = blank(h, w)
        m['colour'][:] = 0.0 if black else 0.94
        m['alpha'][:] = al
        m['smooth'][:] = 0.35
        return m
    if name.endswith('_shadow'):
        src = finish(a, name[:-7], 0, all_sprites()[name[:-7]])
        m = blank(h, w)
        m['alpha'] = np.clip(blur((src['alpha'] > 0.5).astype(np.float64), 0.45 * ppm), 0, 1) * 0.5
        return circle(m)
    m = load(a, name, k)
    assert m['alpha'].shape == (h, w), (name, m['alpha'].shape)
    if name in GLASS:
        # a pane: its faint tint at a few per cent; its bow (the normals) and its polish are what the run time lights
        m['alpha'] = m['alpha'] * 0.05
        m['ao'][:] = 1.0
    elif name == 'plate_edge':
        # the slab's border band only (the flat is the tiled paint's): its chamfer's normals; coverage fades inwards
        yy, xx = np.mgrid[0:h, 0:w]
        d = np.minimum.reduce([xx + 0.5, yy + 0.5, w - xx - 0.5, h - yy - 0.5]) / ppm
        m['alpha'] = m['alpha'] * np.clip((3.2 - d) / 1.6, 0, 1)
        rgb = np.array(PLATE, np.float64) / 255.0
        flat = m['colour'][h // 2 - 4:h // 2 + 4, w // 2 - 4:w // 2 + 4].mean(axis=(0, 1))
        m['colour'] = np.clip(m['colour'] + (rgb - flat), 0, 1)
    elif name == 'subpanel':
        # a let-in plate's border band and its corner fasteners (the face is the tiled paint's, under its tone)
        yy, xx = np.mgrid[0:h, 0:w]
        d = np.minimum.reduce([xx + 0.5, yy + 0.5, w - xx - 0.5, h - yy - 0.5]) / ppm
        fast = blur((m['_height'] > 0.78).astype(np.float64), 0.25 * ppm) > 0.2       # (the fasteners with their grommets' rims)
        rgb = np.array(PLATE, np.float64) / 255.0
        flat = m['colour'][h // 2 - 4:h // 2 + 4, w // 2 - 4:w // 2 + 4].mean(axis=(0, 1))
        m['colour'] = np.where(fast[..., None], m['colour'], np.clip(m['colour'] + (rgb - flat), 0, 1))
        m['alpha'] = m['alpha'] * np.maximum(np.clip((2.0 - d) / 0.8, 0, 1), blur(fast.astype(np.float64), 0.6))
        m['alpha'] = np.where(fast, 1.0, m['alpha'])
        m = contact(m, ppm)
    elif name in ROTATING: m = circle(m)
    elif name == 'dial_face': pass        # (inside the bezel: no shadow of its own on the plate)
    else: m = contact(m, ppm)
    if spec['slice']:
        m = uniform9(m, int(round(spec['slice'] * ppm)), centre=not name.startswith('lamp_'))       # (lamp lenses and their glass keep their baked centre)
    # albedo within the contract's range (sRGB 30 .. 240; emitting texels keep their light's colour; the shadow is black)
    lo, hi = 30 / 255.0, 240 / 255.0
    c = m['colour']
    mx = c.max(axis=2, keepdims=True)
    body = ((mx[..., 0] > 0.004) & (m['alpha'] > 0.02) & (m['emis'] < 0.5))[..., None]
    c = np.where(body & (mx > hi), c * hi / np.maximum(mx, 1e-6), c)
    c = np.where(body & (mx < lo), c + (lo - mx), c)
    m['colour'] = np.clip(c, 0, 1)
    return m


# ----------------------------------------------------------------------
# packing and encoding

def dilate_into(vis, *arrs):
    """texels that are not visible take the nearest visible texel's values"""
    if vis.all() or not vis.any(): return arrs
    idx = ndimage.distance_transform_edt(~vis, return_distances=False, return_indices=True)
    return tuple(x[idx[0], idx[1]] for x in arrs)


def pack_rects(sizes):
    """free-rectangle packing with gutters: (page, x, y) per name; the largest first, pages filled in order"""
    order = sorted(sizes, key=lambda n: (-sizes[n][0] * sizes[n][1], n))
    pages, place = [], {}
    for n in order:
        w, h = sizes[n]
        W, H = w + GUTTER, h + GUTTER
        for pg in range(len(pages) + 1):
            if pg == len(pages): pages.append([(GUTTER, GUTTER, PAGE - GUTTER, PAGE - GUTTER)])
            free = pages[pg]
            best = None
            for i, (fx, fy, fw, fh) in enumerate(free):
                if W <= fw and H <= fh:
                    key = (min(fw - W, fh - H), fy, fx)
                    if best is None or key < best[0]: best = (key, i)
            if best is None: continue
            fx, fy, fw, fh = free.pop(best[1])
            place[n] = (pg, fx, fy)
            if fw - W >= fh - H:
                if fw - W > 0: free.append((fx + W, fy, fw - W, fh))
                if fh - H > 0: free.append((fx, fy + H, W, fh - H))
            else:
                if fh - H > 0: free.append((fx, fy + H, fw, fh - H))
                if fw - W > 0: free.append((fx + W, fy, fw - W, H))
            break
    return place, len(pages)


def finished(a):
    """every sprite and variant, finished: name~k -> (name, maps)"""
    spec = all_sprites()
    out = {}
    for n in sorted(spec):
        for k in range(VARIANTS.get(n, 1)): out[vname(n, k)] = (n, finish(a, n, k, spec[n]))
    return out


def pack(a):
    import ddsenc
    spec = all_sprites()
    fin = finished(a)
    place, npages = pack_rects({vn: (m['alpha'].shape[1], m['alpha'].shape[0]) for vn, (n, m) in fin.items()})
    col = [np.zeros((PAGE, PAGE, 4)) for _ in range(npages)]
    nrm = [np.zeros((PAGE, PAGE, 3)) for _ in range(npages)]
    rgh = [np.zeros((PAGE, PAGE, 4)) for _ in range(npages)]
    for pgn in nrm: pgn[..., 2] = 1.0
    for pgr in rgh: pgr[..., 0] = 1.0
    g = GUTTER // 2
    for vn, (pg, x, y) in place.items():
        n, m = fin[vn]
        h, w = m['alpha'].shape
        vis = m['alpha'] > 1.0 / 255
        tile = spec[n]['tile']
        r4 = np.dstack([m['ao'], m['smooth'], m['metal'], m['emis']])
        c3 = m['colour']
        if not tile: c3, r4 = dilate_into(vis, c3, r4)
        c4 = np.dstack([c3, m['alpha']])
        nr = np.where(vis[..., None], m['normal'], np.array([0.0, 0.0, 1.0]))
        mode = 'wrap' if tile else 'edge'
        pc, pr, pn = (np.pad(z_, ((g, g), (g, g), (0, 0)), mode=mode) for z_ in (c4, r4, nr))
        if not tile:
            pc[..., 3] = 0; pc[g:g + h, g:g + w, 3] = m['alpha']
            pn[:] = (0.0, 0.0, 1.0); pn[g:g + h, g:g + w] = nr
        col[pg][y - g:y + h + g, x - g:x + w + g] = pc
        rgh[pg][y - g:y + h + g, x - g:x + w + g] = pr
        nrm[pg][y - g:y + h + g, x - g:x + w + g] = pn
    os.makedirs(a.out, exist_ok=True)
    pdir = os.path.join(a.work, 'pages')
    os.makedirs(pdir, exist_ok=True)
    for old in os.listdir(a.out):
        if old.startswith('page') and old.endswith(('.png', '.dds')): os.remove(os.path.join(a.out, old))
    def to8(x): return (np.clip(x, 0, 1) * 255.0 + 0.5).astype(np.uint8)
    names = []
    for i in range(npages):
        c8 = to8(col[i])
        Image.fromarray(c8, 'RGBA').save(os.path.join(pdir, 'page%d.png' % i), compress_level=6)
        ddsenc.write(os.path.join(a.out, 'page%d.dds' % i), PAGE, PAGE, 'DXT5', ddsenc.encode(ddsenc.mips(c8.astype(np.float32) / 255.0, 'color'), 'DXT5'))
        # the normal page: x and y, full size; green as the kit's maps (flipped once, here: a facet facing the top
        # of the panel stores G < 128)
        nn = nrm[i] * 0.5 + 0.5
        nn[..., 1] = 1.0 - nn[..., 1]
        n8 = to8(nn)
        Image.fromarray(n8, 'RGB').save(os.path.join(pdir, 'page%d_norm.png' % i), compress_level=6)
        nf = np.dstack([n8.astype(np.float32) / 255.0, np.ones((PAGE, PAGE, 1), np.float32)])
        ddsenc.write(os.path.join(a.out, 'page%d_norm.dds' % i), PAGE, PAGE, 'ATI2', ddsenc.encode(ddsenc.mips(nf, 'normal'), 'ATI2'))
        # occlusion, smoothness, metalness, emission: linear, half size
        r8 = to8(rgh[i].reshape(PAGE // 2, 2, PAGE // 2, 2, 4).mean(axis=(1, 3)))
        Image.fromarray(r8, 'RGBA').save(os.path.join(pdir, 'page%d_rghn.png' % i), compress_level=6)
        ddsenc.write(os.path.join(a.out, 'page%d_rghn.dds' % i), PAGE // 2, PAGE // 2, 'DXT5', ddsenc.encode(ddsenc.mips(r8.astype(np.float32) / 255.0, 'linear'), 'DXT5'))
        names.append('page%d.dds' % i)
    atlas = {'pxPerMm': a.ppm, 'relit': True, 'pages': names, 'variants': {n: c for n, c in sorted(VARIANTS.items()) if c > 1}, 'sprites': {}}
    for vn in sorted(fin):
        n, m = fin[vn]
        pg, x, y = place[vn]
        h, w = m['alpha'].shape
        e = {'page': pg, 'rect': [x, y, w, h]}
        if spec[n]['rotates']: e['pivot'] = [w / 2, h / 2]
        if spec[n]['slice']:
            mg = int(round(spec[n]['slice'] * a.ppm))
            e['slice'] = [mg, mg, mg, mg]
        if spec[n]['content']: e['content'] = [int(round(v * a.ppm)) for v in spec[n]['content']]
        atlas['sprites'][vn] = e
    with open(os.path.join(a.out, 'atlas.json'), 'w') as f:
        json.dump(atlas, f, indent=1, sort_keys=True)
        f.write('\n')
    check(spec, fin)
    print('%d sprites (with variants) on %d page sets -> %s' % (len(fin), npages, a.out))


def check(spec, fin):
    """the contract's rules the atlas check cannot see in DDS pages"""
    for vn, (n, m) in fin.items():
        h, w = m['alpha'].shape
        if spec[n]['rotates']:
            yy, xx = np.mgrid[0:h, 0:w]
            out = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2) > min(w, h) / 2
            if (m['alpha'][out] > 8 / 255).any(): raise SystemExit('%s: alpha outside the inscribed circle' % vn)
        if n in GLASS and m['alpha'].max() > 0.15: raise SystemExit('%s: a glass pane above 0.15' % vn)
        lit = n.endswith('_on') or n.endswith('_lit') or (n.startswith('seg_') and not n.endswith('ghost'))
        if not lit and m['emis'].max() > 0: raise SystemExit('%s: an emission mask on a sprite that never lights' % vn)
        ln = np.linalg.norm(m['normal'], axis=2)
        if (np.abs(ln - 1) > 0.1).any() or (m['normal'][..., 2] < 0.2).any(): raise SystemExit('%s: a normal off the unit hemisphere' % vn)
        vis = (m['alpha'] > 0.5) & (m['emis'] < 0.5)
        if vis.any() and m['colour'][vis].max() > 245 / 255: raise SystemExit('%s: albedo above sRGB 245' % vn)


def build(a):
    os.makedirs(a.work, exist_ok=True)
    bake(a, a.names)
    pack(a)


def verify(a):
    roots = []
    for k in (1, 2):
        root = tempfile.mkdtemp(prefix='panelart_verify%d_' % k, dir=a.work)
        b = argparse.Namespace(**vars(a)); b.out = os.path.join(root, 'out'); b.work = os.path.join(root, 'work'); b.names = []; b.device = 'cpu'
        build(b)
        roots.append(root)
    bad = tol = stale = 0
    files = sorted(os.listdir(os.path.join(roots[0], 'out')))
    for f in files:
        p1, p2, p3 = os.path.join(roots[0], 'out', f), os.path.join(roots[1], 'out', f), os.path.join(a.out, f)
        if not (os.path.exists(p2) and filecmp.cmp(p1, p2, shallow=False)):
            g1, g2 = (os.path.join(r, 'work', 'pages', f[:-4] + '.png') for r in roots)
            d = None
            if f.endswith('.dds') and os.path.exists(g1) and os.path.exists(g2):
                x, y = np.asarray(Image.open(g1), np.int16), np.asarray(Image.open(g2), np.int16)
                if x.shape == y.shape: d = np.abs(x - y).max(axis=2)
            if d is not None and d.max() <= 1: tol += 1; print('WITHIN TOLERANCE %s: %d texels differ, by at most 1 step' % (f, int((d > 0).sum())))
            else: bad += 1; print('DIFFERS', f, '' if d is None else '(%d texels, by up to %d steps)' % (int((d > 0).sum()), int(d.max())))
        if not (os.path.exists(p3) and filecmp.cmp(p1, p3, shallow=False)): stale += 1; print('NOT AS IN THE TREE', f)
    print('verify: %d files, %d differ between two builds (%d more within one step), %d differ from %s' % (len(files), bad, tol, stale, a.out))
    if not bad and not a.keep:
        for r in roots: shutil.rmtree(r)
    sys.exit(1 if bad else 0)


# ----------------------------------------------------------------------
# a look without the game: the contract's relighting model (section 5), over the plate's paint

def stored(m):
    """a sprite's maps as the pages store them: colour (sRGB RGBA), normal (x, y with green as the kit's: y down the
    image), _rghn (occlusion, smoothness, metalness, emission)"""
    n = m['normal'] * 0.5 + 0.5
    n = np.dstack([n[..., 0], 1.0 - n[..., 1], n[..., 2]])
    return np.dstack([m['colour'], m['alpha']]), n, np.dstack([m['ao'], m['smooth'], m['metal'], m['emis']])


def relight(m, plate, light):
    """the sprite over the plate's paint, both lit by the shared model (lightmodel.shade: the run time's)"""
    import lightmodel as lm
    h, w = m['alpha'].shape
    ys, xs = np.mgrid[0:h, 0:w]
    pl = {k_: v[ys % v.shape[0], xs % v.shape[1]] for k_, v in plate.items() if not k_.startswith('_')}
    under = lm.shade(*stored(pl), light)
    over = lm.shade(*stored(m), light)
    a_ = over[..., 3:]
    return srgb(np.clip(over[..., :3] * a_ + under[..., :3] * (1 - a_), 0, 1))


def preview(a):
    spec = all_sprites()
    out = a.names[0]
    want = a.names[1:]
    plate = plate_grey(a, int(round(64 * a.ppm)))
    import lightmodel as lm
    def unit(v): return tuple(np.array(v, float) / np.linalg.norm(v))
    cases = [('sun upper left', lm.Light(sun=unit((-0.55, 0.55, 0.63)), sunE=1.0, sky=(0.10, 0.13, 0.18), cabin=lm.cockpit_cabin(1.0, False))),
             ('sun right, low', lm.Light(sun=unit((0.85, 0.1, 0.5)), sunE=1.0, sky=(0.10, 0.13, 0.18), cabin=lm.cockpit_cabin(1.0, False))),
             ('shade', lm.Light(sunE=0.0, sky=(0.20, 0.26, 0.36), ground=(0.08, 0.08, 0.07), cabin=lm.cockpit_cabin(0.0, False))),
             ('night, flood', lm.Light(sunE=0.0, flood=(0.60, 0.552, 0.468), cabin=lm.cockpit_cabin(0.0, True)))]
    rows = []
    for n in sorted(spec):
        if want and not any(n.startswith(p_) for p_ in want): continue
        for k in range(VARIANTS.get(n, 1)):
            try: m = finish(a, n, k, spec[n])
            except FileNotFoundError: continue
            ims = [relight(m, plate, lt) for _, lt in cases]
            if '_beauty' in m: ims.append(srgb(np.clip(m['_beauty'], 0, 1)))
            rows.append((vname(n, k), [Image.fromarray((np.clip(i, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGB') for i in ims]))
    W = max(sum(i.size[0] + 6 for i in ims) for _, ims in rows) + 10
    H = sum(ims[0].size[1] + 20 for _, ims in rows) + 24
    sheet = Image.new('RGB', (W, H), (30, 31, 33))
    d = ImageDraw.Draw(sheet)
    d.text((4, 4), '   |   '.join(c[0] for c in cases) + '   |   Cycles under the HDRI (reference, not packed)', fill=(230, 220, 160))
    y = 22
    for name, ims in rows:
        x = 4
        for im in ims: sheet.paste(im, (x, y)); x += im.size[0] + 6
        d.text((4, y + ims[0].size[1] + 2), name, fill=(200, 200, 190))
        y += ims[0].size[1] + 20
    sheet.save(out, quality=90)
    print(out, sheet.size)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('command', choices=['fetch', 'build', 'pack', 'verify', 'preview'])
    ap.add_argument('names', nargs='*')
    ap.add_argument('--out', default=os.path.join(ROOT, 'Textures', 'Panels', 'Classic'))
    ap.add_argument('--work', default=os.path.join(ROOT, 'out', 'panelart-work'))
    ap.add_argument('--src', default=os.path.join(ROOT, 'out', 'panelart-src'))
    ap.add_argument('--ppm', type=float, default=8.0)
    ap.add_argument('--threads', type=int, default=None)
    ap.add_argument('--device', choices=['cpu', 'gpu'], default=os.environ.get('PANELART_DEVICE', 'cpu'))
    ap.add_argument('--blender', default='/snap/bin/blender')
    ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()
    if a.threads is None: a.threads = default_threads()
    if a.command == 'verify': a.device = 'cpu'       # (what is committed is the CPU's bytes)
    if a.device == 'gpu' and a.command in ('build', 'pack', 'preview'): preview_dirs(a)
    os.makedirs(a.work, exist_ok=True)
    {'fetch': fetch, 'build': build, 'pack': pack, 'verify': verify, 'preview': preview}[a.command](a)


if __name__ == '__main__':
    main()
