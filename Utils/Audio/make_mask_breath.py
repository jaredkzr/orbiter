#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Sound/Cabin/mask_breath.flac: breathing in an oxygen mask, heard by its wearer; a loop of two breaths (8.4 s), made here from
filtered noise. python3 Utils/Audio/make_mask_breath.py (numpy, ffmpeg)."""

import os, subprocess
import numpy as np
RATE, T = 48000, 8.4
N = int (RATE * T); r = np.random.default_rng (7); t = np.arange (N) / RATE; F = np.fft.rfftfreq (N, 1 / RATE)
def noise (bands, tilt):
	"""noise through resonances (Hz, width, gain); round the loop's end without a seam"""
	return np.fft.irfft (np.fft.rfft (r.standard_normal (N)) * sum (g / np.sqrt (1 + ((F - f) / w) ** 2) for f, w, g in bands) * (1 + F / 900) ** -tilt, N)
def swell (at, up, hold, down): x = t - at; return np.clip (x / up, 0, 1) ** 1.4 * np.clip ((up + hold + down - x) / down, 0, 1) ** 1.6
def one (a): return a / np.abs (a).max ()
rush, air, valve = one (noise ([(1650, 420, 1), (3100, 700, .5), (620, 200, .5)], .9)), one (noise ([(420, 160, 1), (980, 260, .6), (2200, 600, .2)], 1.2)), one (noise ([(2600, 300, 1)], 0))
out = sum (rush * swell (a, .30, .75, .45) * .9 + air * swell (a + 1.85, .16, .55, 1.0) + valve * (np.exp (-np.clip (t - a - 1.72, 0, None) / .012) * (t > a + 1.72) * .30) for a in (.15, .15 + T / 2))
out *= .1 / np.sqrt (np.mean (out ** 2)); out = np.clip (out, -.95, .95)          # (-20 dBFS)
p = os.path.join (os.path.dirname (os.path.abspath (__file__)), '..', '..', 'Sound', 'Cabin', 'mask_breath.flac')
subprocess.run (['ffmpeg', '-y', '-v', 'error', '-f', 'f32le', '-ar', str (RATE), '-ac', '1', '-i', '-', '-sample_fmt', 's16', p], input=out.astype ('<f4').tobytes (), check=True)
