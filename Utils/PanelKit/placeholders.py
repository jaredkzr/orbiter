# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""Placeholder sprites for the classic panel style: simple shaded stand-ins for
every sprite of the art contract (out/vessel-format/impl9-panels/ART-SPEC.md),
packed into atlas pages with the index the runtime reads. The real art (Blender
builders) replaces the pages and the index under the same names.

    python3 -I Utils/PanelKit/placeholders.py [--ppm 4] [--out Textures/Panels/Classic]

Same inputs, same bytes (no randomness without a seed; PNG written without dates).
"""

import argparse
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sprites import sprites, COLOURS, LAMP_COLOURS, BUTTON_STYLES, emissive  # noqa: E402

GLASS = (200, 214, 222, 10)  # [relight] a glass pane: a faint tint (alpha 0.02 to 0.15)

# [relight] the placeholders' wear variants (to try the mechanism): the screws' slots turned, the flange's
PLACEHOLDER_VARIANTS = {"plate_screw": 4, "dial_flange": 3}

PAGE = 2048
GUTTER = 16
SS = 2  # supersampling

LIGHT = {"green": (96, 236, 120), "amber": (255, 176, 46), "white": (244, 242, 228), "red": (255, 66, 52), "blue": (96, 170, 255)}
CAP = {"grey": (118, 122, 127), "red": (168, 38, 34), "green": (38, 134, 70), "amber": (198, 136, 30), "blue": (40, 88, 168)}
GLOW = {"grey": (255, 236, 196), "red": (255, 92, 76), "green": (120, 255, 150), "amber": (255, 196, 70), "blue": (130, 190, 255)}


class Canvas:
    """An RGBA canvas in mm (drawn at ppm * SS, then reduced)."""

    def __init__(self, wmm, hmm, ppm):
        self.k = ppm * SS
        self.w, self.h = int(round(wmm * ppm)), int(round(hmm * ppm))
        self.im = Image.new("RGBA", (self.w * SS, self.h * SS), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)

    def p(self, x, y):
        return (x * self.k, y * self.k)

    def layer(self):
        return Image.new("RGBA", self.im.size, (0, 0, 0, 0))

    def put(self, lay):
        self.im = Image.alpha_composite(self.im, lay)
        self.d = ImageDraw.Draw(self.im)

    def shadow(self, draw_fn, alpha=0.5, dx=0.8, dy=1.2, blur=1.2):
        """a soft shadow of a shape (draw_fn(draw) draws it in white)"""
        m = Image.new("L", self.im.size, 0)
        draw_fn(ImageDraw.Draw(m))
        m = m.filter(ImageFilter.GaussianBlur(blur * self.k))
        sh = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        a = np.array(m, dtype=np.float32) * alpha
        arr = np.zeros((self.im.size[1], self.im.size[0], 4), dtype=np.uint8)
        arr[..., 3] = a.astype(np.uint8)
        sh = Image.fromarray(arr, "RGBA")
        off = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        off.paste(sh, (int(dx * self.k), int(dy * self.k)))
        self.put(off)

    def disc(self, cx, cy, r, fill, d=None):
        (d or self.d).ellipse([self.p(cx - r, cy - r), self.p(cx + r, cy + r)], fill=fill)

    def rrect(self, x, y, w, h, r, fill, d=None, outline=None, width=0):
        (d or self.d).rounded_rectangle([self.p(x, y), self.p(x + w, y + h)], radius=r * self.k, fill=fill,
                                        outline=outline, width=int(width * self.k))

    def poly(self, pts, fill, d=None):
        (d or self.d).polygon([self.p(x, y) for x, y in pts], fill=fill)

    def radial(self, cx, cy, r, inner, outer, hole=0.0):
        """a radial gradient disc (inner colour at the centre, outer at r); transparent inside hole"""
        H, W = self.im.size[1], self.im.size[0]
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        rr = np.hypot(xx / self.k - cx, yy / self.k - cy)
        t = np.clip(rr / r, 0, 1)[..., None]
        col = np.array(inner, np.float32) * (1 - t) + np.array(outer, np.float32) * t
        a = ((rr <= r) & (rr >= hole)).astype(np.float32)
        if len(inner) == 3:
            col = np.concatenate([col, np.full(col.shape[:2] + (1,), 255, np.float32)], axis=2)
        col[..., 3] *= a
        self.put(Image.fromarray(col.clip(0, 255).astype(np.uint8), "RGBA"))

    def vgrad(self, x, y, w, h, r, top, bot):
        """a rounded rectangle filled with a vertical gradient"""
        m = Image.new("L", self.im.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([self.p(x, y), self.p(x + w, y + h)], radius=r * self.k, fill=255)
        H, W = self.im.size[1], self.im.size[0]
        yy = np.mgrid[0:H, 0:W][0].astype(np.float32) / self.k
        t = np.clip((yy - y) / max(h, 1e-6), 0, 1)[..., None]
        col = np.array(top, np.float32) * (1 - t) + np.array(bot, np.float32) * t
        arr = np.concatenate([col, (np.array(m, np.float32) / 255 * 255)[..., None]], axis=2)
        self.put(Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA"))

    def image(self):
        im = self.im.resize((self.w, self.h), Image.LANCZOS)
        return im


def metal(c, wmm, hmm):
    return c


def draw(name, spec, ppm):
    wmm, hmm = spec["mm"]
    c = Canvas(wmm, hmm, ppm)
    cx, cy = wmm / 2, hmm / 2
    if name == "plate_grey":
        rng = np.random.default_rng(7)
        n = rng.normal(0, 2.2, (c.h, c.w, 1))
        base = np.array([86, 91, 96], np.float32) + n
        arr = np.concatenate([base, np.full((c.h, c.w, 1), 255.0)], axis=2)
        return Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")
    if name == "plate_edge":
        for i in range(8):
            t = i / 8
            c.rrect(0.5 * i * 0.5, 0.5 * i * 0.5, wmm - i * 0.5, hmm - i * 0.5, 2, None, outline=(20, 22, 24, int(200 * (1 - t))), width=0.5)
    elif name == "plate_screw":
        c.shadow(lambda d: c.disc(cx, cy, 3.2, 255, d), 0.5, 0.4, 0.6, 0.6)
        c.radial(cx - 0.8, cy - 0.8, 3.4, (190, 192, 196), (110, 113, 117))
        c.poly([(cx - 2.6, cy - 0.4), (cx + 2.6, cy - 0.4), (cx + 2.6, cy + 0.4), (cx - 2.6, cy + 0.4)], (60, 62, 65, 255))
    elif name == "dial_flange":
        c.shadow(lambda d: c.rrect(1.5, 1.5, wmm - 3, hmm - 3, 4, 255, d), 0.4, 0, 0, 1.0)
        c.rrect(1.5, 1.5, wmm - 3, hmm - 3, 4, (40, 41, 44, 255))
        for sx in (7.9, wmm - 7.9):
            for sy in (7.9, hmm - 7.9):
                c.disc(sx, sy, 2.6, (150, 152, 156, 255))
                c.poly([(sx - 2.0, sy - 0.35), (sx + 2.0, sy - 0.35), (sx + 2.0, sy + 0.35), (sx - 2.0, sy + 0.35)], (60, 62, 65, 255))
    elif name == "dial_bezel":
        c.shadow(lambda d: c.disc(cx, cy, 31, 255, d), 0.45, 0.8, 1.2, 1.0)
        c.radial(cx, cy, 32, (52, 53, 56), (24, 25, 27), hole=28.96)
        c.d.ellipse([c.p(cx - 29.6, cy - 29.6), c.p(cx + 29.6, cy + 29.6)], outline=(150, 152, 156, 255), width=int(0.6 * c.k))
    elif name == "dial_face":
        c.radial(cx, cy, 28.96, (24, 24, 26), (12, 12, 13))
    elif name in ("dial_needle", "dial_needle_shadow"):
        R = 32
        pts = [(cx, cy - 0.84 * R), (cx + 0.9, cy - 0.1 * R), (cx + 1.2, cy + 0.16 * R), (cx - 1.2, cy + 0.16 * R), (cx - 0.9, cy - 0.1 * R)]
        if name.endswith("shadow"):
            c.shadow(lambda d: c.poly(pts, 255, d), 0.5, 0, 0, 0.6)
        else:
            c.poly(pts, (240, 240, 232, 255))
            c.poly([(cx, cy - 0.84 * R), (cx + 0.35, cy - 0.3 * R), (cx - 0.35, cy - 0.3 * R)], (255, 255, 250, 255))
    elif name == "dial_hub":
        c.radial(cx - 1, cy - 1, 7.2, (130, 132, 136), (40, 41, 44))
    elif name == "dial_glass":  # [relight] a faint pane: its shine comes from the light (ART-SPEC v2)
        c.disc(cx, cy, 29, GLASS)
    elif name in ("tape_bezel", "bar_slot", "lever_slot"):
        b = spec["slice"]
        c.shadow(lambda d: c.rrect(0.3, 0.3, wmm - 0.6, hmm - 0.6, b, 255, d), 0.4, 0.5, 0.8, 0.6)
        c.vgrad(0, 0, wmm, hmm, b * 0.8, (46, 48, 51), (22, 23, 25))
        lay = c.layer()
        dd = ImageDraw.Draw(lay)
        inset = b * (0.55 if name == "lever_slot" else 0.85)
        if name == "lever_slot":
            c.rrect(cx - 1.2, b * 0.8, 2.4, hmm - b * 1.6, 1.2, (6, 6, 6, 255), d=dd)
        else:
            dd.rectangle([c.p(inset, inset), c.p(wmm - inset, hmm - inset)], fill=(0, 0, 0, 0))
        c.put(lay)
        if name != "lever_slot":  # (the window: transparent)
            arr = np.array(c.im)
            x0, y0, x1, y1 = [int(v * c.k) for v in (inset, inset, wmm - inset, hmm - inset)]
            arr[y0:y1, x0:x1, 3] = 0
            c.im = Image.fromarray(arr, "RGBA")
            c.d = ImageDraw.Draw(c.im)
            c.d.rectangle([c.p(inset - 0.3, inset - 0.3), c.p(wmm - inset + 0.3, hmm - inset + 0.3)], outline=(120, 122, 126, 255), width=max(1, int(0.3 * c.k)))
    elif name in ("tape_glass", "bar_glass", "readout_glass"):
        b = spec["slice"]
        c.rrect(b * 0.6, b * 0.6, wmm - 1.2 * b, hmm - 1.2 * b, b * 0.4, GLASS)
    elif name == "tape_pointer":
        c.shadow(lambda d: c.poly([(0, 0.3), (wmm, hmm / 2), (0, hmm - 0.3)], 255, d), 0.45, 0.3, 0.5, 0.4)
        c.poly([(0, 0.3), (wmm, hmm / 2), (0, hmm - 0.3)], (255, 210, 50, 255))
    elif name == "readout_window":
        c.vgrad(0, 0, wmm, hmm, 1.2, (44, 46, 49), (24, 25, 27))
        x, y, w, h = spec["content"]
        c.rrect(x, y, w, h, 0.6, (7, 8, 7, 255))
    elif name.startswith("seg_"):
        _, col, g = name.split("_")
        lc = LIGHT[col]
        segs = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc",
                "8": "abcdefg", "9": "abcfgd", "minus": "g", "ghost": "", "dp": ""}
        t, gp = 1.0, 0.15
        x0, x1, y0, y1, ym = 1.2, wmm - 1.2, 1.0, hmm - 1.0, hmm / 2
        sl = 0.10  # (slant: x shifts with height)

        def S(x, y):
            return (x + (ym - y) * sl, y)
        shapes = {
            "a": [S(x0 + t * 0.6 + gp, y0), S(x1 - t * 0.6 - gp, y0), S(x1 - t - gp, y0 + t), S(x0 + t + gp, y0 + t)],
            "d": [S(x0 + t + gp, y1 - t), S(x1 - t - gp, y1 - t), S(x1 - t * 0.6 - gp, y1), S(x0 + t * 0.6 + gp, y1)],
            "g": [S(x0 + t * 0.6 + gp, ym), S(x0 + t + gp, ym - t / 2), S(x1 - t - gp, ym - t / 2), S(x1 - t * 0.6 - gp, ym), S(x1 - t - gp, ym + t / 2), S(x0 + t + gp, ym + t / 2)],
            "f": [S(x0, y0 + t * 0.6 + gp), S(x0 + t, y0 + t + gp), S(x0 + t, ym - t / 2 - gp), S(x0, ym - gp)],
            "e": [S(x0, ym + gp), S(x0 + t, ym + t / 2 + gp), S(x0 + t, y1 - t - gp), S(x0, y1 - t * 0.6 - gp)],
            "b": [S(x1 - t, y0 + t + gp), S(x1, y0 + t * 0.6 + gp), S(x1, ym - gp), S(x1 - t, ym - t / 2 - gp)],
            "c": [S(x1 - t, ym + t / 2 + gp), S(x1, ym + gp), S(x1, y1 - t * 0.6 - gp), S(x1 - t, y1 - t - gp)],
        }
        if g == "ghost":
            for k in "abcdefg":
                c.poly(shapes[k], lc + (20,))
        elif g == "dp":
            c.shadow(lambda d: c.disc(wmm - 0.6, y1 - 0.5, 0.6, 255, d), 0.0, 0, 0, 0.1)
            lay = c.layer()
            c.disc(wmm - 0.6, y1 - 0.5, 0.55, lc + (255,), d=ImageDraw.Draw(lay))
            c.put(lay.filter(ImageFilter.GaussianBlur(0.5 * c.k)))
            c.disc(wmm - 0.6, y1 - 0.5, 0.55, lc + (255,))
        else:
            lay = c.layer()
            dl = ImageDraw.Draw(lay)
            for k in segs[g]:
                c.poly(shapes[k], lc + (150,), d=dl)
            c.put(lay.filter(ImageFilter.GaussianBlur(0.6 * c.k)))
            for k in segs[g]:
                c.poly(shapes[k], lc + (255,))
    elif name == "lamp_off" or name.startswith("lamp_"):
        c.vgrad(0, 0, wmm, hmm, 1.2, (34, 34, 34), (18, 18, 18))
        x, y, w, h = spec["content"]
        if name == "lamp_off":
            c.vgrad(x, y, w, h, 0.8, (58, 58, 55), (40, 40, 38))
        else:
            lc = LIGHT[name.split("_")[1]]
            c.vgrad(x - 0.6, y - 0.6, w + 1.2, h + 1.2, 1.0, tuple(int(v * 0.5) for v in lc), tuple(int(v * 0.4) for v in lc))
            c.vgrad(x, y, w, h, 0.8, tuple(min(255, int(v * 1.0 + 30)) for v in lc), lc)
    elif name == "warn_frame":
        c.vgrad(0, 0, wmm, hmm, 2, (36, 37, 40), (24, 25, 27))
    elif name in ("switch_nut", "switch_bat_up", "switch_bat_centre", "switch_bat_down", "guard_closed", "guard_open"):
        r = 8.5
        if name == "switch_nut":
            c.shadow(lambda d: c.disc(cx, cy, r * 1.25, 255, d), 0.45, 0.6, 0.9, 0.8)
            c.radial(cx - 2, cy - 2, r * 1.3, (70, 72, 76), (34, 35, 38))
            hexpts = [(cx + r / math.cos(math.pi / 6) * math.cos(math.pi / 6 + i * math.pi / 3), cy + r / math.cos(math.pi / 6) * math.sin(math.pi / 6 + i * math.pi / 3)) for i in range(6)]
            c.poly(hexpts, (158, 161, 166, 255))
            c.radial(cx - 1.5, cy - 1.5, r * 0.6, (150, 153, 158), (96, 99, 104))
        elif name == "switch_bat_centre":
            c.shadow(lambda d: c.disc(cx, cy, r * 0.5, 255, d), 0.5, 0.6, 0.9, 0.5)
            c.radial(cx - 1, cy - 1, r * 0.5, (240, 241, 243), (150, 152, 156))
        elif name in ("switch_bat_up", "switch_bat_down"):
            L = 2.6 * r
            bw, tw = r * 0.34, r * 0.52
            sg = -1 if name.endswith("up") else 1
            pts = [(cx - bw, cy), (cx - tw, cy + sg * (L - tw)), (cx + tw, cy + sg * (L - tw)), (cx + bw, cy)]
            c.shadow(lambda d: (c.poly(pts, 255, d), c.disc(cx, cy + sg * (L - tw), tw, 255, d)), 0.45, 1.2, 1.8, 0.9)
            lay = c.layer()
            dl = ImageDraw.Draw(lay)
            c.poly(pts, (200, 202, 206, 255), d=dl)
            c.disc(cx, cy + sg * (L - tw), tw, (226, 228, 231, 255), d=dl)
            c.put(lay)
            c.poly([(cx - bw * 0.3, cy + sg * 1.0), (cx - tw * 0.5, cy + sg * (L - tw)), (cx - tw * 0.2, cy + sg * (L - tw)), (cx, cy + sg * 1.0)], (255, 255, 255, 120))
        elif name == "guard_closed":
            L = 2.6 * r
            c.shadow(lambda d: c.rrect(cx - 1.4 * r, cy - L - 1, 2.8 * r, 2 * L + 2, 2, 255, d), 0.4, 0.8, 1.2, 0.8)
            c.rrect(cx - 1.4 * r, cy - L - 1, 2.8 * r, 2 * L + 2, 2, (196, 36, 32, 200), outline=(150, 20, 18, 255), width=0.5)
            c.rrect(cx - 1.4 * r + 1, cy - L, 2.8 * r - 2, 1.5, 0.5, (110, 14, 12, 255))
        else:  # guard_open
            y = cy - 1.3 * r - 3
            c.shadow(lambda d: c.rrect(cx - 1.4 * r, y, 2.8 * r, 3, 1, 255, d), 0.4, 0.6, 1.0, 0.6)
            c.vgrad(cx - 1.4 * r, y, 2.8 * r, 3, 1, (220, 50, 44), (150, 24, 20))
    elif name.startswith("button_"):
        _, st, state = name.split("_")
        cap = CAP[st]
        c.shadow(lambda d: c.rrect(1, 1, wmm - 2, hmm - 2, 2.5, 255, d), 0.45, 0.8, 1.2, 0.8)
        c.vgrad(0.5, 0.5, wmm - 1, hmm - 1, 2.5, (40, 41, 44), (22, 23, 25))
        inset = 3.4 if state == "pressed" else 2.6
        f = 0.8 if state == "pressed" else 1.0
        c.vgrad(inset, inset, wmm - 2 * inset, hmm - 2 * inset, 2, tuple(min(255, int(v * f * 1.15)) for v in cap), tuple(int(v * f * 0.85) for v in cap))
        x, y, w, h = spec["content"]
        if state == "lit":
            g = GLOW[st]
            c.vgrad(x, y, w, h, 0.8, tuple(int(v * 0.35) for v in g), tuple(int(v * 0.25) for v in g))
        else:
            c.rrect(x, y, w, h, 0.8, (20, 20, 20, 255))
    elif name == "knob_skirt":
        c.shadow(lambda d: c.disc(cx, cy, 15, 255, d), 0.45, 0.8, 1.2, 1.0)
        c.radial(cx - 2, cy - 2, 15.5, (64, 66, 70), (28, 29, 31))
    elif name in ("knob_cap", "knob_cap_shadow"):
        rr = 11.5
        if name.endswith("shadow"):
            c.shadow(lambda d: c.disc(cx, cy, rr, 255, d), 0.5, 0, 0, 0.8)
        else:
            c.radial(cx - 2, cy - 2, rr, (74, 76, 80), (34, 35, 38))
            for i in range(36):
                a = 2 * math.pi * i / 36
                c.d.line([c.p(cx + math.cos(a) * rr * 0.86, cy + math.sin(a) * rr * 0.86), c.p(cx + math.cos(a) * rr * 0.98, cy + math.sin(a) * rr * 0.98)], fill=(22, 22, 24, 255), width=max(1, int(0.25 * c.k)))
            c.rrect(cx - 0.7, cy - rr * 0.95, 1.4, rr * 0.8, 0.5, (240, 240, 232, 255))
    elif name == "lever_handle":
        c.shadow(lambda d: c.rrect(1, 2, wmm - 2, hmm - 4, 2.5, 255, d), 0.45, 1.0, 1.4, 0.8)
        c.vgrad(1, 2, wmm - 2, hmm - 4, 2.5, (232, 234, 237), (140, 143, 148))
        c.rrect(2.5, 3, wmm - 5, 1.4, 0.6, (255, 255, 255, 140))
    elif name == "mfd_bezel":
        u = 150.0
        c.shadow(lambda d: c.rrect(0.5, 0.5, wmm - 1, hmm - 1, 6, 255, d), 0.45, 1.0, 1.4, 1.2)
        c.vgrad(0, 0, wmm, hmm, 6, (50, 52, 56), (32, 33, 36))
        sx, sy, side = 0.14 * u, 0.05 * u, 0.72 * u
        c.rrect(sx - 1.2, sy - 1.2, side + 2.4, side + 2.4, 1, (8, 8, 8, 255))
        arr = np.array(c.im)
        x0, y0, x1, y1 = [int(round(v * c.k)) for v in (sx, sy, sx + side, sy + side)]
        arr[y0:y1, x0:x1, :] = 0
        c.im = Image.fromarray(arr, "RGBA")
        c.d = ImageDraw.Draw(c.im)
    elif name in ("mfd_button", "mfd_button_pressed"):
        f = 0.8 if name.endswith("pressed") else 1.0
        c.shadow(lambda d: c.rrect(0.8, 0.8, wmm - 1.6, hmm - 1.6, 1.2, 255, d), 0.4, 0.4, 0.6, 0.4)
        c.vgrad(0.6, 0.6, wmm - 1.2, hmm - 1.2, 1.2, tuple(int(v * f) for v in (96, 99, 104)), tuple(int(v * f) for v in (58, 60, 64)))
    elif name == "adi_case":
        R = 64.0
        ri = 0.84 * R
        c.radial(cx, cy, R, (50, 52, 56), (22, 23, 25), hole=ri)
        c.d.ellipse([c.p(cx - ri - 0.6, cy - ri - 0.6), c.p(cx + ri + 0.6, cy + ri + 0.6)], outline=(140, 142, 146, 255), width=int(0.6 * c.k))
        for deg in (-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60):
            a = math.radians(90 + deg)
            r0 = R * (0.86 if deg % 30 == 0 else 0.89)
            c.d.line([c.p(cx + math.cos(a) * r0, cy - math.sin(a) * r0), c.p(cx + math.cos(a) * R * 0.93, cy - math.sin(a) * R * 0.93)], fill=(240, 240, 234, 255), width=int((0.9 if deg == 0 else 0.5) * c.k))
    elif name == "adi_shade":
        R = 64.0
        ri = 0.84 * R
        H, W = c.im.size[1], c.im.size[0]
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) / c.k
        rr = np.hypot(xx - cx, yy - cy) / ri
        a = np.where(rr <= 1, 120 * np.clip(rr, 0, 1) ** 3, 0)
        arr = np.zeros((H, W, 4), np.uint8)
        arr[..., 3] = a.astype(np.uint8)
        c.put(Image.fromarray(arr, "RGBA"))
        hl = np.where(np.hypot(xx - (cx - ri * 0.35), yy - (cy - ri * 0.35)) < ri * 0.5, 22 * (1 - np.hypot(xx - (cx - ri * 0.35), yy - (cy - ri * 0.35)) / (ri * 0.5)), 0)
        arr = np.zeros((H, W, 4), np.uint8)
        arr[..., :3] = 255
        arr[..., 3] = np.clip(hl, 0, 255).astype(np.uint8) * (rr <= 1)
        c.put(Image.fromarray(arr, "RGBA"))
    elif name == "adi_glass":
        c.disc(cx, cy, 0.84 * 64, GLASS)
    elif name == "adi_symbol":
        ri = 0.84 * 64
        y = (255, 206, 40, 255)
        w_ = max(1, int(1.2 * c.k))
        for sgn in (-1, 1):
            c.d.line([c.p(cx + sgn * ri * 0.45, cy), c.p(cx + sgn * ri * 0.16, cy), c.p(cx + sgn * ri * 0.08, cy + ri * 0.08)], fill=y, width=w_, joint="curve")
        c.disc(cx, cy, 1.2, y)
    elif name in ("adi_bank_pointer", "adi_bank_pointer_shadow"):
        ri = 0.84 * 64
        pts = [(cx, cy - ri), (cx - 2.4, cy - ri + 4), (cx + 2.4, cy - ri + 4)]
        if name.endswith("shadow"):
            c.shadow(lambda d: c.poly(pts, 255, d), 0.5, 0, 0, 0.4)
        else:
            c.poly(pts, (244, 244, 238, 255))
    else:
        raise SystemExit("no placeholder for " + name)
    return c.image()


# ---- [relight] material maps (ART-SPEC v2): _norm (tangent normal: x right, y DOWN the image, as the
# parts kit's DDS after ddsenc --flip-y) and _rghn (R AO, G smoothness,
# B metalness, A emission), made from the placeholder's own coverage: its edges bevelled, flat inside

def material(name):
    """(smoothness, metalness) of a sprite's family"""
    if name.endswith("_glass"):
        return 0.95, 0.0
    if name.startswith("plate_"):
        return (0.55, 0.8) if name == "plate_screw" else (0.40, 0.0)
    if name.startswith(("dial_bezel", "dial_flange", "adi_case", "mfd_bezel", "tape_bezel", "bar_slot", "readout_window", "lever_slot", "warn_frame", "lamp_")):
        return 0.55, 0.8
    if name.startswith(("switch_nut", "switch_bat", "lever_handle")):
        return 0.60, 1.0
    if name.startswith("guard"):
        return 0.85, 0.0
    if name == "dial_face":
        return 0.15, 0.0
    return 0.40, 0.0


def maps(name, im, ppm):
    a = np.asarray(im, dtype=np.float32)[..., 3] / 255.0
    rgb = np.asarray(im, dtype=np.float32)[..., :3]
    dark = rgb.max(axis=2) < 8  # (the black of a baked shadow: no surface)
    body = np.where(dark, 0.0, a)
    k = max(1.0, 0.6 * ppm)
    hgt = np.asarray(Image.fromarray((body * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(k)), dtype=np.float32) / 255.0
    gy, gx = np.gradient(hgt)
    s = 2.5 * ppm  # (a strong bevel: the light's turn shows on the placeholders)
    nx, ny, nz = -gx * s, -gy * s, np.ones_like(hgt)  # (y down the image: +v)
    if name.endswith("_glass"):  # a pane's slight bow
        H, W = a.shape
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        pane = a >= 5 / 255
        nx = np.where(pane, 0.15 * (2 * (xx + 0.5) / W - 1), 0.0)
        ny = np.where(pane, 0.15 * (2 * (yy + 0.5) / H - 1), 0.0)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    nrm = np.stack([nx / n * 0.5 + 0.5, ny / n * 0.5 + 0.5, nz / n * 0.5 + 0.5, np.ones_like(n)], axis=-1)
    ao = 1.0 - 0.35 * np.clip(np.asarray(Image.fromarray((body * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(2 * ppm)), dtype=np.float32) / 255.0 - body, 0, 1)
    sm, mt = material(name)
    if name.endswith("_shadow"):
        sm, mt = 0.0, 0.0
    sm = np.where(dark, 0.0, sm)  # (a baked shadow is no surface: it does not shine)
    mt = np.where(dark, 0.0, mt)
    em = np.zeros_like(a)
    if emissive(name):
        lum = rgb.max(axis=2) / 255.0
        em = np.clip((lum - 0.35) / 0.4, 0, 1) * a
    rghn = np.stack([ao, sm * np.ones_like(a), mt * np.ones_like(a), em], axis=-1)
    to8 = lambda x: Image.fromarray(np.clip(np.round(x * 255), 0, 255).astype(np.uint8), "RGBA")
    return to8(nrm), to8(rghn)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ppm", type=float, default=4.0)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Textures", "Panels", "Classic"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    spec = sprites()
    # [subpanel] (the placeholders leave out round 3's optional sprites: a set without them draws frames as outlines)
    for n in ('subpanel', 'plate_fastener', 'subpanel_tone', 'lamp_glass', 'button_glass'): spec.pop(n, None)
    ims = {n: draw(n, s, a.ppm) for n, s in spec.items()}
    # [relight] the placeholders' variants: turned copies (round parts)
    for n, cnt in PLACEHOLDER_VARIANTS.items():
        for k in range(1, cnt):
            v = n + "~%d" % k
            spec[v] = spec[n]
            ims[v] = ims[n].rotate(-30 * k if n == "plate_screw" else 90 * k, resample=Image.BICUBIC)
    # shelf packing, tallest first
    order = sorted(ims, key=lambda n: (-ims[n].size[1], n))
    pages, place = [], {}
    x = y = shelf = 0
    page = None
    for n in order:
        w, h = ims[n].size
        if page is None or x + w + GUTTER > PAGE:
            x, y, shelf = GUTTER, y + shelf + GUTTER, 0
        if page is None or y + h + GUTTER > PAGE:
            page = Image.new("RGBA", (PAGE, PAGE), (0, 0, 0, 0))
            pages.append(page)
            x, y, shelf = GUTTER, GUTTER, 0
        page.paste(ims[n], (x, y))
        place[n] = (len(pages) - 1, x, y, w, h)
        x += w + GUTTER
        shelf = max(shelf, h)
    names = []
    for i, pg in enumerate(pages):
        fn = "page%d.png" % i
        pg.save(os.path.join(a.out, fn), optimize=True)
        names.append(fn)
    # [relight] the maps' pages: the same layout, flat and plain in the gutters
    for i in range(len(pages)):
        nrm = Image.new("RGBA", (PAGE, PAGE), (128, 128, 255, 255))
        rgh = Image.new("RGBA", (PAGE, PAGE), (255, 102, 0, 0))
        for n, (pg, x, y, w, h) in place.items():
            if pg != i:
                continue
            nm, rm = maps(n, ims[n], a.ppm)
            nrm.paste(nm, (x, y))
            rgh.paste(rm, (x, y))
        nrm.save(os.path.join(a.out, "page%d_norm.png" % i), optimize=True)
        rgh.save(os.path.join(a.out, "page%d_rghn.png" % i), optimize=True)
    atlas = {"pxPerMm": a.ppm, "placeholder": True, "relit": True, "pages": names, "sprites": {},
             "variants": dict(PLACEHOLDER_VARIANTS)}
    for n in sorted(spec):
        pg, x, y, w, h = place[n]
        e = {"page": pg, "rect": [x, y, w, h]}
        if spec[n]["rotates"]:
            e["pivot"] = [w / 2, h / 2]
        if spec[n]["slice"]:
            m = int(round(spec[n]["slice"] * a.ppm))
            e["slice"] = [m, m, m, m]
        if spec[n]["content"]:
            e["content"] = [int(round(v * a.ppm)) for v in spec[n]["content"]]
        atlas["sprites"][n] = e
    with open(os.path.join(a.out, "atlas.json"), "w") as f:
        json.dump(atlas, f, indent=1, sort_keys=True)
        f.write("\n")
    print("%d sprites on %d pages" % (len(spec), len(pages)))


if __name__ == "__main__":
    main()
