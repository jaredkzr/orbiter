#!/usr/bin/env python3
"""Vulkan.CockpitLevel: the camera's exposure in a cockpit at night has one
level, whatever was looked at before. The displays are drawn as bright as the
exposure asks: metered as drawn, the exposure followed itself and wandered for
minutes, up on the docking page's dark TAIL picture and down on its bright NOSE
picture; the same page was dark one time and bright another. The DeltaGlider V:
TAIL from the scenario's start, NOSE after it, and TAIL again (adapt.comp
CabinMean; ORBITER_VK_CABIN_METER=0, metered as drawn, must fail).
    python3 CockpitLevel.py <dir for the exposure's log>
"""
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ORBCTL = [sys.executable, os.path.join(ROOT, "Utils", "Playtest", "orbctl.py"), "--session", "cockpitlevel"]
TAIL, NOSE = "@vc.508", "@vc.505"
STEP, SAME = 0.1, 0.5  # a frame [s]; levels that far apart are the same [stops]


def run(*args, ok=True):
    p = subprocess.run(ORBCTL + list(args), capture_output=True, text=True, timeout=300)
    if ok and p.returncode != 0:
        raise SystemExit(f"CockpitLevel: failed (orbctl {' '.join(args)}: {p.stderr.strip()})")
    return p.stdout.strip()


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    log = os.path.join(d, "exposure.csv")
    if os.path.exists(log):
        os.remove(log)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    os.environ["ORBITER_VK_EXPOSURE_LOG"] = log

    def look(page, seconds):
        run("click", page)
        run("wait", str(round(seconds / STEP)))
        with open(log) as f:
            rows = [r.split(",") for r in f.read().split("\n")[1:-1]]  # (the last line: perhaps half written)
        return float(rows[-1][4])

    run("start", os.path.join(ROOT, "Scenarios", "Tests", "Vulkan", "ViewerFrames.scn"), "--size", "1280x720", "--step", str(STEP))
    try:
        run("wait", "5")
        run("lua", 'v = vessel.get_focusinterface () oapi.set_cameramode ({mode = "cockpit", cockpitmode = "vc", pos = 0})')
        run("lua", 'v:set_channel ("sys:ctrl:lt_cabin", 0) v:set_channel ("sys:ctrl:lt_strobe", 0) oapi.set_panel (5) oapi.set_cameracockpitdir (math.rad (62), math.rad (-28))')
        run("wait", "20")
        level = [look(TAIL, 30), look(NOSE, 15), look(NOSE, 15), look(TAIL, 2)]
    finally:
        run("stop", ok=False)
    apart = max(level) - min(level)
    print(f"CockpitLevel: {'passed' if apart < SAME else 'failed'} (TAIL {level[0]:.2f}, NOSE {level[1]:.2f} and {level[2]:.2f}, "
          f"TAIL again {level[3]:.2f}: {apart:.2f} stops apart)")
    sys.exit(apart >= SAME)


if __name__ == "__main__":
    main()
