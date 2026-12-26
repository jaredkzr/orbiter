// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "CrashFire.h"
#include "Fireball.h"
#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
	bool FireLog ()
	{
		static const bool on = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
		return on;
	}
}

void CrashFires::Add (OBJHANDLE hp, const VECTOR3 &gpos, const VECTOR3 &dir, double speed, double M, double Mp, double R,
	double t0, double start, double tw, bool onWater)
{
	Fire f;
	f.hp = hp;
	oapiGlobalToEqu (hp, gpos, &f.lng, &f.lat, &f.rad);
	f.M = M, f.Mp = Mp, f.R = R, f.t0 = t0, f.start = start, f.tw = tw, f.onWater = onWater;
	f.seed = (uint32_t)(std::fabs (f.lng * 1e7) + std::fabs (f.lat * 3e7)) ^ 0x9e3779b9u;
	// the spill: about half the fireball's radius across, drawn out along
	// the path by the speed it crashed at (fuel thrown on with the wreck)
	f.width = 0.5 * R;
	f.half = 0.5 * R * (1.0 + std::min (speed / 40.0, 1.5));
	VECTOR3 c, up, east, north;
	Frame (f, c, up, east, north);
	VECTOR3 h = dir - up * dotp (dir, up);
	double lh = length (h);
	if (lh > 1e-6) {
		f.dirE = dotp (h, east) / lh, f.dirN = dotp (h, north) / lh;
		// (from where it ignited on along the path: the fuel thrown ahead)
		VECTOR3 cc = gpos + (h / lh) * (0.6 * (f.half - f.width));
		oapiGlobalToEqu (hp, cc, &f.lng, &f.lat, &f.rad);
	} else f.dirE = 1.0, f.dirN = 0.0, f.half = f.width;
	// where the fuel lies deepest it burns on, pool by pool
	f.tb = std::clamp (9.0 * tw, 15.0, 110.0);
	auto H = [&](int k) { double x = std::sin (12.9898 * k + 0.731 * (f.seed % 1009)) * 43758.5453; return x - std::floor (x); };
	static const double until[4] = { 1.0, 0.74, 0.52, 0.36 };
	for (int i = 0; i < 4; i++) {
		double a = 6.2831853 * (0.25 * i + 0.2 * H (60 + i)), r = i ? 0.45 + 0.35 * H (70 + i) : 0.15;
		f.pool[i] = { r * std::cos (a), r * std::sin (a), 0.42 - 0.04 * i + 0.12 * H (80 + i), until[i] * f.tb };
	}
	f.id = 0x40000000u + ++nextId;
	fires.push_back (f);
	if (FireLog ()) oapiWriteLogV ("VulkanClient: crash fire at t %.2f: M %.0f kg, R %.1f m, %.0f x %.0f m, flames from +%.2f s for t_w %.1f s (%s)",
		t0, M, R, 2.0 * f.half, 2.0 * f.width, start, tw, onWater ? "fuel slick on the water" : "on the ground");
}

void CrashFires::Strength (const Fire &f, double t, double &flames, double &smoke)
{
	// flames: rising as the fireball lifts off the spill, burning down a
	// little over t_w, then to its last pools and those out one by one;
	// smoke: as they burn, then a smoulder thinning over a minute
	double in = std::clamp ((t - f.start) / 0.4, 0.0, 1.0);
	double tw = f.tw;
	if (t < tw) flames = in * (1.0 - 0.3 * std::max (t, 0.0) / tw);
	else {
		double x = std::clamp ((t - tw) / std::max (f.tb - tw, 1.0), 0.0, 1.0);
		flames = in * (0.4 * std::exp (-(t - tw) / (0.6 * tw)) + 0.3 * std::pow (1.0 - x, 0.8));
	}
	smoke = in * (t < tw ? 1.0 : std::max (std::exp (-(t - tw) / 25.0), std::min (1.0, 2.2 * flames)));
}

void CrashFires::Frame (const Fire &f, VECTOR3 &c, VECTOR3 &up, VECTOR3 &east, VECTOR3 &north)
{
	VECTOR3 pp, pe, pn;
	oapiEquToGlobal (f.hp, f.lng, f.lat, f.rad, &c);
	oapiGetGlobalPos (f.hp, &pp);
	up = unit (c - pp);
	oapiEquToGlobal (f.hp, f.lng + 1e-6, f.lat, f.rad, &pe);
	oapiEquToGlobal (f.hp, f.lng, f.lat + 1e-6, f.rad, &pn);
	east = pe - c, east = unit (east - up * dotp (east, up));
	north = pn - c, north = unit (north - up * dotp (north, up));
}

void CrashFires::Update (Scene *scene)
{
	ParticleSystem *sys = scene->Particles ();
	double simt = oapiGetSimTime ();
	static bool warm = false;
	if (!warm) warm = true, CrashBlasts::Warm (scene); // (its textures: not made at a crash)
	if (FireLog () && !fires.empty ()) {
		static double last = 0.0;
		if (std::fabs (simt - last) > 0.2) last = simt, oapiWriteLogV ("VulkanClient: display exposure %.4g, a fire's gain %.4g (%.3g together)",
			scene->displayExposure, FireballRenderer::NightGain (scene->displayExposure), scene->displayExposure * FireballRenderer::NightGain (scene->displayExposure));
	}
	blasts.Update (scene);
	strikes.Update (scene);
	for (auto it = fires.begin(); it != fires.end(); ) {
		Fire &f = *it;
		double t = simt - f.t0;
		double fl, sm;
		Strength (f, t, fl, sm);
		// (gone: its smoke thinned out; or the time is before it - the replay)
		if (t < -1.0 || (t > f.tb && sm < 0.04)) {
			if (FireLog ()) oapiWriteLogV ("VulkanClient: crash fire of t %.2f gone at +%.1f s", f.t0, t);
			if (sys) for (Ring *r : { &f.flames, &f.stem, &f.embers }) if (r->sys == sys) sys->Release (*r);
			if (FireballRenderer *fr = scene->Fireballs ()) fr->ReleaseColumn (f.id);
			it = fires.erase (it);
			continue;
		}
		++it;
		if (FireLog ()) {
			if (!f.logged && t >= f.start) f.logged = true, oapiWriteLogV ("VulkanClient: stage crash fire at +%.2f s: flames", t);
			if (!f.loggedOut && t >= f.tb) f.loggedOut = true, oapiWriteLogV ("VulkanClient: stage crash fire at +%.2f s: flames out (smoulder)", t);
		}
		f.strength = fl, f.smoke = sm;
		{
			VECTOR3 c, up, east, north;
			Frame (f, c, up, east, north);
			FireballRenderer *fr = scene->Fireballs ();
			f.volume = fr && t >= f.start && fr->WantsColumn (f.id, f.width, length (c - scene->CameraPos ()));
		}
		double dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
		if (!sys || !sys->enabled || dt <= 0.0 || t < f.start) continue;
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		if (length (c - scene->CameraPos ()) > 50e3) continue; // (too far to see; it burns on)
		VECTOR3 ax = east * f.dirE + north * f.dirN, ay = crossp (up, ax);
		VECTOR3 gv = oapiGetGroundVector (f.hp, f.lng, f.lat, 3);
		double D = sys->density, sz = std::pow (D, -1.0 / 3.0);
		std::mt19937 rng (f.seed ^ (uint32_t)(simt * 1000.0));
		std::uniform_real_distribution<double> U (0.0, 1.0);
		double shrunk = std::clamp ((t - f.tw) / f.tw, 0.0, 1.0); // (the whole spill's fire down to its pools)
		auto spot = [&](double k) { // (a point of what burns of the spill, within k of it)
			if (U (rng) < shrunk) {
				int q = 0;
				for (int i = 3; i > 0; i--) if (t < 0.85 * f.pool[i].end && U (rng) < 0.33) { q = i; break; }
				double r = k * f.pool[q].r * f.width * std::sqrt (U (rng)), a = 6.2831853 * U (rng);
				return c + ax * (f.pool[q].x * f.half + r * std::cos (a)) + ay * (f.pool[q].y * f.width + r * std::sin (a));
			}
			double r = k * std::sqrt (U (rng)), a = 6.2831853 * U (rng);
			return c + ax * (r * f.half * std::cos (a)) + ay * (r * f.width * std::sin (a));
		};
		// its flames: a few seats that burn high, wandering a little and
		// flaring, and low flames between them (all of one size and spread
		// evenly they were a row of candles)
		if (fl > 0.01) {
			if (!f.flames.tex) f.flames.tex = scene->FireballTexture (4), f.flames.emissive = true;
			double s0 = std::clamp (0.17 * f.R, 1.5, 9.0);
			double rate = std::clamp (7.0 * f.R, 20.0, 500.0) * D;
			f.flames.accum += rate * (0.3 + 0.7 * fl) * (1.0 - 0.75 * shrunk) * dt;
			uint32_t n = (uint32_t)f.flames.accum;
			f.flames.accum -= n;
			const int SEATS = 5, K = 16; // (emissions of a step)
			auto H = [&](int k) { double x = std::sin (12.9898 * k + 0.731 * (f.seed % 1009)) * 43758.5453; return x - std::floor (x); }; // (the seat's own numbers)
			if (n && sys->Reserve (f.flames, rate, 1.3, ParticleSystem::Class::Fire, 0.0, f.flames.tex, true)) {
				for (int k = 0; k < K && n; k++) {
					uint32_t m = (n + (K - 1 - k)) / (K - k);
					n -= m;
					if (!m) continue;
					ParticleSystem::Emission e{};
					VECTOR3 at;
					double h; // (its height, of the highest)
					if (U (rng) < 0.62 * (1.0 - shrunk)) {
						int q = std::min ((int)(SEATS * U (rng) * (0.6 + 0.4 * U (rng))), SEATS - 1); // (the first ones the most)
						double w = 0.45 + 0.55 * H (3 * q), r = 0.75 * std::sqrt (H (3 * q + 1)), a = 6.2831853 * H (3 * q + 2);
						double flare = 0.75 + 0.25 * std::sin (t * (2.1 + 1.7 * H (q + 40)) + 9.0 * H (q + 50)) + 0.15 * std::sin (7.3 * t + q);
						double g = 0.11 * (U (rng) + U (rng) - U (rng) - U (rng)), g2 = 0.16 * (U (rng) + U (rng) - U (rng) - U (rng));
						at = c + ax * (f.half * (r * std::cos (a) + g * w)) + ay * (f.width * (r * std::sin (a) + g2 * w));
						h = w * flare * (1.0 - 1.3 * std::hypot (g, g2));
					} else at = spot (1.0), h = 0.22 + 0.25 * U (rng) * U (rng);
					h = std::max (h, 0.15);
					double s = s0 * (0.45 + 0.75 * h) * (0.6 + 0.6 * U (rng));
					e.p1 = at + up * (0.35 * s + 0.5 * s0 * h * U (rng) * U (rng)), e.p0 = e.p1 - gv * dt;
					e.vel = gv, e.dir = -up, e.dt = dt;
					e.v0 = 1.5 + 2.4 * s0 * h * (0.4 + 0.6 * fl), e.spread = 0.6 + 0.12 * e.v0;
					e.lifetime = (0.45 + 0.55 * h) * (0.7 + 0.5 * U (rng)) * (0.6 + 0.4 * fl);
					e.size = 0.85 * s * sz * (0.5 + 0.5 * fl), e.growth = 0.8 * s * sz;
					e.alpha = 0.07 + 0.2 * fl, e.slowdown = 0.5;
					e.emissive = true, e.ramp = true, e.erode = true;
					e.streak = (float)(0.05 + 0.13 * U (rng)); // (drawn along its rise)
					e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.72f, e.albedo[2] = 0.38f;
					e.cls = ParticleSystem::Class::Fire;
					sys->Emit (f.flames, e, m);
				}
			}
		}
		// embers: glowing bits carried up over it, more as its flames die
		// down, until the last pool is out
		if (t > f.tw - 6.0 && t < f.tb) {
			if (!f.embers.tex) f.embers.tex = scene->SparkTexture (), f.embers.emissive = true;
			double k = std::clamp ((t - (f.tw - 6.0)) / 4.0, 0.0, 1.0) * std::clamp (fl / 0.35, 0.0, 1.0);
			double rate = std::clamp (1.6 * f.R, 12.0, 70.0) * D;
			f.embers.accum += rate * k * dt;
			uint32_t n = (uint32_t)f.embers.accum;
			f.embers.accum -= n;
			if (n && sys->Reserve (f.embers, rate, 2.5, ParticleSystem::Class::Spark, 0.0, f.embers.tex, true)) {
				const int K = 4;
				for (int k2 = 0; k2 < K && n; k2++) {
					uint32_t m = (n + (K - 1 - k2)) / (K - k2);
					n -= m;
					if (!m) continue;
					ParticleSystem::Emission e{};
					e.p1 = spot (1.0) + up * 0.5, e.p0 = e.p1 - gv * dt;
					e.vel = gv, e.dir = -up, e.dt = dt;
					e.v0 = 5.0, e.spread = 2.0;
					e.lifetime = 3.0;
					e.size = 0.05 * sz, e.growth = 0.0;
					e.alpha = 0.5, e.slowdown = 0.6;
					e.emissive = true, e.ramp = true, e.spherical = true, e.speck = true; // (a pixel at least: seen from afar)
					e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.5f, e.albedo[2] = 0.08f;
					e.streak = 0.04f, e.floats = true;
					e.cls = ParticleSystem::Class::Spark;
					sys->Emit (f.embers, e, m);
				}
			}
		}
		// its smoke: a black stem rising from it (burning fuel smokes black,
		// on the water too), thinning as it smoulders and lightening to grey
		// (drawn as a volume: CollectColumns)
		if (sm > 0.03 && !f.volume) {
			if (!f.stem.tex) f.stem.tex = sys->SmokeTexture ();
			// (from about its middle, overlapping: one stem - puffs from all over
			// it rose as a scatter of balls; phase 5: a few more, from a
			// third of it, so that the column is one column from the spill up)
			double Rc = std::clamp (0.25 * f.R, 2.5, 25.0);
			double rate = 14.0 * D;
			f.stem.accum += rate * dt;
			uint32_t n = (uint32_t)f.stem.accum;
			f.stem.accum -= n;
			if (n && sys->Reserve (f.stem, rate, 30.0, ParticleSystem::Class::WreckSmoke, 0.0, f.stem.tex, false)) {
				ParticleSystem::Emission e{};
				e.p1 = spot (0.35) + up * (0.5 * Rc + 0.22 * f.R * fl), e.p0 = e.p1 - gv * dt;
				e.vel = gv, e.dir = -up, e.dt = dt;
				e.v0 = 2.5 + 2.5 * fl, e.spread = 1.0;
				e.lifetime = 30.0;
				e.size = Rc * sz, e.growth = (0.12 * Rc + 0.6) * sz;
				e.alpha = 0.6 * sm, e.slowdown = 0.4;
				e.tinted = true, e.volumetric = true;
				float alb = (float)(0.08 + 0.2 * (1.0 - std::min (1.0, fl / 0.7))); // (grey as it smoulders)
				e.albedo[0] = e.albedo[1] = e.albedo[2] = alb;
				e.cls = ParticleSystem::Class::WreckSmoke;
				sys->Emit (f.stem, e, n);
			}
		}
	}
}

void CrashFires::CollectLights (Scene *scene, std::vector<LightSource> &lights)
{
	double simt = oapiGetSimTime ();
	double G = FireballRenderer::NightGain (scene->displayExposure);
	blasts.CollectLights (scene, lights);
	strikes.CollectLights (scene, lights);
	for (const Fire &f : fires) {
		if (f.strength <= 0.02) continue;
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		// (the burning spill: about the sun's light near it, flickering)
		double flick = 0.8 + 0.12 * std::sin (simt * 21.0 + f.seed % 97) * std::sin (simt * 6.7) + 0.08 * std::sin (simt * 13.3 + f.seed % 31);
		// (the fireball gone, it lights the ground about it: from the middle of its flames, further at night)
		double late = std::clamp ((simt - f.t0 - 5.0) / 4.0, 0.0, 1.0), dark = std::clamp (std::log2 (std::max ((double)scene->displayExposure, 1.0)) / 6.0, 0.0, 1.0);
		float I = (float)(std::min (1.0, f.R / 10.0) * 2.4 * f.strength * flick * G * (1.0 + 1.5 * late * dark));
		LightSource l{};
		l.pos = c + up * ((0.15 + 0.3 * late) * f.R), l.dir = _V(0, 0, 1);
		l.col[0] = I, l.col[1] = 0.5f * I, l.col[2] = 0.17f * I;
		l.range = std::max (4.0 * f.R * std::min (1.0, 0.4 + f.strength), 30.0);
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 1.0 / std::max (l.range * l.range * (0.01 + 0.025 * late * dark), 1.0);
		// (a small source radius: soft shadows near it; the spill's size made
		// its RT shadow rays incoherent over the sea in its range for its whole
		// t_w, rtl trace +2-3 ms)
		l.radius = std::min (0.1 * f.width, 2.0);
		l.spot = false;
		// (its smoke drawn over it by the wind glows from below: at night it was a black bank)
		l.smoke = (float)(1.0 + 4.0 * std::clamp (std::log2 (std::max ((double)scene->displayExposure, 1.0)) / 14.0, 0.0, 1.0));
		l.owner = 0;
		l.shadowOfs = 0.0;
		lights.push_back (l);
	}
}

double CrashFires::Below (const VECTOR3 &gpos, double reach, VECTOR3 &at, double &size) const
{
	double best = 0.0;
	for (const Fire &f : fires) {
		if (f.strength <= 0.02) continue;
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		double d = length (gpos - c), I = 7.0 * f.strength;
		if (d > reach + f.R || I <= best) continue;
		best = I, at = c + up * (0.2 * f.R), size = std::sqrt (f.half * f.width);
	}
	return best;
}

VECTOR3 CrashFires::Wind (OBJHANDLE hp, const VECTOR3 &gpos)
{
	Fire f;
	f.hp = hp;
	oapiGlobalToEqu (hp, gpos, &f.lng, &f.lat, &f.rad);
	VECTOR3 c, up, east, north, w = oapiGetModelWind (hp, f.lng, f.lat, 60.0);
	Frame (f, c, up, east, north);
	return east * w.x + north * w.z;
}

bool CrashFires::Covers (const VECTOR3 &gpos, double reach) const
{
	for (const Fire &f : fires) {
		if (oapiGetSimTime () - f.t0 >= f.start && (!f.volume || f.smoke < 0.1)) continue; // (its column about to rise, too)
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		if (length (gpos - c) < 1.3 * f.half + reach) return true;
	}
	return false;
}

void CrashFires::CollectColumns (Scene *scene, FireballRenderer &fr)
{
	if (fr.frame == columnsFrame) return;
	columnsFrame = fr.frame;
	double simt = oapiGetSimTime ();
	for (const Fire &f : fires) {
		if (!f.volume) continue;
		FireballRenderer::Column q;
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		q.owner = f.id, q.seed = f.seed;
		q.centre = scene->ViewPos (c), q.up = scene->ViewDir (up);
		q.axis = scene->ViewDir (east * f.dirE + north * f.dirN);
		q.wind = scene->ViewDir (Wind (f.hp, c));
		q.half = f.half, q.width = f.width;
		q.t = simt - f.t0, q.start = f.start, q.tw = f.tw, q.tb = f.tb;
		double r = oapiGetSize (f.hp);
		q.g = GGRAV * oapiGetMass (f.hp) / (r * r);
		q.flames = f.strength;
		// (its smoulder thinning, its last pool out)
		// (while the fireball stands on the spill it is the fire there: the column comes in as it lifts off)
		q.fade = std::clamp ((f.smoke - 0.04) / 0.25, 0.0, 1.0) * std::clamp ((q.t - 3.4) / 2.0, 0.0, 1.0);
		for (int i = 0; i < 4; i++) q.pool[i] = { f.pool[i].x, f.pool[i].y, f.pool[i].r, f.pool[i].end };
		fr.AddColumn (q);
	}
}

void CrashFires::CollectHeat (Scene *scene, PlumeRenderer &pr)
{
	if (FireballRenderer *fr = scene->Fireballs ()) CollectColumns (scene, *fr); // (the wreck gone, no piece asked for them)
	// the air over the burning spill shimmers: a dome of hot air over it
	// and a column rising 1.5 R from it while its flames burn (fading with
	// them; the fireball's own heat: VDebris::CollectHeat)
	double simt = oapiGetSimTime ();
	for (const Fire &f : fires) {
		if (f.strength <= 0.02) continue;
		VECTOR3 c, up, east, north;
		Frame (f, c, up, east, north);
		if (length (c - scene->CameraPos ()) > 5e3) continue;
		PlumeRenderer::HeatSource h;
		h.pos = scene->ViewPos (c + up * (0.1 * f.R));
		h.up = scene->ViewDir (up);
		h.r = std::max (0.5 * f.R, 3.0);
		h.heat = 0.5 * f.strength;
		h.column = 1.5 * f.R;
		h.columnHeat = 0.7 * f.strength;
		h.drift = 6.0 * (simt - f.t0) / h.r;
		pr.AddHeat (h);
	}
}

void CrashFires::DrawParticles (Scene *scene)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys) return;
	double simt = oapiGetSimTime ();
	blasts.DrawParticles (scene);
	strikes.DrawParticles (scene);
	for (const Fire &f : fires)
		for (const Ring *r : { &f.stem, &f.flames, &f.embers })
			if (r->sys == sys && simt - r->lastEmit < 1.5 * r->life + 0.1)
				sys->Draw (*r, r->tex, r->emissive, scene->FrameSet ());
}

void CrashFires::Release (ParticleSystem *sys)
{
	blasts.Release (sys);
	strikes.Release (sys);
	for (Fire &f : fires)
		for (Ring *r : { &f.flames, &f.stem, &f.embers })
			if (sys && r->sys == sys) sys->Release (*r);
	fires.clear ();
}
