#!/usr/bin/env python3
"""Vulkan.HeadView: the pilot's head on its spring (HeadSpring.h). The
DeltaGlider V pulling up with the stick at the stop: the head sinks by some
centimetres in the 3D cockpit, not at a flat page nor with the setting at 0
(ORBITER_VK_SHAKE=0), and the switches are clicked where they are drawn.
    python3 HeadView.py <dir for the pictures>
"""
import json
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ORBCTL = [sys.executable, os.path.join(ROOT, "Utils", "Playtest", "orbctl.py"), "--session", "headview"]
SEAT, PAGE = 5, 0  # the panels of oapi.set_panel: the 3D cockpit, the main page
LAUNCH = """dofile ("%s") V = vessel.get_interface ("GV")
function UP () LOOK.fly ("GV", "", "Earth", -80.68, 28.6, 2500, 330, 0, 1.2, 0, 230) end
function EYE () local p = V:global2local (oapi.get_cameraglobalpos ()) return string.format ("%%.6f %%.6f %%.6f", p.x, p.y, p.z) end""" % os.path.join(ROOT, "Tests", "Look", "look.lua")


def run(*args, ok=True):
    p = subprocess.run(ORBCTL + list(args), capture_output=True, text=True, timeout=300)
    if ok and p.returncode != 0:
        raise SystemExit(f"HeadView: failed (orbctl {' '.join(args)}: {p.stderr.strip()})")
    return p.stdout.strip()


def eye():
    return np.array([float(x) for x in run("eval", "EYE ()").replace('"', "").split()])


def areas():  # the switches' places in the picture
    return {k: np.array(v[:2], dtype=float) for k, v in json.loads(run("anchors", "vc.")).items()}


def pull(page):
    """how far the head goes from cruise to 8 g and more [mm]"""
    run("lua", "V:set_adclevel (AIRCTRL.ELEVATOR, 0) UP ()")
    run("wait", "1")
    run("lua", f'LOOK.setatt () oapi.set_cameramode ({{mode = "cockpit", cockpitmode = "vc", pos = 0}}) oapi.set_panel ({page})')
    run("wait", "5")
    run("lua", "UP ()")
    run("wait", "1")
    run("lua", "LOOK.setatt ()")
    run("wait", "240")
    e0, a0 = eye(), areas()
    s0 = run("shot").splitlines()[-1]
    run("lua", "V:set_adclevel (AIRCTRL.ELEVATOR, 1)")
    run("wait", "120")
    e1, a1 = eye(), areas()
    s1 = run("shot").splitlines()[-1]
    return (e1 - e0) * 1000.0, a0, a1, (s0, s1)


def drawn(shots, p, near):
    """how far the piece of the first picture about p is moved in the second [pixels], within
    12 of near (the keys beside a display look alike, 26 pixels apart)"""
    a, b = (np.asarray(Image.open(s).convert("L"), dtype=float) for s in shots)
    x, y, r, best = int(round(p[0])), int(round(p[1])), 24, None
    t = a[y - r:y + r, x - r:x + r]
    t = t - t.mean()
    for dy in range(round(near[1]) - 12, round(near[1]) + 13):
        for dx in range(round(near[0]) - 12, round(near[0]) + 13):
            w = b[y + dy - r:y + dy + r, x + dx - r:x + dx + r]
            if w.shape != t.shape:
                continue
            w = w - w.mean()
            c = (t * w).sum() / np.sqrt((t * t).sum() * (w * w).sum() + 1e-9)
            if best is None or c > best[0]:
                best = (c, dx, dy)
    return best


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    scn = os.path.join(d, "HeadView.scn")
    with open(os.path.join(ROOT, "Scenarios", "Tests", "Vulkan", "ViewerFrames.scn")) as f, open(scn, "w") as g:
        g.write(f.read().replace("GEAR 1.0000 1", "GEAR 0 0"))
    res, bad = {}, []
    for shake in ("1", "0"):
        os.environ["ORBITER_VK_SHAKE"] = shake
        run("start", scn, "--size", "1280x720", "--step", repr(1 / 60), "--damage", "off")
        try:
            run("wait", "5")
            run("lua", " ".join(LAUNCH.split("\n")))
            if shake == "1":
                res["vc"], a0, a1, shots = pull(SEAT)
                shots = [shutil.copy(s, os.path.join(d, n)) for s, n in zip(shots, ("cruise.png", "pull.png"))]
                res["page"], _, _, _ = pull(PAGE)
            else:
                res["off"], _, _, _ = pull(SEAT)
        finally:
            run("stop", ok=False)
    if not (-50.0 <= res["vc"][1] < -25.0 and abs(res["vc"][0]) < 5.0):
        bad.append("the head does not sink by 25 to 50 mm")
    for k in ("page", "off"):
        if np.abs(res[k]).max() > 0.1:
            bad.append(f"it moves ({k})")
    n, worst = 0, 0.0
    for name, p in sorted(a0.items()):
        if name not in a1 or not (130 < p[0] < 1150 and 130 < p[1] < 590):
            continue
        m = drawn(shots, p, a1[name] - p)
        if m[0] < 0.9:
            continue  # (a display, or nothing to know it by)
        n += 1
        worst = max(worst, float(np.abs(a1[name] - p - m[1:]).max()))
    if n < 3:
        bad.append(f"only {n} switches found in both pictures")
    elif worst > 3.0:
        bad.append("switches clicked beside where they are drawn")
    print(f"HeadView: {'failed: ' + '; '.join(bad) if bad else 'passed'} (sunk {res['vc'][1]:.1f} mm; flat page {np.abs(res['page']).max():.2f}, "
          f"setting 0 {np.abs(res['off']).max():.2f} mm; {n} switches within {worst:.1f} pixels of their places)")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
