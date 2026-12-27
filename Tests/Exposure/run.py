#!/usr/bin/env python3
"""Camera exposure reference scenes (docs/superpowers/plans/2026-12-16-vk-camera-exposure.md, M0).

  python3 Tests/Exposure/run.py make            # (re)write Tests/Exposure/scenes from their sources
  python3 Tests/Exposure/run.py render RUN [ENV=VAL ...] [--only 03,08]
                                                # render every scene offscreen into out/exposure/RUN:
                                                # <scene>.png (frame 900) + <scene>.csv (ORBITER_VK_EXPOSURE_LOG)
  python3 Tests/Exposure/run.py table RUN       # the last frame of each log as a markdown table
  python3 Tests/Exposure/run.py sheet RUN [RUN2] # contact sheet (two runs: side by side)
  python3 Tests/Exposure/run.py check [--build DIR] [--out DIR]
                                                # Vulkan.ExposureCheck: render every scene (TAA) and compare
                                                # its metered EV100 at frame 900 with expected.csv (+-0.5 EV);
                                                # the still scenes' EV steady over the last 60 frames (0.05 EV);
                                                # rows <scene>@<s>: at that simulation time (+-0.3 EV)

One Orbiter session at a time; waits for 6 GB of free memory before each."""
import os, re, shutil, subprocess, sys, time, csv, glob

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(ROOT, "out/build/linux-x64-headless-release")
SCN = os.path.join(ROOT, "Tests/Exposure/scenes")
OUT = os.path.join(ROOT, "out/exposure")
VK = os.path.join(BUILD, "Scenarios/VkTest")
COCKPIT = "BEGIN_CAMERA\n  TARGET {t}\n  MODE Cockpit\n  FOV 60.00\nEND_CAMERA"

# name, source scenario, script (Script/Tests/Exposure/<s>.lua) or None, extra env, cockpit target or None
SCENES = [
	("01_leo_sunlit",       "out/zodiacal/extern.scn", None, {}, None),
	("02_shadow_milkyway",  "Scenarios/Sky/Milky Way over Earth.scn", None, {}, None),
	("03_sun30",            "out/zodiacal/zsky.scn", "aim_sun", {"EXP_SUN_DEG": "30"}, "GL-01"),
	("04_galactic_centre",  "Scenarios/Sky/Toward the galactic centre.scn", None, {}, None),
	("05_lunar_day",        VK + "/base_Brighton_pad3_day.scn", None, {}, None),
	("06_lunar_night",      "Scenarios/Sky/Lunar night.scn", None, {}, None),
	("07_ksc_night",        VK + "/base_Canaveral_night.scn", None, {}, None),
	("08_night_launch",     VK + "/fx_pad_night.scn", "launch", {}, None),
	("09_reentry",          VK + "/fx_reentry_dg.scn", "fx_dg", {"FX_ALT": "70000", "FX_SPD": "7200", "FX_PITCH": "40"}, None),
	("10_saturn_shadow",    "Scenarios/Sky/In Saturn's shadow.scn", None, {}, None),
	("11_jupiter_deck",     VK + "/jupiter_deep.scn", "KEEP", {}, None),
	("12_blackhole_disc",   VK + "/nyx_view.scn", "bhview", {"BH_HOLE": "Nyx", "BH_R": "30"}, None),
	("13_star_disc",        "Scenarios/Exoplanets/TRAPPIST-1 e - On the shore.scn", None, {}, None),
	("14_earth_day",        VK + "/base_Canaveral_39apad_day.scn", None, {}, None),
	# (08's launch from before ignition to T+60; a glider's take-off: both lit by their own flames)
	("15_night_launch_all", "Tests/Exposure/scenes/08_night_launch.scn", "KEEP", {"ORBITER_VK_SCREENSHOT_FRAME": "3150"}, None),
	("16_night_takeoff",    "Tests/Exposure/scenes/16_night_takeoff.scn", "KEEP", {"ORBITER_VK_SCREENSHOT_FRAME": "900"}, None),
]

EXPECTED = os.path.join(ROOT, "Tests/Exposure/expected.csv")
EV_TOL, STILL_TOL, STILL_FRAMES, MOMENT_TOL = 0.5, 0.05, 60, 0.3

def check(run):
	"""The metered EV100 of each scene against expected.csv (the camera as
	approved at gates G2 and G3, 2026-12-17/18; from 2026-12-27 as the balanced
	picture gives it). Prints 'ExposureCheck: passed' or
	'ExposureCheck: failed'."""
	render(run, {"ORBITER_VK_UPSCALER": "taa"}, None)
	fails = 0
	for row in csv.DictReader(open(EXPECTED)):
		want, still = float(row["ev100"]), row["still"] == "1"
		name, _, at = row["scene"].partition("@") # (@<s>: at that simulation time)
		f = os.path.join(OUT, run, name + ".csv")
		rows = list(csv.DictReader(open(f))) if os.path.exists(f) else []
		if len(rows) < STILL_FRAMES:
			print("%-22s FAILED: no exposure log (%d frames)" % (name, len(rows))); fails += 1; continue
		if at:
			r = min((r for r in rows if r["simt"]), key=lambda r: abs(float(r["simt"]) - float(at)))
			ev = float(r["ev100"])
			ok = abs(ev - want) <= MOMENT_TOL and abs(float(r["simt"]) - float(at)) < 0.1
			print("%-22s EV100 %6.2f (expected %6.2f)%s" % (row["scene"], ev, want, "  ok" if ok else "  FAILED: at %s s, +- %.1f" % (r["simt"], MOMENT_TOL)))
			fails += not ok
			continue
		ev = [float(r["ev100"]) for r in rows[-STILL_FRAMES:]]
		bad = []
		if abs(ev[-1] - want) > EV_TOL: bad.append("EV100 %.2f, expected %.2f +- %.1f" % (ev[-1], want, EV_TOL))
		if still and max(ev) - min(ev) > STILL_TOL: bad.append("not steady: %.3f EV over %d frames" % (max(ev) - min(ev), STILL_FRAMES))
		print("%-22s EV100 %6.2f (expected %6.2f)%s" % (name, ev[-1], want, "  FAILED: " + "; ".join(bad) if bad else "  ok"))
		fails += bool(bad)
	print("ExposureCheck: %s" % ("passed" if not fails else "failed (%d scenes)" % fails))
	return fails == 0

# changes to a source scenario: 01's DG moved along its orbit from the
# terminator (the Earth under it in night: no earthshine to see) to a Sun 47
# degrees up (G3)
EDITS = {"01_leo_sunlit": [(r"(ELEMENTS 6771000\.0 0\.00000 51\.6 30\.0 0\.0) 100\.0", r"\1 40.0")]}

def make():
	os.makedirs(SCN, exist_ok=True)
	for name, src, script, env, cockpit in SCENES:
		s = open(os.path.join(ROOT, src)).read()
		if script != "KEEP":
			s = re.sub(r"^\s*Script .*\n", "", s, flags=re.M)
			if script:
				s = s.replace("BEGIN_ENVIRONMENT\n", "BEGIN_ENVIRONMENT\n  Script Tests/Exposure/%s\n" % script, 1)
		if cockpit:
			s = re.sub(r"BEGIN_CAMERA.*?END_CAMERA", COCKPIT.format(t=cockpit), s, flags=re.S)
		head = "BEGIN_DESC\nCamera exposure reference scene %s (Tests/Exposure/run.py; from %s)\nEND_DESC\n" % (name, os.path.relpath(os.path.join(ROOT, src), ROOT) if not src.startswith(VK) else "build tree Scenarios/VkTest/" + os.path.basename(src))
		s = re.sub(r"BEGIN_(HYPER)?DESC.*?END_(HYPER)?DESC\n", "", s, flags=re.S)
		for a, b in EDITS.get(name, []): s = re.sub(a, b, s)
		open(os.path.join(SCN, name + ".scn"), "w").write(head + s)
	print("wrote", len(SCENES), "scenes to", SCN)

def memfree():
	for l in open("/proc/meminfo"):
		if l.startswith("MemAvailable"): return int(l.split()[1]) / 1e6
	return 99

def render(run, extra, only):
	d = os.path.join(OUT, run); os.makedirs(d, exist_ok=True)
	dst = os.path.join(BUILD, "Script/Tests/Exposure"); os.makedirs(dst, exist_ok=True)
	for f in glob.glob(os.path.join(ROOT, "Script/Tests/Exposure/*.lua")): shutil.copy(f, dst)
	for name, src, script, env, cockpit in SCENES:
		if only and name[:2] not in only: continue
		while memfree() < 6: time.sleep(10)
		e = dict(os.environ, ORBITER_VK_OFFSCREEN="1", ORBITER_VK_HIDE_UI="1", ORBITER_VK_FRAMETIME="0.016",
			ORBITER_VK_SCREENSHOT=os.path.join(d, name + ".png"), ORBITER_VK_SCREENSHOT_FRAME="900", ORBITER_VK_SCREENSHOT_EXIT="1",
			ORBITER_VK_EXPOSURE_LOG=os.path.join(d, name + ".csv"))
		e.update(env); e.update(extra)
		t0 = time.time()
		r = subprocess.run(["./Orbiter", "-p", "VulkanClient", "--scenariox=" + os.path.join(SCN, name + ".scn"), "--fixedstep=0.02"],
			cwd=BUILD, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
		print("%-22s exit %d  %.0f s" % (name, r.returncode, time.time() - t0), flush=True)

def last(run, name):
	f = os.path.join(OUT, run, name + ".csv")
	if not os.path.exists(f): return None
	rows = list(csv.DictReader(open(f)))
	return rows[-1] if rows else None

def table(run):
	print("| Scene | Metered [cd/m²] | Exposure (log2) | Display white [cd/m²] | EV100 | Exposure limits | Strength | Sky boost [stops] |")
	print("|---|---|---|---|---|---|---|---|")
	for name, *_ in SCENES:
		r = last(run, name)
		if not r: print("| %s | (no log) |" % name); continue
		print("| %s | %.3g | %s | %.3g | %s | %s–%s | %s | %s |" % (name, float(r["metered_cdm2"]), r["log2_exposure"], float(r["white_cdm2"]), r["ev100"],
			r["min_exposure"], r["max_exposure"], r["adapt_strength"], r["sky_boost_stops"]))

def sheet(runs):
	from PIL import Image, ImageDraw
	W, H = 640, 360
	cols = len(runs)
	img = Image.new("RGB", (W * cols, H * len(SCENES)), (0, 0, 0))
	dr = ImageDraw.Draw(img)
	for i, (name, *_) in enumerate(SCENES):
		for j, run in enumerate(runs):
			f = os.path.join(OUT, run, name + ".png")
			if os.path.exists(f):
				im = Image.open(f).convert("RGB"); im.thumbnail((W, H)); img.paste(im, (W * j, H * i))
			r = last(run, name)
			label = "%s  %s" % (run, name) + ("  EV100 %s" % r["ev100"] if r else "")
			dr.rectangle((W * j, H * i, W * j + 8 * len(label) + 8, H * i + 18), fill=(0, 0, 0)); dr.text((W * j + 4, H * i + 3), label, fill=(255, 255, 0))
	out = os.path.join(OUT, "sheet_" + "_vs_".join(runs) + ".jpg")
	img.save(out, quality=85); print(out)

if __name__ == "__main__":
	a = sys.argv[1:]
	if not a: print(__doc__); sys.exit(1)
	if a[0] == "make": make()
	elif a[0] == "render":
		only = None
		if "--only" in a: i = a.index("--only"); only = a[i + 1].split(","); a = a[:i] + a[i + 2:]
		render(a[1], dict(x.split("=", 1) for x in a[2:]), only)
	elif a[0] == "table": table(a[1])
	elif a[0] == "sheet": sheet(a[1:])
	elif a[0] == "check":
		if "--build" in a: BUILD = os.path.abspath(a[a.index("--build") + 1])
		if "--out" in a: OUT = os.path.abspath(a[a.index("--out") + 1])
		sys.exit(0 if check("check") else 1)
