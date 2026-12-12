// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [gizmo19] Creator mode's move and rotate gizmo (Src/Orbiter/Creator/Gizmo.h, design 19, 6.3): the
// pure maths on a camera made by hand (no Orbiter):
// - a drag along AX moves only x;
// - Ctrl's snap rounds to 0.1 m (start 0.03, a drag of 0.26: 0.3);
// - a rotate drag of a quarter turn about RZ gives 90 deg with Shift's 15 deg snap;
// and what is under the mouse (an arrow's tip, a plane's square, a ring, empty space).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/Gizmo.h"
#include <cmath>

using namespace creator;
using Catch::Matchers::WithinAbs;

namespace {
	// a camera at eye looking at the origin (the View's frame: the vessel's, here the global one)
	View Camera (const Vector &eye, const Vector &upWorld = Vector (0, 1, 0))
	{
		View v;
		Vector fwd = (Vector (0, 0, 0) - eye).unit ();
		Vector right = crossp (upWorld, fwd).unit ();
		Vector up = crossp (fwd, right);
		// (crot: camera frame -> global; its columns the camera's axes)
		v.crot = Matrix (right.x, up.x, fwd.x, right.y, up.y, fwd.y, right.z, up.z, fwd.z);
		v.vrot = Matrix (1, 0, 0, 0, 1, 0, 0, 0, 1);
		v.cpos = eye;
		v.vpos = Vector (0, 0, 0);
		v.f = 1000;
		v.c = ImVec2 (960, 540);
		return v;
	}
	ImVec2 At (const View &v, const Vector &p)
	{
		ImVec2 s;
		REQUIRE (gizmo::Project (v, p, s));
		return s;
	}
}

TEST_CASE ("a drag along AX moves only x", "[gizmo]")
{
	View v = Camera (Vector (8, 6, -10)); // (a 3/4 view)
	Vector start (0.4, -0.2, 1.5);
	ImVec2 m0 = At (v, start), m = At (v, start + Vector (1.25, 0.7, -0.3)); // (the mouse moved off the axis too)
	Vector p = gizmo::DragMove (gizmo::AX, v, start, m0, m, 0.0);
	CHECK (p.y == start.y);
	CHECK (p.z == start.z);
	CHECK (std::fabs (p.x - start.x) > 0.5);
	// and along AY, only y; in the plane XY, only x and y
	Vector q = gizmo::DragMove (gizmo::AY, v, start, m0, m, 0.0);
	CHECK (q.x == start.x);
	CHECK (q.z == start.z);
	CHECK (std::fabs (q.y - start.y) > 0.2);
	Vector r = gizmo::DragMove (gizmo::PXY, v, start, m0, m, 0.0);
	CHECK (r.z == start.z);
	CHECK (std::fabs (r.x - start.x) > 0.5);
}

TEST_CASE ("Ctrl snap rounds to 0.1 m", "[gizmo]")
{
	View v = Camera (Vector (0, 0, -10)); // (from behind: x across the screen)
	Vector start (0.03, 0, 0);
	ImVec2 m0 = At (v, start), m = At (v, start + Vector (0.26, 0, 0));
	REQUIRE_THAT (gizmo::DragMove (gizmo::AX, v, start, m0, m, 0.0).x, WithinAbs (0.29, 1e-4));
	CHECK (gizmo::SnapMove (true, false) == 0.1);
	CHECK_THAT (gizmo::DragMove (gizmo::AX, v, start, m0, m, gizmo::SnapMove (true, false)).x, WithinAbs (0.3, 1e-9));
	CHECK_THAT (gizmo::DragMove (gizmo::AX, v, start, m0, m, gizmo::SnapMove (false, true)).x, WithinAbs (0.0, 1e-9)); // (Shift: 1 m)
	CHECK (gizmo::SnapMove (false, false) == 0.0);
}

TEST_CASE ("a rotate drag of a quarter turn about RZ gives 90 deg with 15 deg snap", "[gizmo]")
{
	View v = Camera (Vector (0, 0, -10)); // (z away from the viewer: x right, y up on the screen)
	Vector o (0, 0, 0);
	ImVec2 c = At (v, o);
	// from the ring's +x side (u) a quarter turn round to its +y side (w), a little short
	ImVec2 m0 (c.x + 120, c.y), m (c.x + 6, c.y - 120);
	double raw = gizmo::DragAngle (gizmo::RZ, v, o, m0, m, 0.0);
	CHECK (raw * 180 / 3.14159265358979 > 80);
	CHECK (raw * 180 / 3.14159265358979 < 89.9);
	double a = gizmo::DragAngle (gizmo::RZ, v, o, m0, m, gizmo::SnapAngle (false, true));
	CHECK_THAT (a * 180 / 3.14159265358979, WithinAbs (90.0, 1e-9));
	// the other way: -90; Ctrl's 5 deg
	CHECK_THAT (gizmo::DragAngle (gizmo::RZ, v, o, m, m0, gizmo::SnapAngle (false, true)) * 180 / 3.14159265358979, WithinAbs (-90.0, 1e-9));
	CHECK_THAT (gizmo::SnapAngle (true, false) * 180 / 3.14159265358979, WithinAbs (5.0, 1e-9));
	// the turn it gives takes u to w: x towards y
	Vector t = gizmo::Turn (Vector (1, 0, 0), gizmo::Axis (gizmo::RZ), a);
	CHECK_THAT (t.y, WithinAbs (1.0, 1e-9));
}

TEST_CASE ("a ring seen edge on turns by the mouse's way along it", "[gizmo]")
{
	View v = Camera (Vector (0, 0, -10)); // (RX's ring is edge on: a vertical line through the origin)
	Vector o (0, 0, 0);
	double L = gizmo::Length (v, o);
	Vector u, w;
	gizmo::RingBasis (gizmo::RX, u, w);
	ImVec2 m0 = At (v, o + w * (gizmo::RING * L)); // (its point nearest the viewer... or farthest: on the line)
	ImVec2 m (m0.x, m0.y + 40);
	double a = gizmo::DragAngle (gizmo::RX, v, o, m0, m, 0.0);
	CHECK (std::isfinite (a));
	CHECK (std::fabs (a) > 0.05);
}

TEST_CASE ("what is under the mouse", "[gizmo]")
{
	View v = Camera (Vector (8, 6, -10));
	Vector o (0, 0, 0);
	double L = gizmo::Length (v, o);
	CHECK_THAT (L * v.f / (Vector (8, 6, -10).length ()), WithinAbs (gizmo::ARROW_PX, 1.0)); // (a fixed size on the screen)
	CHECK (gizmo::HitTest (v, o, At (v, Vector (0.8 * L, 0, 0))) == gizmo::AX);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (0, 0.8 * L, 0))) == gizmo::AY);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (0, 0, 0.8 * L))) == gizmo::AZ);
	double mid = 0.5 * (gizmo::PLANE_IN + gizmo::PLANE_OUT) * L;
	CHECK (gizmo::HitTest (v, o, At (v, Vector (mid, mid, 0))) == gizmo::PXY);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (0, mid, mid))) == gizmo::PYZ);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (mid, 0, mid))) == gizmo::PZX);
	double R = gizmo::RING * L;
	CHECK (gizmo::HitTest (v, o, At (v, Vector (R * 0.6, R * 0.8, 0))) == gizmo::RZ);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (0, R * 0.6, R * 0.8))) == gizmo::RX);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (R * 0.6, R * 0.8, 0)), gizmo::MOVE) == gizmo::NONE); // (no rings shown)
	ImVec2 c = At (v, o);
	CHECK (gizmo::HitTest (v, o, ImVec2 (c.x + 400, c.y + 300)) == gizmo::NONE);
}

TEST_CASE ("the nudge keys move along the axes nearest the screen's", "[gizmo]")
{
	View v = Camera (Vector (8, 6, -10)); // (x most nearly right, y up, -z towards the viewer)
	Vector r = gizmo::NudgeDir (v, 0), l = gizmo::NudgeDir (v, 1), u = gizmo::NudgeDir (v, 2), pu = gizmo::NudgeDir (v, 4);
	CHECK (r.x == 1.0);
	CHECK (l.x == -1.0);
	CHECK (u.y == 1.0);
	CHECK (pu.z == -1.0);
	CHECK (gizmo::NudgeDir (v, 5).z == 1.0);
}

TEST_CASE ("the middle is the part's: no ring there, even edge on", "[gizmo]")
{
	View v = Camera (Vector (0, 0.3, -10)); // (RY's ring nearly edge on: a flat ellipse through the middle)
	Vector o (0, 0, 0);
	ImVec2 c = At (v, o);
	CHECK (gizmo::HitTest (v, o, ImVec2 (c.x + 3, c.y)) == gizmo::NONE);
	View v2 = Camera (Vector (0.4, 0.3, -10)); // (z's arrow pointing nearly at the viewer: short, over the middle)
	ImVec2 c2 = At (v2, o);
	CHECK (gizmo::HitTest (v2, o, ImVec2 (c2.x + 2, c2.y + 2)) == gizmo::NONE);
	CHECK (gizmo::HitTest (v, o, ImVec2 (c.x - 20, c.y)) == gizmo::NONE); // (left of the middle: no arrow there)
	double R = gizmo::RING * gizmo::Length (v, o);
	CHECK (gizmo::HitTest (v, o, At (v, Vector (R, 0, 0))) == gizmo::RY); // (its ends still are)
}

// [basebuilder] M5: the builder's GROUND mask - only what moves a piece on the
// ground: the x and z arrows, the zx plane, the ring about y
TEST_CASE ("GROUND: no y arrow, no upright plane, no tilting ring", "[gizmo][GroundMask]")
{
	View v = Camera (Vector (8, 6, -10));
	Vector o (0, 0, 0);
	double L = gizmo::Length (v, o);
	int seen[10] = {};
	// every screen point about the gizmo
	ImVec2 c = At (v, o);
	for (int y = -260; y <= 260; y += 3)
		for (int x = -260; x <= 260; x += 3) {
			gizmo::Part p = gizmo::HitTest (v, o, ImVec2 (c.x + x, c.y + y), gizmo::GROUND);
			seen[p]++;
			CHECK ((p == gizmo::NONE || p == gizmo::AX || p == gizmo::AZ || p == gizmo::PZX || p == gizmo::RY));
		}
	CHECK (seen[gizmo::AX] > 0);
	CHECK (seen[gizmo::AZ] > 0);
	CHECK (seen[gizmo::PZX] > 0);
	CHECK (seen[gizmo::RY] > 0);
	// the y arrow's tip: under ALL it is AY; under GROUND, not
	ImVec2 tip = At (v, o + Vector (0, 0.8 * L, 0));
	CHECK (gizmo::HitTest (v, o, tip, gizmo::ALL) == gizmo::AY);
	CHECK (gizmo::HitTest (v, o, tip, gizmo::GROUND) != gizmo::AY);
}
