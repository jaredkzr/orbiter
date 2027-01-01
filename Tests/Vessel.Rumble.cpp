// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The tremble of a vessel in the air (Rumble.h)

#include "Rumble.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <cmath>

using Catch::Approx;

namespace {
	const double G = 9.81, DEG = 3.14159265358979 / 180.0;

	Rumble::Air Stalled () // a glider of 20 t, 1 g, both wings stalled
	{
		Rumble::Air a;
		a.mass = 20e3, a.size = 10, a.wing = 90, a.q = 2200, a.mach = 0.25;
		a.sep[0] = 1.0, a.sep[1] = 0.8;
		return a;
	}
	Rumble::Air Entry (double q, double mach)
	{
		Rumble::Air a;
		a.mass = 20e3, a.size = 10, a.wing = 90, a.q = q, a.mach = mach;
		return a;
	}
	Rumble Run (const Rumble::Air &a, double fps, double secs, bool on = true, double warp = 1.0)
	{
		Rumble r;
		r.Seed (12345);
		for (int i = 1; i <= (int)std::lround (secs * fps); i++) r.Step (a, on, warp, 1000.0 + i / fps, 1.0 / fps);
		return r;
	}
	double Rms (const Rumble &r, double t0) // of the hull's displacement [mm]
	{
		double s = 0.0;
		for (int i = 0; i < 6000; i++) s += r.At (t0 + i * 0.01).d.length2 ();
		return std::sqrt (s / 6000) * 1e3;
	}
}

TEST_CASE ("The tremble is slight, zero on average and stays about its place", "[Rumble]")
{
	const Rumble r = Run (Stalled (), 60, 10);
	REQUIRE (r.Active ());
	Vector sum, sumth;
	double thmax = 0, dmax = 0;
	const int N = 600 * 200; // ten minutes
	for (int i = 0; i < N; i++) {
		const Rumble::Motion m = r.At (1010.0 + i * 0.005);
		sum += m.d, sumth += m.th;
		thmax = std::max (thmax, m.th.length () / DEG), dmax = std::max (dmax, m.d.length ());
	}
	INFO ("peak " << thmax << " deg, " << dmax << " m; mean " << sum.length () / N << " m, " << sumth.length () / N / DEG << " deg");
	CHECK (thmax > 0.2); CHECK (thmax < 1.0);
	CHECK (dmax > 0.002); CHECK (dmax < 0.01);
	CHECK (sum.length () / N < 0.01 * dmax);
	CHECK (sumth.length () / N < 0.01 * thmax * DEG);
}

TEST_CASE ("Its rate and acceleration belong to its motion", "[Rumble]")
{
	const Rumble r = Run (Stalled (), 60, 10);
	const double h = 1e-4;
	for (double t = 1010.0; t < 1012.0; t += 0.0371) {
		const Rumble::Motion a = r.At (t - h), b = r.At (t), c = r.At (t + h);
		const Vector v ((c.d - a.d) / (2 * h)), acc ((c.v - a.v) / (2 * h)), w ((c.th - a.th) / (2 * h));
		CHECK ((v - b.v).length () < 0.005);
		CHECK ((acc - b.a).length () < 0.4);
		CHECK ((w - b.thv).length () < 0.002);
	}
}

TEST_CASE ("The same at 60 and 120 frames a second; at 30 as strong, without what cannot be shown", "[Rumble]")
{
	const Rumble a = Run (Stalled (), 30, 10), b = Run (Stalled (), 60, 10), c = Run (Stalled (), 120, 10);
	for (double t = 1010.0; t < 1011.0; t += 0.01) {
		CHECK ((c.At (t).d - b.At (t).d).length () < 1e-5);
		CHECK ((c.At (t).th - b.At (t).th).length () < 1e-5);
	}
	CHECK (Rms (a, 1010) == Approx (Rms (b, 1010)).epsilon (0.1));
	// how often it turns about in a second: twice its frequency
	auto pace = [](const Rumble &r) {
		int n = 0;
		for (double t = 1010.0; t < 1040.0; t += 0.002) if (r.At (t).v.y * r.At (t + 0.002).v.y < 0.0) n++;
		return n / 60.0;
	};
	INFO (pace (a) << " Hz at 30, " << pace (b) << " Hz at 60");
	CHECK (pace (b) > 9.0); CHECK (pace (b) < 14.0);
	CHECK (pace (a) < 10.5);
}

TEST_CASE ("A flight computer's warning: a share of the stall's buffet, no wing drop, not on top of a stall", "[Rumble]")
{
	Rumble::Air calm = Stalled ();
	calm.sep[0] = calm.sep[1] = 0.0;
	CHECK_FALSE (Run (calm, 60, 10).Active ());
	Rumble::Air warn = calm;
	warn.limit = 0.4;
	Rumble::Air full = Stalled ();
	full.sep[1] = 1.0;
	const Rumble w = Run (warn, 60, 10), f = Run (full, 60, 10);
	CHECK (Rms (w, 1010) == Approx (0.4 * Rms (f, 1010)).epsilon (0.1));
	double thw = 0, thf = 0;
	for (double t = 1010.0; t < 1030.0; t += 0.005) thw = std::max (thw, std::fabs (w.At (t).th.z)), thf = std::max (thf, std::fabs (f.At (t).th.z));
	CHECK (thw < 0.2 * thf);
	full.limit = 0.4;
	CHECK (Rms (Run (full, 60, 10), 1010) == Approx (Rms (f, 1010)));
}

TEST_CASE ("Nothing in vacuum, on the ground, at high time acceleration or paused", "[Rumble]")
{
	CHECK_FALSE (Run (Entry (0, 25), 60, 5).Active ());
	CHECK_FALSE (Run (Stalled (), 60, 5, false).Active ());
	CHECK_FALSE (Run (Stalled (), 60, 5, true, 10.0).Active ());
	Rumble r = Run (Stalled (), 60, 10);
	const Vector d (r.At (1010.0).d);
	r.Step (Stalled (), true, 1.0, 1010.0, 0.0);
	CHECK ((r.At (1010.0).d - d).length () == 0.0);
	for (int i = 1; i < 60 * 6; i++) r.Step (Entry (0, 0.2), true, 1.0, 1010.0 + i / 60.0, 1 / 60.0); // (and fades out)
	CHECK (r.At (1016.0).d.length () < 1e-8);
}

TEST_CASE ("The re-entry: calm at 100 km, strongest at 80 to 55, gone when slow", "[Rumble]")
{
	const double at100 = Rms (Run (Entry (15, 25), 60, 10), 1010), at80 = Rms (Run (Entry (500, 25), 60, 10), 1010),
		at60 = Rms (Run (Entry (3500, 16), 60, 10), 1010), slow = Rms (Run (Entry (3500, 2), 60, 10), 1010);
	INFO (at100 << " " << at80 << " " << at60 << " " << slow);
	CHECK (at100 < 0.02);
	CHECK (at80 > 0.5);
	CHECK (at60 > at80); CHECK (at60 < 3.0);
	CHECK (slow < 0.05);
}

TEST_CASE ("The re-entry comes in gusts, with jolts 2 to 5 s apart", "[Rumble]")
{
	for (unsigned int seed : {1u, 12345u, 777u}) {
		Rumble r;
		r.Seed (seed);
		for (int i = 1; i <= 600; i++) r.Step (Entry (2800, 20), true, 1.0, 1000.0 + i / 60.0, 1 / 60.0);
		double lo = 1e9, hi = 0.0, hull = 0.0;
		Vector sum;
		for (int k = 0; k < 240; k++) { // rms of each half second
			double s = 0.0;
			for (int i = 0; i < 100; i++) {
				const Rumble::Motion m = r.At (1010.0 + k * 0.5 + i * 0.005);
				s += m.d.length2 (), sum += m.d, hull = std::max (hull, m.d.length ());
			}
			lo = std::min (lo, std::sqrt (s / 100)), hi = std::max (hi, std::sqrt (s / 100));
		}
		INFO (seed << ": " << lo * 1e3 << " to " << hi * 1e3 << " mm, hull " << hull << " m, mean " << sum.length () / 24000);
		CHECK (hi > 2.5 * lo);
		CHECK (hull > 0.004); CHECK (hull < 0.015);
		CHECK (sum.length () / 24000 < 0.02 * hull);
		// the motion's rates belong to it in the jolts too
		const double h = 1e-4;
		for (double t = 1010.0; t < 1025.0; t += 0.0371) {
			const Rumble::Motion a = r.At (t - h), b = r.At (t), c = r.At (t + h);
			CHECK (((c.v - a.v) / (2 * h) - b.a).length () < 1.0);
			CHECK (((c.d - a.d) / (2 * h) - b.v).length () < 0.01);
		}
	}
}

TEST_CASE ("Separated flow: a light buffet before the stall, full beyond", "[Rumble]")
{
	const double st = 15 * DEG, w = 4 * DEG;
	CHECK (Rumble::Separated (8 * DEG, 0.3, st, w) == 0.0);
	CHECK (Rumble::Separated (14 * DEG, 0.3, st, w) == Approx (0.18).margin (0.05));
	CHECK (Rumble::Separated (24 * DEG, 0.3, st, w) == Approx (1.0));
	CHECK (Rumble::Separated (40 * DEG, 20.0, st, w) == 0.0);        // (an entry's attitude is no stall)
	CHECK (Rumble::Separated (18 * DEG, 0.3, 1.5) == 0.0);            // (a slender wing)
	CHECK (Rumble::Separated (18 * DEG, 0.3, 8.0) > 0.3);
}
