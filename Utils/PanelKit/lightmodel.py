# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""[relight] The classic panels' live lighting (ART-SPEC-v2.md, section 5): the reference of the
Vulkan client's 2D lit-sprite shader (OVP/VulkanClient/Shaders/draw2d_lit.frag), line for line.
Art previews and the tests use this, so that what a builder sees is what the client draws:
change the two together.

    from lightmodel import Light, shade
    rgba = shade(base_srgb_rgba, norm_rgba, rghn_rgba, Light(sun=(-0.5, 0.6, 0.62)))

Inputs are float arrays (H, W, 4) in 0..1 as the files store them:
  base  the colour page (sRGB colour, alpha the coverage and the baked contact shadow)
  norm  _norm: x = +u (right), y = +v (DOWN the image: the parts kit's convention, a Blender bake
        flipped by ddsenc --flip-y), z to the viewer; only R and G are read (BC5)
  rghn  _rghn: R ambient occlusion, G smoothness, B metalness, A emission mask (linear)
The result is linear RGB and alpha (what the client blends into the sRGB panel surface).
The panel frame: x right, y up, z towards the viewer, who looks straight on.

    python3 -I Utils/PanelKit/lightmodel.py     (a self-test: the model's fixed points)
"""

import math
from dataclasses import dataclass, field

import numpy as np

FLOOD_DIR = np.array([0.0, 0.6, 0.8])
# the cockpit's window as metal and glass mirror it (the reflection only): up and over the pilot's
# head, lit by the sun (with visibility) x WINDOW_W x max(0, R.w)^WINDOW_K
WINDOW_DIR = np.array([0.0, 0.848, 0.530])
WINDOW_W, WINDOW_K = 1.5, 8.0


@dataclass
class Light:
    """The core's inputs (Src/Orbiter/GenericPanel.cpp, CockpitLight): directions in the panel frame"""
    sun: tuple = (0.0, 0.0, 1.0)       # unit direction to the sun
    sunE: float = 1.0                  # its irradiance: 1 = full sunlight at 1 AU, 0 hidden
    sky: tuple = (0.0, 0.0, 0.0)       # the sky's light from above (daylight in the air)
    ground: tuple = (0.0, 0.0, 0.0)    # the ground's light from below
    up: tuple = (0.0, 1.0, 0.0)        # the local vertical
    flood: tuple = (0.0, 0.0, 0.0)     # the panel's flood (on: (0.60, 0.552, 0.468))
    cabin: float = 0.05                # all round: 0.05, + 0.10 flood on, + 0.10 x sunE (bounced)
    emissive: float = 1.0              # 1: the emission masks glow (lit lamps, buttons, readouts)


def cockpit_cabin(sunE, flood):
    """the core's cabin light: a minimum, the flood's share, the sunlit cabin's bounce"""
    return (0.15 if flood else 0.05) + 0.10 * min(sunE, 2.0)


def srgb_to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def _dot(a, b):
    return (a * b).sum(axis=-1)


def _direct(n, L, E, diffuse, f0, rough, ao):
    """one light (irradiance E, an RGB triple, from the unit direction L): diffuse, specular"""
    L = np.asarray(L, float)
    L = L / max(np.linalg.norm(L), 1e-9)
    E = np.asarray(E, float)
    zero = np.zeros(n.shape[:-1] + (3,))
    if E.max() <= 0:
        return zero, zero
    nl = _dot(n, L)
    V = np.array([0.0, 0.0, 1.0])
    H = (L + V) / max(np.linalg.norm(L + V), 1e-9)
    nh = np.maximum(_dot(n, H), 0)
    nv = np.maximum(n[..., 2], 1e-3)
    vh = max(float(V @ H), 0.0)
    a = np.maximum(rough * rough, 0.02)
    a2 = a * a
    dd = nh * nh * (a2 - 1) + 1
    D = a2 / (math.pi * dd * dd)
    k = a * 0.5
    Vis = 0.25 / np.maximum((nl * (1 - k) + k) * (nv * (1 - k) + k), 1e-4)
    F = f0 + (1 - f0) * (1 - vh) ** 5
    on = (nl > 0)[..., None]
    d = np.where(on, E * diffuse * (nl * np.sqrt(ao))[..., None], 0)
    s = np.where(on, E * F * (D * Vis * nl)[..., None], 0)
    return d, s


def shade(base, norm, rghn, l, rot=0.0):
    """the lit sprite: linear RGB and alpha (H, W, 4). rot: the sprite's turn on the panel
    (radians, clockwise on the screen), as the client draws turned sprites"""
    base = np.asarray(base, float)
    t_rgb = srgb_to_linear(base[..., :3])
    t_a = base[..., 3]
    nxy = np.asarray(norm, float)[..., :2] * 2 - 1
    nxy = np.stack([nxy[..., 0], -nxy[..., 1]], axis=-1)   # (stored y down the image)
    c, sn = math.cos(rot), math.sin(rot)
    rxy = np.stack([nxy[..., 0] * c + nxy[..., 1] * sn, -nxy[..., 0] * sn + nxy[..., 1] * c], axis=-1)
    nz = np.sqrt(np.maximum(0, 1 - _dot(nxy, nxy)))
    n = np.concatenate([rxy, nz[..., None]], axis=-1)
    n = n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
    m = np.asarray(rghn, float)
    ao, rough, metal = m[..., 0], np.clip(1 - m[..., 1], 0.04, 1), m[..., 2]
    # clear glass (smooth, not metal, nearly transparent): no diffuse, only its Fresnel reflection
    ga = np.clip((base[..., 3] - 0.15) / 0.10, 0, 1)
    glass = (m[..., 1] >= 0.9) * (metal <= 0.5) * (1 - ga * ga * (3 - 2 * ga))
    diffuse = t_rgb * ((1 - metal) * (1 - glass))[..., None]
    f0 = 0.04 + (t_rgb - 0.04) * metal[..., None]
    d1, s1 = _direct(n, l.sun, (l.sunE,) * 3, diffuse, f0, rough, ao)
    d2, s2 = _direct(n, FLOOD_DIR, l.flood, diffuse, f0, rough, ao)
    d, s = d1 + d2, s1 + s2
    up = np.asarray(l.up, float)
    up = up / max(np.linalg.norm(up), 1e-9)
    sky, ground = np.asarray(l.sky, float), np.asarray(l.ground, float)
    R = 2 * n[..., 2:3] * n - np.array([0.0, 0.0, 1.0])
    nu, ru = _dot(n, up)[..., None], _dot(R, up)[..., None]
    ambD = sky * (0.5 + 0.5 * nu) + ground * (0.5 - 0.5 * nu) + l.cabin
    ambS = sky * (0.5 + 0.5 * ru) + ground * (0.5 - 0.5 * ru) + l.cabin \
        + l.sunE * WINDOW_W * np.maximum(_dot(R, WINDOW_DIR), 0)[..., None] ** WINDOW_K
    d = d + ao[..., None] * diffuse * ambD
    nv = np.maximum(n[..., 2], 0)[..., None]   # (Fresnel of the surround: F0 face-on, stronger at grazing)
    fa = f0 + (np.maximum((1 - rough)[..., None], f0) - f0) * (1 - nv) ** 5
    s = s + ao[..., None] * fa * ambS * (0.5 + 0.5 * (1 - rough))[..., None]
    e = t_rgb * (m[..., 3] * l.emissive * (1 - glass))[..., None]
    a = t_a
    cov = np.clip((t_a - 0.01) / 0.01, 0, 1)
    cov = cov * cov * (3 - 2 * cov)                           # (smoothstep (0.01, 0.02, alpha))
    s = s * cov[..., None]
    sl = np.minimum(1, s.max(axis=-1))
    A = np.maximum(a, sl)
    col = np.where(A[..., None] > 0, ((d + e) * a[..., None] + s) / np.maximum(A, 1e-9)[..., None], 0)
    col = np.where(col > 0.8, 0.8 + 0.2 * (1 - np.exp(-(col - 0.8) / 0.2)), col)   # (the soft clip)
    return np.concatenate([col, A[..., None]], axis=-1)


def _selftest():
    one = lambda *v: np.array(v, float).reshape(1, 1, -1)
    flat = one(0.5, 0.5, 1.0, 1.0)
    # white, matte, under the sun at normal incidence, no surround: 1.0 (soft-clipped)
    l = Light(sun=(0, 0, 1), sunE=1.0, cabin=0.0)
    r = shade(one(1, 1, 1, 1), flat, one(1, 0, 0, 0), l)
    assert abs(r[0, 0, 0] - (0.8 + 0.2 * (1 - math.exp(-((1 + 0.04 * 0) - 0.8) / 0.2)))) < 0.05, r
    # the cabin light: 0.05, + 0.10 with the flood, + 0.10 x the sun (the user's choice, 2026-11-29)
    assert abs(cockpit_cabin(1.0, False) - 0.15) < 1e-9 and abs(cockpit_cabin(1.0, True) - 0.25) < 1e-9 and abs(cockpit_cabin(0.0, False) - 0.05) < 1e-9
    # bare metal out of the sun is not black: it mirrors the cabin
    l = Light(sun=(0, 0, -1), sunE=1.0, cabin=cockpit_cabin(1.0, False))
    r = shade(one(0.8, 0.8, 0.8, 1), flat, one(1, 0.6, 1, 0), l)
    assert r[0, 0, 0] > 0.05, r  # (0.072 linear, sRGB 0.30: grey metal, not black)
    # an empty texel takes no light
    r = shade(one(0, 0, 0, 0), flat, one(1, 0.95, 0, 0), Light())
    assert r[0, 0, 3] == 0, r
    # the stored normal's y is down the image: a facet facing up (stored g < 0.5) is lit by a sun above
    up_facet = one(0.5, 0.2, 1.0, 1.0)
    above = shade(one(0.5, 0.5, 0.5, 1), up_facet, one(1, 0, 0, 0), Light(sun=(0, 0.8, 0.6), cabin=0))
    below = shade(one(0.5, 0.5, 0.5, 1), up_facet, one(1, 0, 0, 0), Light(sun=(0, -0.8, 0.6), cabin=0))
    assert above[0, 0, 0] > below[0, 0, 0], (above, below)
    # clear glass adds no flat veil: over nothing it reflects about F0 x the surround, face-on
    l = Light(sun=(0, 0, -1), sunE=1.0, cabin=0.25)
    r = shade(one(0.8, 0.8, 0.9, 0.04), flat, one(1, 0.95, 0, 0), l)
    assert r[0, 0, 0] * r[0, 0, 3] < 0.012, r
    # and more at a grazing angle (a steep normal)
    edge = shade(one(0.8, 0.8, 0.9, 0.04), one(0.95, 0.5, 0.5, 1), one(1, 0.95, 0, 0), l)
    assert edge[0, 0, 0] * edge[0, 0, 3] > 2 * r[0, 0, 0] * r[0, 0, 3], (edge, r)
    # the window: face-on glass barely sees it; a metal facet mirroring it reads bright
    g_on = shade(one(0.8, 0.8, 0.9, 0.04), flat, one(1, 0.95, 0, 0), Light(sun=(0, 0, -1), sunE=1.0, cabin=0.15))
    g_off = shade(one(0.8, 0.8, 0.9, 0.04), flat, one(1, 0.95, 0, 0), Light(sun=(0, 0, -1), sunE=0.0, cabin=0.15))
    assert abs(g_on[0, 0, 0] * g_on[0, 0, 3] - g_off[0, 0, 0] * g_off[0, 0, 3]) < 0.0005, (g_on, g_off)
    h = (WINDOW_DIR + np.array([0, 0, 1.0])) / np.linalg.norm(WINDOW_DIR + np.array([0, 0, 1.0]))  # (its mirror at the window)
    facet = one(0.5, 0.5 - 0.5 * h[1], 1.0, 1.0)       # (stored y down the image)
    m_win = shade(one(0.8, 0.8, 0.8, 1), facet, one(1, 0.6, 1, 0), Light(sun=(0, 0, -1), sunE=1.0, cabin=0.15))
    m_flat = shade(one(0.8, 0.8, 0.8, 1), flat, one(1, 0.6, 1, 0), Light(sun=(0, 0, -1), sunE=1.0, cabin=0.15))
    assert m_win[0, 0, 0] > 0.5 and m_win[0, 0, 0] > 4 * m_flat[0, 0, 0], (m_win, m_flat)
    print("lightmodel: ok")


if __name__ == "__main__":
    _selftest()
