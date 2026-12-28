// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The pilot's head on its spring (HeadSpring.h)

#include "HeadSpring.h"
#include "Rumble.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>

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
	// the head held under a constant force and tremble
	HeadSpring Held (const Vector &f, double secs, double fps = 60.0)
	{
		HeadSpring h;
		h.Step (1.0 / fps, Vector (0, G, 0), Vector ());
		for (int i = 0; i < secs * fps; i++) h.Step (1.0 / fps, f, Vector ());
		return h;
	}
}

TEST_CASE ("The head rests in the seat and in weightlessness", "[Head]")
{
	CHECK (Held (Vector (0, G, 0), 5).Pos ().length () < 1e-6);
	CHECK (Held (Vector (0, 0, 0), 15).Pos ().length () < 1e-4);
	// going weightless: a little up, no jerk
	HeadSpring h = Held (Vector (0, G, 0), 5);
	double up = 0;
	for (int i = 0; i < 600; i++) h.Step (1 / 60.0, Vector (), Vector ()), up = std::max (up, h.Pos ().y);
	CHECK (up > 0.01); CHECK (up < 0.045);
}

TEST_CASE ("High g: sunk by some centimetres, never past the limit", "[Head]")
{
	const Vector p3 (Held (Vector (0, 3 * G, 0), 3).Pos ()), p5 (Held (Vector (0, 5 * G, 0), 3).Pos ()), p9 (Held (Vector (0, 9 * G, 0), 3).Pos ());
	INFO (p3.y << " " << p5.y << " " << p9.y);
	CHECK (p3.y < -0.03); CHECK (p5.y < -0.04); CHECK (p5.y < p3.y);
	CHECK (p9.y >= -HeadSpring::LIMIT.y);
	CHECK (Held (Vector (0, 5 * G, 0), 3).Turn ().x > 0.3 * DEG);     // (the chin down)
	CHECK (Held (Vector (0, 5 * G, 0), 3).Turn ().x < 1.5 * DEG);
	CHECK (Held (Vector (0, G, 2 * G), 3).Pos ().z < -0.015);          // (thrust: back)
	CHECK (Held (Vector (0, G, -2 * G), 3).Pos ().z > 0.015);          // (braking: into the straps)
	// a crash's blow
	HeadSpring h = Held (Vector (0, G, 0), 1);
	for (int i = 0; i < 120; i++) {
		h.Step (1 / 60.0, i < 2 ? Vector (300, 800, -900) : Vector (0, G, 0), Vector (i < 2 ? 200 : 0, 0, 0));
		for (int k = 0; k < 3; k++) CHECK (std::fabs (h.Pos ().data[k]) <= HeadSpring::LIMIT.data[k]);
		CHECK (h.Turn ().length () < 3 * DEG);
	}
}

TEST_CASE ("A touchdown: a short dip, and back", "[Head]")
{
	HeadSpring h = Held (Vector (0, G, 0), 1);
	double first = 0, late = 0, px = 0;
	for (int i = 0; i < 150; i++) { // (a hard touchdown: 2.6 m/s stopped in 0.12 s)
		h.Step (1 / 60.0, Vector (0, i < 7 ? G + 22 : G, 0), Vector ());
		if (i < 20) first = std::max (first, h.Pos ().length ());
		if (i >= 110) late = std::max (late, h.Pos ().length ());
		px = std::max (px, std::fabs (h.Pos ().y / 0.7 - h.Turn ().x) * 1247);
	}
	INFO (first << " m, " << px << " px");
	CHECK (first > 0.003);
	CHECK (px < 12);
	CHECK (late < 0.15 * first);
}

TEST_CASE ("The engines' start and the brakes are felt more than a touchdown", "[Head]")
{
	HeadSpring h = Held (Vector (0, G, 0), 1);
	for (int i = 0; i < 30; i++) h.Step (1 / 60.0, Vector (0, G, 0.5 * G), Vector ());
	CHECK (h.Pos ().z < -0.006);
}

TEST_CASE ("The head moves alike at 30, 60 and 120 frames a second", "[Head]")
{
	const Rumble r = Run (Stalled (), 60, 10);
	auto fly = [&](double fps) {
		HeadSpring h;
		for (int i = 1; i <= (int)std::lround (2 * fps); i++) {
			const double t = 1010 + i / fps;
			h.Step (1 / fps, Vector (0, i > fps ? 3 * G : G, 0), Vector (), [&](double s, Vector &a, Vector &al) { const Rumble::Motion m = r.At (t + s); a = m.a, al = m.tha; });
		}
		return h.Pos ();
	};
	const Vector a (fly (30)), b (fly (60)), c (fly (120));
	CHECK ((a - b).length () < 2e-4);
	CHECK ((c - b).length () < 2e-4);
}

TEST_CASE ("The instruments stay readable: pixels at 1440 lines, 0.7 m away", "[Head]")
{
	auto shake = [](const Rumble &r, double g, double &rms, double &peak) { // (g: held at)
		const Vector EYE (0, 1.16, 5.7);
		HeadSpring h = Held (Vector (0, g * G, 0), 5);
		const double sunk = h.Pos ().y / 0.7 - h.Turn ().x;
		double s = 0;
		peak = 0;
		const double PX = 1440 / (2 * std::tan (30 * DEG));
		for (int i = 1; i <= 60 * 60; i++) {
			const double t = 1010 + i / 60.0;
			h.Step (1 / 60.0, Vector (0, g * G, 0), Vector (), [&](double u, Vector &a, Vector &al) { const Rumble::Motion m = r.At (t + u); a = m.a + crossp (m.tha, EYE), al = m.tha; });
			const Vector p (h.Pos ()), w (h.Turn ());
			const double y = (p.y / 0.7 - w.x - sunk) * PX, x = (p.x / 0.7 + w.y) * PX, d = std::hypot (x, y);
			s += d * d, peak = std::max (peak, d);
		}
		rms = std::sqrt (s / 3600);
	};
	double rms, peak;
	shake (Run (Entry (2800, 20), 60, 10), 2.1, rms, peak);
	WARN ("re-entry peak: " << rms << " px rms, " << peak << " at most");
	CHECK (rms > 2.2); CHECK (rms < 3.2); CHECK (peak > 8); CHECK (peak < 17);
	shake (Run (Stalled (), 60, 10), 1.0, rms, peak);
	WARN ("deep stall: " << rms << " px rms, " << peak << " at most");
	CHECK (rms > 2.2); CHECK (rms < 3.2); CHECK (peak < 12);
}

TEST_CASE ("Back to rest at time acceleration", "[Head]")
{
	HeadSpring h = Held (Vector (0, 5 * G, 0), 2);
	h.Relax (0.5);
	CHECK (h.Pos ().length () < 0.001);
}
