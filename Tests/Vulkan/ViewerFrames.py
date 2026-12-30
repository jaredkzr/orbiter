#!/usr/bin/env python3
"""Vulkan.ViewerFrames: a vessel's outside camera (Scene::RenderView) is drawn
every other frame, between the main view's lights and the main view itself, and
must leave nothing behind in it. The DeltaGlider V at night, its docking console
with the TAIL camera's picture: frames in a row show the same. (The glass
over the displays had kept the glow of a cabin's windows seen from outside, a
grey veil in every other frame: a third of the page.)
    python3 ViewerFrames.py <dir for the pictures>
"""
import os
import subprocess
import sys

from PIL import Image, ImageChops

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ORBCTL = [sys.executable, os.path.join(ROOT, "Utils", "Playtest", "orbctl.py"), "--session", "viewerframes"]
FRAMES, STEP = 8, 12  # pictures in a row; a change in a pixel [of 255]


def run(*args, ok=True):
    p = subprocess.run(ORBCTL + list(args), capture_output=True, text=True, timeout=300)
    if ok and p.returncode != 0:
        raise SystemExit(f"ViewerFrames: failed (orbctl {' '.join(args)}: {p.stderr.strip()})")
    return p.stdout.strip()


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    os.environ["ORBITER_VK_HIDE_UI"] = "1"
    run("start", os.path.join(ROOT, "Scenarios", "Tests", "Vulkan", "ViewerFrames.scn"), "--size", "1280x720")
    pics = []
    try:
        run("wait", "30")
        run("lua", 'v = vessel.get_focusinterface () oapi.set_cameramode ({mode = "cockpit", cockpitmode = "vc", pos = 0})')
        run("lua", 'v:set_channel ("sys:ctrl:lt_cabin", 0) v:set_channel ("sys:ctrl:lt_strobe", 0) oapi.set_panel (5) oapi.set_cameracockpitdir (math.rad (62), math.rad (-28))')
        run("wait", "60")
        run("click", "@vc.507")
        run("wait", "240")
        cam, taken = run("eval", 'v:get_channel ("dgv:camera")'), run("eval", 'v:get_channel ("dgv:pictures")')
        for i in range(FRAMES):
            run("wait", "2")  # (and the screenshot's own: every third frame, so that both kinds are seen)
            run("send", "screenshot " + os.path.join(d, f"ViewerFrames-{i}.png"))
            pics.append(Image.open(os.path.join(d, f"ViewerFrames-{i}.png")).convert("L"))
        more = run("eval", 'v:get_channel ("dgv:pictures")')
    finally:
        run("stop", ok=False)
    if float(cam) != 4 or float(more) <= float(taken):
        raise SystemExit(f"ViewerFrames: failed (camera {cam}, pictures {taken} -> {more}: none taken)")
    worst = 0.0
    for a, b in zip(pics, pics[1:]):
        h = ImageChops.difference(a, b).histogram()
        worst = max(worst, sum(h[STEP:]) / sum(h))
    print(f"ViewerFrames: {'passed' if worst < 0.01 else 'failed'} (from one frame to the next up to {100 * worst:.2f} % of the page changes)")
    sys.exit(worst >= 0.01)


if __name__ == "__main__":
    main()
