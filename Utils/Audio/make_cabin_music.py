#!/usr/bin/env python3
"""The DeltaGlider V's cabin player: Sound/Cabin/<track>.mp3, <track>_far.mp3 (the same through a closed door), chime.flac.

    make_cabin_music.py [--sf2 FluidR3_GM.sf2] [track ...]

Prelude in C: J. S. Bach (BWV 846, public domain). Slow Orbit, Night Side, Long Coast: written for Orbiter (MIT). The
instruments are FluidR3 GM's (Frank Wen, MIT) through libfluidsynth; pads, drums and hiss are synthesized here.
Needs numpy, scipy, libfluidsynth, ffmpeg."""
import argparse, ctypes as C, os, subprocess, tempfile
import numpy as np
from scipy import signal
from scipy.io import wavfile
SR = 48000
OUT = os.path.join (os.path.dirname (os.path.abspath (__file__)), '..', '..', 'Sound', 'Cabin')
V = C.c_void_p

def play (prog, notes, secs, bank=0, gain=.6):
	"""notes: (start [s], midi, length [s], velocity)"""
	F = C.CDLL ('libfluidsynth.so.3'); F.new_fluid_settings.restype = F.new_fluid_synth.restype = V; n = int (secs * SR); st = F.new_fluid_settings ()
	for k, v in ((b'synth.sample-rate', SR), (b'synth.gain', gain)): F.fluid_settings_setnum (V (st), k, C.c_double (v))
	for k, v in ((b'synth.reverb.active', 0), (b'synth.chorus.active', 0), (b'synth.polyphony', 512)): F.fluid_settings_setint (V (st), k, v)
	s = F.new_fluid_synth (V (st)); sf = F.fluid_synth_sfload (V (s), SF.encode (), 1); assert sf >= 0, SF
	ch = 9 if bank == 128 else 0; F.fluid_synth_program_select (V (s), ch, sf, bank, prog)
	ev = sorted ([(int (a * SR), 1, m, v) for a, m, l, v in notes] + [(int ((a + l) * SR), 0, m, 0) for a, m, l, v in notes]); L = np.zeros (n, np.float32); R = np.zeros (n, np.float32); at = 0
	for t, on, m, v in ev + [(n, 0, 0, 0)]:
		t = min (t, n)
		if t > at: F.fluid_synth_write_float (V (s), t - at, L.ctypes.data_as (V), at, 1, R.ctypes.data_as (V), at, 1); at = t
		if on: F.fluid_synth_noteon (V (s), ch, int (m), int (np.clip (v, 1, 127)))
		else: F.fluid_synth_noteoff (V (s), ch, int (m))
	F.delete_fluid_synth (V (s)); return np.stack ([L, R]).astype (float)
def flt (x, f, kind='low', o=2): return signal.sosfilt (signal.butter (o, np.array (f) / (SR / 2), kind, output='sos'), x)
def verb (x, sec, bright=5000, seed=1):
	r = np.random.default_rng (seed); n = int (sec * SR * 1.4); e = np.exp (-6.9 * np.arange (n) / (sec * SR)); y = []
	for c in range (2): ir = flt (flt (r.standard_normal (n) * e, 160, 'high'), bright, o=1); y.append (signal.fftconvolve (x[c], np.r_[np.zeros (900), ir / np.sqrt ((ir ** 2).sum ())])[:x.shape[1]])
	return np.stack (y)
N = {c: i for c, i in zip ('CDEFGAB', (0, 2, 4, 5, 7, 9, 11))}
def m (s): return 12 * (int (s[-1]) + 1) + N[s[0]] + s.count ('#') - s.count ('b')
def ms (s): return [m (q) for q in s.split ()]

def prelude ():
	bars = [ms (q) for q in '''C4 E4 G4 C5 E5|C4 D4 A4 D5 F5|B3 D4 G4 D5 F5|C4 E4 G4 C5 E5|C4 E4 A4 E5 A5|C4 D4 F#4 A4 D5|B3 D4 G4 D5 G5|B3 C4 E4 G4 C5|A3 C4 E4 G4 C5|D3 A3 D4 F#4 C5|G3 B3 D4 G4 B4|G3 Bb3 E4 G4 C#5|F3 A3 D4 A4 D5|F3 Ab3 D4 F4 B4|E3 G3 C4 G4 C5|E3 F3 A3 C4 F4|D3 F3 A3 C4 F4|G2 D3 G3 B3 F4|C3 E3 G3 C4 E4|C3 G3 Bb3 C4 E4|F2 F3 A3 C4 E4|F#2 C3 A3 C4 Eb4|Ab2 F3 B3 C4 D4|G2 F3 G3 B3 D4|G2 E3 G3 C4 E4|G2 D3 G3 C4 F4|G2 D3 G3 B3 F4|G2 Eb3 A3 C4 F#4|G2 E3 G3 C4 G4|G2 D3 G3 C4 F4|G2 D3 G3 B3 F4|C2 C3 G3 Bb3 E4'''.split ('|')]
	seq = [[b[i] for i in (0, 1, 2, 3, 4, 2, 3, 4) * 2] for b in bars] + [ms ('C2 C3 F3 A3 C4 F4 C4 A3 C4 A3 F3 A3 F3 D3 F3 D3'), ms ('C2 B2 G4 B4 D5 F5 D5 B4 D5 B4 G4 B4 D4 F4 E4 D4')]
	r = np.random.default_rng (3); notes = []; t = .3
	for k, b in enumerate (seq):
		q = .218 * (1 + .03 * np.sin (k * .9)) * (1 + .22 * max (0, (k - 31) / 2)); loud = 46 + 12 * np.sin (np.pi * min (1, k / 34)) + 8 * np.sin (k * .55)          # (its breath)
		for i, p in enumerate (b): notes.append ((t + i * q + r.normal (0, .004), p, (16 - i if k >= 32 else 8 - i % 8) * q + .25, loud + (7 if i % 8 == 0 else 3 if i % 8 == 4 else 0) + r.normal (0, 2)))
		t += 16 * q
	for i, p in enumerate (ms ('C2 C3 E4 G4 C5')): notes.append ((t + i * .05, p, 6, 50))
	x = flt (play (0, notes, t + 7), 5200); return x + .35 * verb (x, 2.2)

def slow_orbit ():
	"""a slow waltz for piano, a cello under it"""
	q = .80; bar = 3 * q; ch = [('F2', 'A3 C4 E4'), ('C2', 'G3 B3 E4'), ('D2', 'A3 C4 F4'), ('Bb2', 'A3 D4 F4'), ('F2', 'A3 C4 E4'), ('A2', 'G3 C4 E4'), ('G2', 'Bb3 D4 F4'), ('C2', 'Bb3 E4 G4')]
	A = '- A5 C6|B5 G5 E5|F5 G5 A5|D5 . .|- C5 E5|G5 . E5|F5 D5 Bb4|C5 . .'; B = '- F5 A5|G5 E5 B4|C5 D5 E5|F5 . .|- E5 C5|D5 . Bb4|A4 G4 E4|F4 . .'
	r = np.random.default_rng (5); pn = []; ce = []; form = [None, A, B, None, A, B]; k = 0
	for f in form:
		for i, (lo, up) in enumerate (ch if f else ch[:4]):
			t = .3 + k * bar; last = f is B and i == 7; lo = 'F2' if last else lo; up = 'A3 C4 E4' if last else up; pn.append ((t, m (lo), bar * .98, 44)); pn += [(t + q + r.normal (0, .006) + .012 * j, p, 2 * q, 33) for j, p in enumerate (ms (up))]; ce.append ((t, m (lo) + 12, bar * 1.02, 40 if f else 28))
			if f:
				at = None
				for j, n in enumerate (f.split ('|')[i].split ()):
					if n not in '-.': at = len (pn); pn.append ((t + j * q + r.normal (0, .008), m (n), q * 1.15, 62 + 6 * np.sin (i * .8) + r.normal (0, 2)))
					elif n == '.' and at: a = pn[at]; pn[at] = (*a[:2], a[2] + q, a[3])
			k += 1
	T = k * bar + 5; p = flt (play (0, pn, T), 4200); c = flt (play (42, ce, T, gain=.4), 1800); return p + .45 * verb (p, 3) + .5 * c + .3 * verb (c, 3, 3000, 2)

def drums (T, beat, swing=.60):
	r = np.random.default_rng (9); n = int (T * SR); d = np.zeros (n); u = np.arange (int (.35 * SR)) / SR; kick = np.sin (2 * np.pi * (52 * u + 7 * (1 - np.exp (-u * 28)))) * np.exp (-u * 11)
	sn = (flt (r.standard_normal (len (u)), [900, 6000], 'band') * .7 + .5 * np.sin (2 * np.pi * 190 * u)) * np.exp (-u * 19); hat = flt (r.standard_normal (len (u)), 7000, 'high') * np.exp (-u * 70)
	def put (t, x, g): a = int (t * SR); b = min (len (x), n - a); d[a:a + b] += g * x[:b] if b > 0 else 0
	for b in range (8, int (T / beat) - 6):
		k = b % 4; t = b * beat
		if k == 0: put (t, kick, .9)
		if k == 2: put (t + swing * beat, kick, .7)
		if k in (1, 3): put (t + .012, sn, .42)
		put (t, hat, .16 + r.normal (0, .02)); put (t + swing * beat, hat, .10 + r.normal (0, .02))
	return np.stack ([d, d])
def night_side ():
	"""electric piano, bass, a tired drum machine"""
	b = 60 / 74; ch = [('D2', 'F3 A3 C4 E4'), ('G2', 'F3 B3 E4 A4'), ('C2', 'E3 B3 D4 G4'), ('A2', 'G3 C#4 F4 A4')]; r = np.random.default_rng (11); ep = []; ba = []; vb = []; bars = 24
	lick = ['A4 . C5 . E5 . . D5', '. . B4 . A4 . . .', 'G4 . B4 . D5 . E5 .', '. . C#5 . . . A4 .', 'E5 . D5 . C5 . A4 .', 'B4 . . . G4 . A4 .', 'G4 . . . . . . .', '. . . . E4 G4 A4 C#5']
	for k in range (bars):
		lo, up = ch[k % 4]; t = k * 4 * b; ep += [(t + .02 * j, p, 2.3 * b, 50 + r.normal (0, 3)) for j, p in enumerate (ms (up))] + [(t + (2 + .6) * b + .01 * j, p, 1.2 * b, 40) for j, p in enumerate (ms (up))]
		if k >= 2: ba += [(t, m (lo) + 12 * (m (lo) < 36), 1.4 * b, 78), (t + 2.6 * b, m (lo) + 12 * (m (lo) < 36), .9 * b, 66), (t + 3.6 * b, m (lo) + 7 + 12 * (m (lo) < 36), .35 * b, 54)]
		if 4 <= k < 12 or 16 <= k < 22: vb += [(t + (i // 2 + (.6 if i % 2 else 0)) * b, m (n), .9 * b, 58 + r.normal (0, 4)) for i, n in enumerate (lick[k % 8].split ()) if n != '.']
	T = bars * 4 * b + 5; e = flt (play (4, ep, T, gain=.7), 2600); a = flt (play (33, ba, T, gain=.7), 700); v = flt (play (11, vb, T, gain=.6), 4000); d = flt (drums (T, b), 5200); x = e + .9 * a + .8 * v + .22 * d + .3 * verb (e + v, 1.8, 3500); n = x.shape[1]
	wow = np.cumsum (1 + .0011 * np.sin (2 * np.pi * .55 * np.arange (n) / SR)); x = np.stack ([np.interp (wow, np.arange (n), c) for c in x])          # (a worn tape: its speed wavers, it hisses)
	return x + .0016 * flt (r.standard_normal ((2, n)), [1500, 7000], 'band')

def long_coast ():
	"""slow pads and an arpeggio that opens up and closes again"""
	b = .30; ch = [('A1', 'E3 A3 B3 C4 E4'), ('F1', 'F3 A3 C4 E4 G4'), ('C2', 'E3 G3 C4 D4 G4'), ('G1', 'D3 G3 B3 D4 A4')]; bars = 24; bl = 16 * b; T = bars * bl / 1 + 8 if bars * bl < 130 else 130; r = np.random.default_rng (7); n = int (T * SR); u = np.arange (n) / SR; pad = np.zeros ((2, n)); arp = []; bell = []
	for k in range (int ((T - 8) / bl)):
		lo, up = ch[k % 4]; a, z = int (k * bl * SR), min (n, int ((k + 1) * bl * SR + 2.5 * SR)); w = np.arange (z - a) / SR; env = np.minimum (1, w / 1.8) * np.minimum (1, np.maximum (0, (z - a) / SR - w) / 2.5)
		for p in ms (up)[:4] + [m (lo) + 12]:
			f = 440 * 2 ** ((p - 69) / 12)
			for s, cents in ((-.8, -6), (.8, 6), (0, 1)): x = signal.sawtooth (2 * np.pi * (f * 2 ** (cents / 1200) * w + r.random ())) * env * .05; pad[:, a:z] += np.stack ([x * (1 - s) / 2, x * (1 + s) / 2])
		q = ms (up); order = (0, 2, 4, 3, 1, 3, 4, 2)
		if k >= 1: arp += [(k * bl + i * b, q[order[i % 8]] + 12, b * .9, 44 + 16 * np.sin (np.pi * k / 26) + 5 * (i % 4 == 0)) for i in range (16)]
		if k % 2 and k > 3: bell += [(k * bl + 5 * b, q[4] + 24, 3, 46), (k * bl + 8 * b, q[3] + 24, 3, 40)]
	g = .5 + .5 * np.sin (np.pi * np.clip (u / T, 0, 1)); pad = flt (pad, 500) * (1 - g) + flt (pad, 1700) * g; a = play (88 if 0 else 11, arp, T, gain=.5); echo = np.zeros_like (a); d = int (3 * b * SR); echo[:, d:] = a[::-1, :-d] * .45; echo[:, 2 * d:] += a[:, :-2 * d] * .22; c = play (14, bell, T, gain=.35)
	x = .8 * pad + .7 * flt (a + echo, 3800) + .4 * c; return x + .5 * verb (x, 4.5, 3500)

def level (x, rms): x = flt (x, 35, 'high'); k = int (.4 * SR); e = np.sqrt (np.maximum (0, signal.fftconvolve ((x ** 2).mean (0), np.ones (k) / k, 'same'))); return np.tanh (x * rms / np.sqrt (np.mean (e[e > e.max () * .1] ** 2)))
def ends (x): n = x.shape[1]; w = np.minimum (1, np.minimum (np.arange (n) / 200, (n - np.arange (n)) / (2.5 * SR))); return x * w
def mp3 (x, name, *args):
	with tempfile.NamedTemporaryFile (suffix='.wav') as t: wavfile.write (t.name, SR, (np.clip (x.T, -.98, .98) * 32767).astype (np.int16)); subprocess.run (['ffmpeg', '-loglevel', 'error', '-y', '-i', t.name, *args, os.path.join (OUT, name)], check=True)
def chime ():
	t = np.arange (int (1.7 * SR)) / SR; tone = lambda f, a: np.where (t >= a, np.sin (2 * np.pi * f * (t - a)) + .25 * np.sin (4 * np.pi * f * (t - a)), 0) * np.exp (-np.maximum (0, t - a) * 3.2) * np.clip ((t - a) / .004, 0, 1); return .16 * (tone (587.33, 0) + tone (440, .55))

if __name__ == '__main__':
	A = argparse.ArgumentParser (); A.add_argument ('--sf2', default='/usr/share/sounds/sf2/FluidR3_GM.sf2'); A.add_argument ('track', nargs='*'); a = A.parse_args (); SF = a.sf2; os.makedirs (OUT, exist_ok=True)
	for f in (prelude, slow_orbit, night_side, long_coast):
		if a.track and f.__name__ not in a.track: continue
		x = ends (level (f (), .1)); mp3 (x, f.__name__ + '.mp3', '-b:a', '160k'); mp3 (flt (x.mean (0)[None], 420, o=2) * .7, f.__name__ + '_far.mp3', '-b:a', '64k'); print (f.__name__, '%.0f s' % (x.shape[1] / SR), 'peak %.2f' % np.abs (x).max ())
	if not a.track: mp3 (np.stack ([chime ()]), 'chime.flac')
