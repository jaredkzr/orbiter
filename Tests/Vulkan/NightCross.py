#!/usr/bin/env python3
"""Vulkan.NightCross: from Shackleton southwards into the night, the ship, the
ground and the stars stay readable, and the picture goes over from one to the
other without a jump. (The exposure had held the sunlit ship's until the Sun
was 12 degrees under the horizon below, the ground black; in the Moon's shadow
it opened by 23 stops, the sky grey, the ship's own lamps burnt out.)
The DeltaGlider V is carried over the lunar south pole away from the Sun
(Script/Tests/NightCross.lua), a picture of every frame. ORBITER_VK_BALANCE=0,
the picture as it was, must fail.
    python3 NightCross.py <dir for the pictures and the exposure's log>
"""
import csv
import glob
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ORBCTL = [sys.executable, os.path.join(ROOT, "Utils", "Playtest", "orbctl.py"), "--session", "nightcross"]
STEP = 0.1                      # a frame [s]
FIRST, LAST, RATE = 1.0, -16.0, 0.05  # the Sun's height over the level horizon [deg], a frame's part of it
HEIGHT = 30e3                   # over the Moon's mean radius [m]: in its shadow from 10.6 degrees on
# the limits, on a scale of 0 to 1 as shown
WHITE = 0.04                    # at most this share of a picture burnt out (over 0.97)
GROUND = (0.03, 0.75)           # the ground's middle brightness
SHIP = (0.06, 0.93)             # the ship's
HILLS = 0.8                     # the ground's brightest twentieth, at most: by the Earth's light it is night too
SKY = 0.12                      # the sky's, at most
STARS = 25                      # points in the sky brighter than what is about them
JUMP = 0.05                     # the picture's mean, from a frame to the next
RUSH = 1.8                      # the exposure, from a frame to the next [stops] (0.9 until 2026-12-30: the eye now adapts in about a second)


def run(*args, ok=True):
    p = subprocess.run(ORBCTL + list(args), capture_output=True, text=True, timeout=300)
    if ok and p.returncode != 0:
        raise SystemExit(f"NightCross: failed (orbctl {' '.join(args)}: {p.stderr.strip()})")
    return p.stdout.strip()


def light(f):
    return np.asarray(Image.open(f).convert("RGB")).astype(float) @ [.2126, .7152, .0722] / 255


def part(a, x0, x1, y0, y1):
    h, w = a.shape
    return a[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]


def stars(sky):
    c = sky[1:-1, 1:-1]
    about = (sky[:-2, 1:-1] + sky[2:, 1:-1] + sky[1:-1, :-2] + sky[1:-1, 2:]) / 4
    return int((c - about > 0.04).sum())


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    for f in glob.glob(os.path.join(d, "*.png")):
        os.remove(f)
    log = os.path.join(d, "exposure.csv")
    if os.path.exists(log):
        os.remove(log)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    os.environ["ORBITER_VK_EXPOSURE_LOG"] = log
    os.environ["ORBITER_VK_HIDE_UI"] = "1"
    count = round((FIRST - LAST) / RATE)
    run("start", os.path.join(ROOT, "Scenarios", "Tests", "Vulkan", "NightCross.scn"), "--size", "640x360", "--step", str(STEP))
    try:
        run("wait", "5")
        run("lua", 'dofile ("%s")' % os.path.join(ROOT, "Script", "Tests", "NightCross.lua"))
        run("lua", f"NC.go ({FIRST}, {HEIGHT}, 0) NC.step () NC.cam (3)")
        for i in range(60):
            run("lua", "NC.step ()")
            run("wait", "1")
        start = sum(1 for _ in open(log)) - 1
        run("lua", f"NC.go ({FIRST}, {HEIGHT}, {RATE})")
        for i in range(count):
            run("lua", "NC.step ()")
            run("wait", "1")
            shutil.move(run("shot"), os.path.join(d, f"{i:04d}.png"))
    finally:
        run("stop", ok=False)

    ev = [float(r["ev100"]) for r in csv.DictReader(open(log))][start:]
    rush = max(abs(b - a) for a, b in zip(ev, ev[1:]))
    bad, last, worst = [], None, 0.0
    seen = {"white": [], "ground": [], "hills": [], "ship": [], "sky": [], "stars": []}
    for i, f in enumerate(sorted(glob.glob(os.path.join(d, "*.png")))):
        a = light(f)
        sky, ground = part(a, 0, 1, 0, 0.25), part(a, 0, 1, 0.75, 1)
        now = {"white": float((a > 0.97).mean()), "ground": float(np.median(ground)),
               "hills": float(np.percentile(ground, 95)), "ship": float(np.median(part(a, .44, .56, .46, .56))),
               "sky": float(np.median(sky)), "stars": stars(sky)}
        for k, v in now.items():
            seen[k].append(v)
        at = f"the Sun at {FIRST - i * RATE:.1f} deg"
        if now["white"] > WHITE: bad.append(f"{now['white']:.3f} of the picture burnt out, {at}")
        if not GROUND[0] <= now["ground"] <= GROUND[1]: bad.append(f"the ground at {now['ground']:.3f}, {at}")
        if now["hills"] > HILLS: bad.append(f"the ground's bright part at {now['hills']:.3f}, {at}")
        if not SHIP[0] <= now["ship"] <= SHIP[1]: bad.append(f"the ship at {now['ship']:.3f}, {at}")
        if now["sky"] > SKY: bad.append(f"the sky at {now['sky']:.3f}, {at}")
        if now["stars"] < STARS: bad.append(f"{now['stars']} stars, {at}")
        if last is not None:
            worst = max(worst, abs(a.mean() - last))
            if abs(a.mean() - last) > JUMP: bad.append(f"the picture's mean from {last:.3f} to {a.mean():.3f}, {at}")
        last = a.mean()
    if rush > RUSH: bad.append(f"the exposure by {rush:.2f} stops in a frame")
    if len(seen["sky"]) != count: bad.append(f"{len(seen['sky'])} pictures of {count}")
    for k, v in seen.items():
        if v: print(f"NightCross: {k} {min(v):.3f} to {max(v):.3f}")
    print(f"NightCross: a frame to the next: exposure {rush:.2f} stops, mean {worst:.3f}; EV100 {max(ev):.1f} to {min(ev):.1f}")
    for b in bad[:12]: print("  " + b)
    print("NightCross: " + ("passed" if not bad else f"failed ({len(bad)} findings)"))
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
