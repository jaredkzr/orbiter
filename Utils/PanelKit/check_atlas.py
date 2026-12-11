# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""Check a classic panel atlas against the art contract (ART-SPEC.md, section 6):
every sprite present at its size for the atlas's pxPerMm (within a pixel),
rotating sprites with the pivot at their centre and nothing outside the cell's
inscribed circle, 9-slice margins and content rectangles inside the sprite,
the gutters between sprites. Exit status 1 on any error.

[relight] An atlas that says "relit" is held to ART-SPEC-v2.md (section 7) too: every page has its
_norm and _rghn maps (the same size, or half for _rghn), the normals in the sprites are unit vectors
facing the viewer and flat in the gutters, only the sprites meant to light carry an emission mask,
every listed variant set is complete (each <name>~k the cell of <name>), the optional flange at its
size. The map checks read PNG pages (the placeholders); DDS pages are only checked for presence.

    python3 -I Utils/PanelKit/check_atlas.py [Textures/Panels/Classic]
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sprites import sprites, OPTIONAL, emissive  # noqa: E402

GUTTER = 16


def check_maps(d, pages, have, np):
    """[relight] the pages' _norm and _rghn maps (ART-SPEC-v2.md, section 7)"""
    errs = []
    try:
        from PIL import Image
    except ImportError:
        return errs
    for i, p in enumerate(pages):
        stem, ext = os.path.splitext(p)
        paths = {m: os.path.join(d, "%s_%s%s" % (stem, m, ext)) for m in ("norm", "rghn")}
        for m, mp in paths.items():
            if not os.path.exists(mp):
                errs.append("page %s: no _%s map (%s)" % (p, m, os.path.basename(mp)))
        if ext.lower() != ".png" or np is None or not all(os.path.exists(mp) for mp in paths.values()):
            continue
        col = Image.open(os.path.join(d, p))
        nrm = np.asarray(Image.open(paths["norm"]).convert("RGBA"), dtype=np.float32) / 255.0
        rgh = np.asarray(Image.open(paths["rghn"]).convert("RGBA"), dtype=np.float32) / 255.0
        if nrm.shape[1::-1] != col.size:
            errs.append("page %s: _norm is %dx%d, the page %dx%d" % (p, nrm.shape[1], nrm.shape[0], col.size[0], col.size[1]))
            continue
        if rgh.shape[1::-1] not in (col.size, (col.size[0] // 2, col.size[1] // 2)):
            errs.append("page %s: _rghn is neither the page's size nor half" % p)
            continue
        rk = col.size[0] // rgh.shape[1]
        cover = np.zeros(nrm.shape[:2], bool)
        for n, e in have.items():
            if e.get("page") != i:
                continue
            x, y, w, h = e["rect"]
            cover[y:y + h, x:x + w] = True
            v = nrm[y:y + h, x:x + w, :3] * 2 - 1
            ln = np.sqrt((v * v).sum(axis=2))
            if (np.abs(ln - 1) > 0.1).mean() > 0.01:
                errs.append("%s: its normals are not unit vectors" % n)
            if (v[..., 2] < 0.2).mean() > 0.01:
                errs.append("%s: normals face away from the viewer (z < 0.2)" % n)
            em = rgh[y // rk:(y + h) // rk, x // rk:(x + w) // rk, 3]
            if not emissive(n.split("~")[0]) and (em > 2 / 255).any():
                errs.append("%s: an emission mask on a sprite that never lights" % n)
        flat = nrm[~cover][:, :3] * 2 - 1
        if flat.size and (np.abs(flat - np.array([0, 0, 1])) > 0.03).any():
            errs.append("page %s: the gutters' normals are not flat" % p)
    return errs


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Textures", "Panels", "Classic")
    errs = []
    with open(os.path.join(d, "atlas.json")) as f:
        at = json.load(f)
    ppm = float(at.get("pxPerMm", 8))
    spec = sprites()
    have = at.get("sprites", {})
    relit = bool(at.get("relit", False))
    variants = at.get("variants", {}) if relit else {}
    base = lambda n: n.split("~")[0]
    for n in sorted(set(spec) - set(have) - OPTIONAL):
        errs.append("missing sprite " + n)
    for n in sorted(set(have) - set(spec)):
        if relit and "~" in n and base(n) in spec:
            continue
        errs.append("sprite %s is not in the contract" % n)
    # [relight] variant sets: complete, each the cell of variant 0
    for n, cnt in sorted(variants.items()):
        if n not in spec:
            errs.append("variants of %s: no such sprite" % n)
            continue
        for k in range(1, int(cnt)):
            v = "%s~%d" % (n, k)
            if v not in have:
                errs.append("variant %s is missing (%s lists %d)" % (v, n, cnt))
            elif n in have and have[v]["rect"][2:] != have[n]["rect"][2:]:
                errs.append("variant %s: not the cell of %s" % (v, n))
    for n in have:
        if "~" in n and base(n) not in variants:
            errs.append("variant %s: %s has no count in \"variants\"" % (n, base(n)))
    pages = at.get("pages", [])
    try:
        import numpy as np
    except ImportError:
        np = None
    try:
        from PIL import Image
        imgs = [Image.open(os.path.join(d, p)).convert("RGBA") if p.lower().endswith(".png") else None for p in pages]
    except Exception as e:  # (no PIL, or a DDS page: the pixel checks are skipped)
        print("pixel checks skipped:", e)
        imgs = [None] * len(pages)
    rects = {}
    for n, e in sorted(have.items()):
        if base(n) not in spec:
            continue
        s = spec[base(n)]
        pg = e.get("page", -1)
        if not (0 <= pg < len(pages)):
            errs.append("%s: no page %s" % (n, pg))
            continue
        x, y, w, h = e["rect"]
        ew, eh = s["mm"][0] * ppm, s["mm"][1] * ppm
        if abs(w - ew) > 1 or abs(h - eh) > 1:
            errs.append("%s: %dx%d px, the contract says %gx%g at %g px/mm" % (n, w, h, ew, eh, ppm))
        if s["rotates"]:
            pv = e.get("pivot")
            if not pv or abs(pv[0] - w / 2) > 0.5 or abs(pv[1] - h / 2) > 0.5:
                errs.append("%s: a rotating sprite's pivot is its centre (%g, %g)" % (n, w / 2, h / 2))
        if s["slice"]:
            sl = e.get("slice")
            if not sl or len(sl) != 4 or sl[0] + sl[2] >= w or sl[1] + sl[3] >= h:
                errs.append("%s: needs 9-slice margins [l, t, r, b] smaller than the sprite" % n)
        if s["content"]:
            c = e.get("content")
            if not c or c[0] < 0 or c[1] < 0 or c[0] + c[2] > w or c[1] + c[3] > h:
                errs.append("%s: needs a content rectangle inside the sprite" % n)
        rects.setdefault(pg, []).append((n, x, y, w, h))
        img = imgs[pg] if pg < len(imgs) else None
        if img is not None:
            if x < 0 or y < 0 or x + w > img.size[0] or y + h > img.size[1]:
                errs.append("%s: off its page" % n)
            elif s["rotates"] and np is not None:
                a = np.array(img.crop((x, y, x + w, y + h)))[..., 3]
                yy, xx = np.mgrid[0:h, 0:w]
                out = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2) > min(w, h) / 2
                if (a[out] > 8).any():
                    errs.append("%s: alpha outside the inscribed circle (it would be cut when turned)" % n)
    for pg, rs in rects.items():
        for i in range(len(rs)):
            for j in range(i + 1, len(rs)):
                a, b = rs[i], rs[j]
                if a[1] < b[1] + b[3] + GUTTER and b[1] < a[1] + a[3] + GUTTER and a[2] < b[2] + b[4] + GUTTER and b[2] < a[2] + a[4] + GUTTER:
                    errs.append("%s and %s: closer than the %d px gutter on page %d" % (a[0], b[0], GUTTER, pg))
    if relit:
        errs += check_maps(d, pages, have, np)
    for e in errs:
        print("error:", e)
    print("%d sprites, %d pages: %s" % (len(have), len(pages), "ok" if not errs else "%d errors" % len(errs)))
    sys.exit(1 if errs else 0)


if __name__ == "__main__":
    main()
