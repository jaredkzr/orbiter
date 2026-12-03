// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panes19] Shape mode's flat panes (Src/Orbiter/Creator/ShapePanes.h, design 19, 7.1): the pure maths of
// a pane's orthographic projection (no Orbiter, no drawing):
// - ToScreen and ToWorld undo each other, in every pane, near and far from the origin;
// - a fit puts a part's box inside the pane with a 10 % margin on every side, as large as that allows,
//   centred; a flat box (a plate seen edge on) still fits by its other side;
// - a zoom at the cursor keeps the point under it where it is.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/ShapePanes.h"
#include <cmath>

using namespace creator;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE ("ToScreen and ToWorld are inverse", "[panes]")
{
	panes::Ortho o;
	o.origin = ImVec2 (640.5f, 312.25f);
	o.ppm = 54.0f;
	const double pts[][2] = { { 0, 0 }, { 1.25, -0.4 }, { -11.0, 3.3 }, { 0.001, 0.002 }, { 17.8, -5.6 } };
	for (const auto &p : pts) {
		ImVec2 s = o.ToScreen (p[0], p[1]);
		double a, b;
		o.ToWorld (s, a, b);
		CHECK_THAT (a, WithinAbs (p[0], 1e-4));
		CHECK_THAT (b, WithinAbs (p[1], 1e-4));
		// and the other way: a screen point to the world and back
		ImVec2 q (s.x + 13.5f, s.y - 7.25f);
		o.ToWorld (q, a, b);
		ImVec2 r = o.ToScreen (a, b);
		CHECK_THAT (r.x, WithinAbs (q.x, 1e-3));
		CHECK_THAT (r.y, WithinAbs (q.y, 1e-3));
	}
	// a metre is ppm pixels; up the pane is +b, and +a runs to the left (the nose left in Side and Top,
	// the ship seen from in front in Front and Section)
	ImVec2 s0 = o.ToScreen (0, 0), s1 = o.ToScreen (1, 0), s2 = o.ToScreen (0, 1);
	CHECK_THAT (s0.x - s1.x, WithinAbs (54.0, 1e-3));
	CHECK_THAT (s0.y - s2.y, WithinAbs (54.0, 1e-3));
	CHECK (s0.x == o.origin.x);
	CHECK (s0.y == o.origin.y);
}

TEST_CASE ("fit puts the part's box inside the pane with 10 % margin", "[panes]")
{
	struct Case { ImVec2 p0, p1; double a0, b0, a1, b1; };
	const Case cases[] = {
		{ ImVec2 (12, 150), ImVec2 (1050, 560), -1.5, -1.2, 14.2, 1.4 },   // (a long fuselage in Side: its length decides)
		{ ImVec2 (1060, 150), ImVec2 (1560, 650), -1.3, -1.25, 1.3, 1.05 }, // (a section: its height decides)
		{ ImVec2 (0, 0), ImVec2 (400, 300), 2.0, -0.01, 2.0, 0.01 },        // (no width at all: its height decides)
		{ ImVec2 (100, 100), ImVec2 (500, 900), -3.0, 0.0, 5.0, 0.0 },      // (a plate edge on: no height)
	};
	for (const Case &c : cases) {
		panes::Ortho o = panes::Fit (c.p0, c.p1, c.a0, c.b0, c.a1, c.b1);
		REQUIRE (std::isfinite (o.ppm));
		REQUIRE (o.ppm > 0);
		float w = c.p1.x - c.p0.x, h = c.p1.y - c.p0.y;
		// the box's corners on the screen
		ImVec2 A = o.ToScreen (c.a0, c.b0), B = o.ToScreen (c.a1, c.b1);
		float x0 = std::min (A.x, B.x), x1 = std::max (A.x, B.x), y0 = std::min (A.y, B.y), y1 = std::max (A.y, B.y);
		// inside, with a tenth of the pane free on every side
		const float eps = 0.01f;
		CHECK (x0 >= c.p0.x + 0.1f * w - eps);
		CHECK (x1 <= c.p1.x - 0.1f * w + eps);
		CHECK (y0 >= c.p0.y + 0.1f * h - eps);
		CHECK (y1 <= c.p1.y - 0.1f * h + eps);
		// as large as that allows: it spans 80 % of the pane one way
		bool wide = std::fabs ((x1 - x0) - 0.8f * w) < 0.5f, tall = std::fabs ((y1 - y0) - 0.8f * h) < 0.5f;
		CHECK ((wide || tall));
		// centred
		CHECK_THAT ((x0 + x1) * 0.5, WithinAbs ((c.p0.x + c.p1.x) * 0.5, 0.01));
		CHECK_THAT ((y0 + y1) * 0.5, WithinAbs ((c.p0.y + c.p1.y) * 0.5, 0.01));
	}
}

TEST_CASE ("a zoom at the cursor keeps the point under it", "[panes]")
{
	panes::Ortho o;
	o.origin = ImVec2 (500, 300);
	o.ppm = 40;
	ImVec2 at (713.0f, 122.0f);
	double a0, b0;
	o.ToWorld (at, a0, b0);
	panes::ZoomAt (o, at, 1.25f);
	CHECK_THAT (o.ppm, WithinRel (50.0, 1e-6));
	double a1, b1;
	o.ToWorld (at, a1, b1);
	CHECK_THAT (a1, WithinAbs (a0, 1e-4));
	CHECK_THAT (b1, WithinAbs (b0, 1e-4));
}
