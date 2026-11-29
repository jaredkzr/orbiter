#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""The classic panel style's art: every sprite of the art contract
(out/vessel-format/impl9-panels/ART-SPEC.md; the list: sprites.py), modelled
and rendered in Blender (panelart_blender.py: Cycles, orthographic, from the
front), finished here and packed into the atlas the runtime reads.

    panelart.py build [name ...]   render (all, or the named sprites again), finish, pack, encode:
                                   Textures/Panels/Classic/page<N>.dds (2048, DXT5, sRGB, mips), atlas.json
    panelart.py pack               finish, pack and encode from the renders already in the work folder
    panelart.py verify             two full builds into scratch folders: the same bytes (a page whose
                                   picture differs by at most one 8-bit step per texel before encoding is
                                   reported and passes, as partkit's normal maps: Cycles is not exact
                                   from run to run); and the same as the tree's
    panelart.py sheet <out.png>    every finished sprite on the plate's grey, for a look

Options: --out DIR (default Textures/Panels/Classic), --work DIR (default out/panelart-work), --ppm N
(default 8), --threads N (default 8 or PANELART_THREADS), --blender PATH. PANELART_LOCK names a lock file
the Blender run waits on (flock). Run with the asset environment (numpy, scipy, pillow, quicktex):
out/assetvenv/bin/python Utils/PanelKit/panelart.py build

What Blender renders: the hardware (plate edge, screws, bezels, faces, needles, hubs, frames, lenses lit
and unlit, nuts, bats, guards, buttons, knobs, the lever, the MFD's case and keys, the ADI's case, symbol
and pointer) and what the cover glasses mirror. What is made here, without Blender: the plate's tileable
paint (band-limited noise: it must tile exactly), the seven-segment glyphs (flat light: drawn, with their
glow), the ADI ball's shading (a sphere's, by formula), the shadows parts cast on the plate (the contract's
model: the part's outline, offset down and right, blurred, at most 0.55), the rotating parts' separate
shadows, the lit lenses' glow. Same inputs, same bytes (but see verify).
"""

import argparse, filecmp, json, math, os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'Utils', 'BlenderMsh'))
from sprites import sprites, COLOURS  # noqa: E402

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

PAGE = 2048
GUTTER = 16
PLATE = (86, 91, 96)        # the plate's paint, sRGB (#565B60)
SEG = {'green': (96, 236, 120), 'amber': (255, 176, 46), 'white': (244, 242, 228), 'red': (255, 66, 52), 'blue': (96, 170, 255)}

# shadows on the plate: (dx, dy [mm, down-right], blur sigma [mm], alpha); None: no shadow (flush or rotating parts)
SHADOW = {
    'plate_screw': (0.3, 0.45, 0.35, 0.5), 'dial_bezel': (0.45, 0.65, 0.5, 0.5), 'dial_hub': (0.5, 0.75, 0.6, 0.5),
    'tape_bezel': (0.3, 0.4, 0.3, 0.45), 'bar_slot': (0.3, 0.4, 0.3, 0.45), 'readout_window': (0.3, 0.4, 0.3, 0.45),
    'tape_pointer': (0.3, 0.45, 0.4, 0.4), 'lamp': (0.3, 0.4, 0.3, 0.45), 'warn_frame': (0.3, 0.4, 0.3, 0.45),
    'switch_nut': (0.7, 1.0, 0.8, 0.5), 'switch_bat': (1.0, 1.5, 1.1, 0.42), 'guard': (1.0, 1.5, 1.2, 0.5),
    'button': (0.8, 1.1, 0.9, 0.5), 'button_pressed': (0.6, 0.85, 0.8, 0.45), 'knob_skirt': (0.55, 0.8, 0.5, 0.55),
    'lever_slot': (0.25, 0.35, 0.25, 0.4), 'lever_handle': (1.0, 1.5, 1.2, 0.5), 'mfd_bezel': (0.45, 0.6, 0.5, 0.5),
    'mfd_button': (0.45, 0.65, 0.5, 0.5), 'mfd_button_pressed': (0.25, 0.35, 0.4, 0.35), 'adi_case': (0.4, 0.55, 0.45, 0.5),
    'adi_symbol': (0.7, 1.0, 0.8, 0.4),
}
GLASS = {'dial_glass': ('disc', 0.905 * 32.0), 'adi_glass': ('disc', 0.84 * 64.0), 'tape_glass': ('rect', 14.0, 34.0), 'bar_glass': ('rect', 7.0, 35.0),
         'readout_glass': ('rect', 27.0, 7.0)}


def srgb(c): return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.clip(c, 0, None), 1 / 2.4) - 0.055)
def lin(c): return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def shadow_key(name):
    if name.startswith('lamp_'): return 'lamp'
    if name.startswith('switch_bat'): return 'switch_bat'
    if name.startswith('guard_'): return 'guard'
    if name.startswith('button_'): return 'button_pressed' if name.endswith('pressed') else 'button'
    return name


def render(a, names):
    cmd = [a.blender, '-b', '--factory-startup', '-t', str(a.threads), '--python', os.path.join(HERE, 'panelart_blender.py'), '--', a.work, str(a.ppm)] + list(names)
    if os.environ.get('PANELART_LOCK'): cmd = ['flock', os.environ['PANELART_LOCK']] + cmd
    log = os.path.join(a.work, 'render.log')
    with open(log, 'w') as f: rc = subprocess.call(cmd, stdout=f, stderr=subprocess.STDOUT, env=dict(os.environ, PANELART_THREADS=str(a.threads)))
    txt = open(log, errors='replace').read()
    if rc != 0 or 'PANELART done' not in txt:
        print('\n'.join(txt.splitlines()[-30:]))
        raise SystemExit('the render failed (log: %s)' % log)
    print('%d sprites rendered' % txt.count('PANELART rendered'))


def load(a, name):
    """a render: straight RGBA, float, sRGB-encoded colour, top row first"""
    p = np.load(os.path.join(a.work, 'render', name + '.npy')).astype(np.float64)
    al = np.clip(p[..., 3], 0, 1)
    rgb = np.where(al[..., None] > 1e-6, p[..., :3] / np.maximum(al[..., None], 1e-6), 0.0)
    return np.dstack([srgb(np.clip(rgb, 0, 1)), al])


def blur(m, sigma_px): return ndimage.gaussian_filter(m, sigma_px, mode='constant')


def with_shadow(img, ppm, dx, dy, sig, amax):
    """the part over its own shadow on the plate"""
    al = img[..., 3]
    sh = ndimage.shift(al, (dy * ppm, dx * ppm), order=1, mode='constant')
    sh = np.clip(blur(sh, sig * ppm), 0, 1) * amax
    out = img.copy()
    out[..., 3] = al + (1 - al) * sh
    k = np.where(out[..., 3] > 1e-6, al / np.maximum(out[..., 3], 1e-6), 0.0)
    out[..., :3] = img[..., :3] * k[..., None]          # (the shadow is black)
    return out


def circle(img):
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2)
    img[..., 3] *= np.clip(min(w, h) / 2 - 1.5 - r, 0, 1)
    return img


def uniform9(img, m):
    """a 9-slice's edges and centre made constant along the direction they stretch"""
    h, w = img.shape[:2]
    out = img.copy()
    out[:m, m:w - m] = img[:m, w // 2][:, None, :]
    out[h - m:, m:w - m] = img[h - m:, w // 2][:, None, :]
    out[m:h - m, :m] = img[h // 2, :m][None, :, :]
    out[m:h - m, w - m:] = img[h // 2, w - m:][None, :, :]
    out[m:h - m, m:w - m] = img[h // 2, w // 2]
    return out


def glow(img, ppm, thresh=0.62, sig=0.9, gain=0.5):
    """a lit lens's light spilling over what is round it"""
    lum = img[..., :3].max(axis=2) * img[..., 3]
    core = np.clip((lum - thresh) / (1 - thresh), 0, 1)
    col = img[..., :3] * core[..., None]
    g = np.dstack([blur(col[..., i], sig * ppm) for i in range(3)]) * gain
    out = img.copy()
    out[..., :3] = 1 - (1 - img[..., :3]) * (1 - np.clip(g, 0, 1))        # (screen)
    return out


# ----------------------------------------------------------------------
# sprites made without Blender

def plate_grey(n):
    """the plate's paint: a fine orange-peel and a faint mottle, tileable (noise filtered in frequency space)"""
    rng = np.random.default_rng(20261129)
    fy, fx = np.meshgrid(np.fft.fftfreq(n), np.fft.fftfreq(n), indexing='ij')
    f = np.hypot(fx, fy) * n
    def band(lo, hi):
        s = np.fft.fft2(rng.standard_normal((n, n)))
        s *= np.exp(-((np.log(np.maximum(f, 1e-6)) - math.log(math.sqrt(lo * hi))) ** 2) / (2 * (math.log(hi / lo) / 2.5) ** 2))
        x = np.real(np.fft.ifft2(s))
        return x / x.std()
    t = 0.9 * band(48, 160) + 0.12 * band(6, 14) + 0.4 * band(160, 256)      # (hardly any coarse mottle: it would show the tile's repeat)
    t = t / t.std()
    rgb = np.array(PLATE, np.float64)[None, None, :] / 255.0
    v = lin(rgb) * (1.0 + 0.034 * t[..., None])
    out = np.dstack([srgb(np.clip(v, 0, 1)), np.ones((n, n))])
    # (the average is the contract's grey exactly)
    out[..., :3] += (rgb[0, 0] - out[..., :3].mean(axis=(0, 1)))
    return out


def seg_glyph(colour, glyph, ppm):
    """one seven-segment cell (6 x 10 mm): the lit segments with their glow; `ghost`: all seven, unlit"""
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
    m = Image.new('L', (w * SS, h * SS), 0)
    d = ImageDraw.Draw(m)
    for s in segs: d.polygon(shapes[s], fill=255)
    if glyph == 'dp':
        cx, cy = P(5.15, 8.5)
        d.ellipse([cx - 0.36 * k, cy - 0.36 * k, cx + 0.36 * k, cy + 0.36 * k], fill=255)
    mask = np.asarray(m.resize((w, h), Image.LANCZOS), np.float64) / 255.0
    col = np.array(SEG[colour], np.float64) / 255.0
    out = np.zeros((h, w, 4))
    if glyph == 'ghost':
        out[..., :3] = col * 0.30 + 0.05
        out[..., 3] = mask * 0.16
        return out
    # the segment: a hot core (towards white) in the colour, a soft glow about it, all inside the cell
    core = np.clip(blur(mask, 0.10 * ppm) * 1.6 - 0.6, 0, 1)
    halo = np.clip(blur(mask, 0.50 * ppm) * 0.85, 0, 1) * 0.42
    al = np.clip(mask + (1 - mask) * halo, 0, 1)
    hot = col + (1 - col) * 0.55 * core[..., None]
    out[..., :3] = np.where(mask[..., None] > 0.02, hot, col)
    out[..., 3] = al
    edge = np.minimum.reduce(np.meshgrid(np.minimum(np.arange(w) + 0.5, w - np.arange(w) - 0.5), np.minimum(np.arange(h) + 0.5, h - np.arange(h) - 0.5)))
    out[..., 3] *= np.clip(edge / (0.25 * ppm), 0, 1)
    return out


def adi_shade(n):
    """the ball's shading over the ADI's hole: a sphere under the panel's key light. Darker towards the rim
    (black, by alpha), a soft highlight on the upper left (white, by alpha)"""
    R = 0.84 * n / 2
    yy, xx = np.mgrid[0:n, 0:n]
    x, y = (xx + 0.5 - n / 2) / R, -(yy + 0.5 - n / 2) / R
    r2 = x * x + y * y
    z = np.sqrt(np.clip(1 - r2, 0, 1))
    L = np.array([math.cos(math.radians(40)) * math.cos(math.radians(135)), math.cos(math.radians(40)) * math.sin(math.radians(135)), math.sin(math.radians(40))])
    ndl = np.clip(x * L[0] + y * L[1] + z * L[2], 0, 1)
    # the ball sits behind the case's opening: the rim falls away from the light and under the bezel
    dark = np.clip(0.62 * (1 - z) ** 1.25 + 0.30 * np.clip(0.55 - ndl, 0, 1), 0, 0.72)
    Hh = (L + np.array([0, 0, 1.0])); Hh /= np.linalg.norm(Hh)
    spec = np.clip(x * Hh[0] + y * Hh[1] + z * Hh[2], 0, 1) ** 38 * 0.22
    out = np.zeros((n, n, 4))
    hi = spec > dark
    out[..., :3] = np.where(hi[..., None], 1.0, 0.0)
    out[..., 3] = np.where(hi, spec - dark * 0.0, dark)
    out[..., 3] = np.where(hi, np.clip(spec - dark, 0, 1) + 0.0, np.clip(dark - spec, 0, 1))
    out[..., 3] *= np.clip((1.012 - np.sqrt(r2)) / 0.012, 0, 1)
    return out


# ----------------------------------------------------------------------
# finishing a sprite

def finish(a, name, spec, cache):
    ppm = a.ppm
    w, h = int(round(spec['mm'][0] * ppm)), int(round(spec['mm'][1] * ppm))
    if name == 'plate_grey': return plate_grey(w)
    if name.startswith('seg_'):
        _, c, g = name.split('_')
        return seg_glyph(c, g, ppm)
    if name == 'adi_shade': return adi_shade(w)
    if name.endswith('_shadow'):
        src = finish(a, name[:-7], sprites()[name[:-7]], cache)
        out = np.zeros_like(src)
        out[..., 3] = np.clip(blur(src[..., 3], 0.3 * ppm), 0, 1) * 0.5
        return circle(out)
    img = load(a, name)
    assert img.shape[:2] == (h, w), (name, img.shape)
    if name in GLASS:
        # what the pane mirrors, as a faint white overlay (at most 0.25), inside the pane's outline
        lum = img[..., :3].max(axis=2)
        yy, xx = np.mgrid[0:h, 0:w]
        x, y = (xx + 0.5 - w / 2) / ppm, (yy + 0.5 - h / 2) / ppm
        g = GLASS[name]
        if g[0] == 'disc': inside = np.clip((g[1] - 0.2 - np.hypot(x, y)) * ppm, 0, 1)
        else: inside = np.clip((g[1] / 2 - np.abs(x)) * ppm, 0, 1) * np.clip((g[2] / 2 - np.abs(y)) * ppm, 0, 1)
        out = np.ones((h, w, 4))
        soft = (0.07 * g[1] if g[0] == 'disc' else 0.12 * min(g[1], g[2])) * ppm
        out[..., 3] = np.clip(blur(lin(lum), soft) * 0.30, 0, 0.13) * inside       # (the soft box's edges softened; faint: the scale and digits under it must read)
        return out
    if name == 'plate_edge':
        # the slab's border band only: its chamfer catching the light; the flat is the tiled paint's, so the
        # render is brought to the plate's grey there and fades out towards the middle
        flat = img[h // 2 - 4:h // 2 + 4, w // 2 - 4:w // 2 + 4, :3].mean(axis=(0, 1))
        img[..., :3] = np.clip(img[..., :3] * (np.array(PLATE) / 255.0 / flat), 0, 1)
        yy, xx = np.mgrid[0:h, 0:w]
        d = np.minimum.reduce([xx + 0.5, yy + 0.5, w - xx - 0.5, h - yy - 0.5]) / ppm
        img[..., 3] *= np.clip((3.2 - d) / 1.6, 0, 1)
        # (the plate ends at the cell: a narrow dark line where it meets what is behind it)
        return uniform9(img, int(round(spec['slice'] * ppm)))
    if name in ('dial_needle', 'knob_cap', 'adi_bank_pointer'): return circle(img)
    sk = SHADOW.get(shadow_key(name))
    if sk: img = with_shadow(img, ppm, *sk)
    if name.endswith('_on') or name.endswith('_lit'): img = glow(img, ppm)
    if spec['slice']: img = uniform9(img, int(round(spec['slice'] * ppm)))
    return img


def dilate(img):
    """transparent texels take the nearest visible texel's colour (no dark fringes in the mips)"""
    vis = img[..., 3] > 1.0 / 255
    if vis.all() or not vis.any(): return img
    idx = ndimage.distance_transform_edt(~vis, return_distances=False, return_indices=True)
    out = img.copy()
    out[..., :3] = img[..., :3][idx[0], idx[1]]
    return out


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
            # (split what is left: the wider remainder keeps its full extent)
            if fw - W >= fh - H:
                if fw - W > 0: free.append((fx + W, fy, fw - W, fh))
                if fh - H > 0: free.append((fx, fy + H, W, fh - H))
            else:
                if fh - H > 0: free.append((fx, fy + H, fw, fh - H))
                if fw - W > 0: free.append((fx + W, fy, fw - W, H))
            break
    return place, len(pages)


def pack(a):
    import ddsenc
    spec = sprites()
    cache = {}
    ims = {}
    for n in sorted(spec):
        img = finish(a, n, spec[n], cache)
        img = np.clip(img, 0, 1)
        if not spec[n]['tile']: img = dilate(img)
        ims[n] = (img * 255.0 + 0.5).astype(np.uint8)
    place, npages = pack_rects({n: (im.shape[1], im.shape[0]) for n, im in ims.items()})
    pages = [np.zeros((PAGE, PAGE, 4), np.uint8) for _ in range(npages)]
    for n, (pg, x, y) in place.items():
        im = ims[n]
        h, w = im.shape[:2]
        pages[pg][y:y + h, x:x + w] = im
        # (the gutter's colour: the sprite's edge texels drawn out, alpha 0 - a tile's edge wraps instead)
        g = GUTTER // 2
        pad = np.pad(im, ((g, g), (g, g), (0, 0)), mode='wrap' if spec[n]['tile'] else 'edge')
        if not spec[n]['tile']: pad[..., 3] = 0
        pad[g:g + h, g:g + w] = im
        if spec[n]['tile']:
            pad2 = pad.copy()
            pages[pg][y - g:y + h + g, x - g:x + w + g] = pad2
        else:
            pages[pg][y - g:y + h + g, x - g:x + w + g] = pad
    os.makedirs(a.out, exist_ok=True)
    pdir = os.path.join(a.work, 'pages')
    os.makedirs(pdir, exist_ok=True)
    for old in os.listdir(a.out):
        if old.startswith('page') and old.endswith(('.png', '.dds')): os.remove(os.path.join(a.out, old))
    names = []
    for i, pg in enumerate(pages):
        png = os.path.join(pdir, 'page%d.png' % i)
        Image.fromarray(pg, 'RGBA').save(png, compress_level=6)
        ddsenc.convert(png, os.path.join(a.out, 'page%d.dds' % i), 'color')
        names.append('page%d.dds' % i)
    atlas = {'pxPerMm': a.ppm, 'pages': names, 'sprites': {}}
    for n in sorted(spec):
        pg, x, y = place[n]
        h, w = ims[n].shape[:2]
        e = {'page': pg, 'rect': [x, y, w, h]}
        if spec[n]['rotates']: e['pivot'] = [w / 2, h / 2]
        if spec[n]['slice']:
            m = int(round(spec[n]['slice'] * a.ppm))
            e['slice'] = [m, m, m, m]
        if spec[n]['content']: e['content'] = [int(round(v * a.ppm)) for v in spec[n]['content']]
        atlas['sprites'][n] = e
    with open(os.path.join(a.out, 'atlas.json'), 'w') as f:
        json.dump(atlas, f, indent=1, sort_keys=True)
        f.write('\n')
    check(spec, ims)
    print('%d sprites on %d pages -> %s' % (len(spec), npages, a.out))


def check(spec, ims):
    """what check_atlas.py cannot see in DDS pages: nothing of a rotating sprite outside its inscribed circle,
    glass overlays at most 0.25, baked shadows at most 0.55 where nothing else is"""
    for n, im in ims.items():
        h, w = im.shape[:2]
        if spec[n]['rotates']:
            yy, xx = np.mgrid[0:h, 0:w]
            out = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2) > min(w, h) / 2
            if (im[..., 3][out] > 8).any(): raise SystemExit('%s: alpha outside the inscribed circle' % n)
        if n in GLASS and im[..., 3].max() > 64: raise SystemExit('%s: a glass overlay above 0.25' % n)


def build(a):
    os.makedirs(a.work, exist_ok=True)
    render(a, a.names)
    pack(a)


def verify(a):
    roots = []
    for k in (1, 2):
        root = tempfile.mkdtemp(prefix='panelart_verify%d_' % k, dir=a.work)
        b = argparse.Namespace(**vars(a)); b.out = os.path.join(root, 'out'); b.work = os.path.join(root, 'work'); b.names = []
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


def sheet(a):
    """every finished sprite on the plate's grey (the atlas's pages composited), for a look"""
    spec = sprites()
    cache = {}
    tiles = []
    for n in sorted(spec):
        try: img = np.clip(finish(a, n, spec[n], cache), 0, 1)
        except FileNotFoundError: continue
        if os.environ.get('SHEET_ONLY') and not any(n.startswith(k) for k in os.environ['SHEET_ONLY'].split(',')): continue
        bg = np.array(PLATE) / 255.0 if not n.startswith('seg_') and 'glass' not in n else np.array([0.02, 0.02, 0.02])
        c = img[..., :3] * img[..., 3:] + bg * (1 - img[..., 3:])
        tiles.append((n, Image.fromarray((c * 255 + 0.5).astype(np.uint8), 'RGB')))
    W = 2600
    x = y = rh = 0
    places = []
    for n, im in sorted(tiles, key=lambda t: (-t[1].size[1], t[0])):
        if x + im.size[0] + 8 > W: x = 0; y += rh + 22; rh = 0
        places.append((n, im, x, y)); x += im.size[0] + 8; rh = max(rh, im.size[1])
    out = Image.new('RGB', (W, y + rh + 22), (40, 42, 45))
    d = ImageDraw.Draw(out)
    for n, im, px, py in places:
        out.paste(im, (px, py))
        d.text((px + 2, py + im.size[1] + 2), n, fill=(200, 200, 190))
    out.save(a.names[0] if a.names else os.path.join(a.work, 'sheet.png'))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('command', choices=['build', 'pack', 'verify', 'sheet'])
    ap.add_argument('names', nargs='*')
    ap.add_argument('--out', default=os.path.join(ROOT, 'Textures', 'Panels', 'Classic'))
    ap.add_argument('--work', default=os.path.join(ROOT, 'out', 'panelart-work'))
    ap.add_argument('--ppm', type=float, default=8.0)
    ap.add_argument('--threads', type=int, default=int(os.environ.get('PANELART_THREADS', '8')))
    ap.add_argument('--blender', default='/snap/bin/blender')
    ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()
    os.makedirs(a.work, exist_ok=True)
    {'build': build, 'pack': pack, 'verify': verify, 'sheet': sheet}[a.command](a)


if __name__ == '__main__':
    main()
