// Aerodynamics from shape (Src/Orbiter/AutoAero.cpp): the vortex lattice
// against known wings, silhouettes and the wetted area of simple bodies, and
// the reference points' stable margin.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "AutoAero.h"
#include <cmath>
#include <cstdio>

using namespace aero;
using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

// a rectangular wing of span b, chord c (leading edge at t = le), as strips
static std::vector<Strip> RectWing (double b, double c, double le, int n)
{
	std::vector<Strip> s;
	for (int i = 0; i < n; i++) s.push_back ({ -0.5*b + b*i/n, -0.5*b + b*(i+1)/n, le, le - c });
	return s;
}

TEST_CASE ("Vortex lattice: rectangular wings", "[lattice]")
{
	// lift slope against Helmbold (within a few percent for these aspect
	// ratios), aerodynamic centre near the quarter chord
	for (double A : { 1.0, 3.0, 6.0, 10.0 }) {
		double c = 2.0, b = A * c, a, tac, S;
		VortexLattice (RectWing (b, c, 1.0, 40), 8, &a, &tac, &S);
		double helm = 2*Pi*A / (2 + std::sqrt (A*A + 4));
		std::printf ("rectangle A %4.1f: lattice %.3f /rad, Helmbold %.3f; centre %.3f chords behind the leading edge\n", A, a, helm, (1.0 - tac) / c);
		CHECK_THAT (S, WithinRel (b * c, 1e-12));
		CHECK_THAT (a, WithinRel (helm, 0.08));
		// (quarter chord; at low aspect ratio the lift gathers at the leading edge)
		if (A >= 3.0) CHECK_THAT ((1.0 - tac) / c, WithinAbs (0.25, 0.04));
		else CHECK_THAT ((1.0 - tac) / c, WithinAbs (0.18, 0.06));
	}
}

TEST_CASE ("Vortex lattice: a delta wing's centre lies aft of a rectangle's", "[lattice]")
{
	// a delta of root chord 10 (apex at t = 10), span 10 (A = 2)
	std::vector<Strip> d;
	int n = 40;
	for (int i = 0; i < n; i++) {
		double s0 = -5.0 + 10.0*i/n, s1 = s0 + 10.0/n, sm = 0.5*(s0 + s1);
		double le = 10.0 - 10.0 * std::fabs (sm) / 5.0;
		d.push_back ({ s0, s1, le, 0.0 });
	}
	double a, tac, S;
	VortexLattice (d, 8, &a, &tac, &S);
	double helm = 2*Pi*2 / (2 + std::sqrt (8.0));
	std::printf ("delta A 2: lattice %.3f /rad (Helmbold %.3f, slender wing theory pi A/2 = %.3f), centre %.2f root chords behind the apex\n", a, helm, Pi, (10.0 - tac) / 10.0);
	CHECK_THAT (a, WithinRel (helm, 0.2));
	CHECK ((10.0 - tac) / 10.0 > 0.5);  // (about 2/3 root chord in slender theory)
	CHECK ((10.0 - tac) / 10.0 < 0.75);
}

// triangles of an axis-aligned box (outward normals)
static void Box (Vector lo, Vector hi, std::vector<Vector> &tri, std::vector<Vector> &nrm)
{
	Vector c[8];
	for (int i = 0; i < 8; i++) c[i] = Vector (i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
	const int f[6][4] = { {0,2,6,4}, {1,5,7,3}, {0,4,5,1}, {2,3,7,6}, {0,1,3,2}, {4,6,7,5} };
	const Vector n[6] = { Vector(-1,0,0), Vector(1,0,0), Vector(0,-1,0), Vector(0,1,0), Vector(0,0,-1), Vector(0,0,1) };
	for (int k = 0; k < 6; k++) {
		tri.push_back (c[f[k][0]]); tri.push_back (c[f[k][1]]); tri.push_back (c[f[k][2]]); nrm.push_back (n[k]);
		tri.push_back (c[f[k][0]]); tri.push_back (c[f[k][2]]); tri.push_back (c[f[k][3]]); nrm.push_back (n[k]);
	}
}

TEST_CASE ("Silhouettes, wetted area and base of a box", "[shape]")
{
	std::vector<Vector> tri, nrm;
	Box (Vector (-1, -0.5, -4), Vector (1, 0.5, 4), tri, nrm);  // 2 x 1 x 8 m
	AutoAeroResult r;
	REQUIRE (ComputeAutoAero (tri, &nrm, AutoAeroOptions(), &r));
	std::printf ("box 2x1x8: cs %.2f %.2f %.2f (8 16 2), wetted %.1f (52), base %.2f (2)\n", r.cs.x, r.cs.y, r.cs.z, r.wetted, r.base);
	CHECK_THAT (r.cs.x, WithinRel (8.0, 0.03));
	CHECK_THAT (r.cs.y, WithinRel (16.0, 0.03));
	CHECK_THAT (r.cs.z, WithinRel (2.0, 0.05));
	CHECK_THAT (r.wetted, WithinRel (52.0, 0.12));   // (13 directions: a box comes out a little low)
	CHECK_THAT (r.base, WithinRel (2.0, 0.05));
	// symmetric: reference points on the axis, centre of the planform's lift ahead of its middle
	CHECK (r.wing.ref.x == 0.0);
	CHECK (r.wing.ac.z > 0.0);
	CHECK (r.wing.A < 0.3);
	// profile drag: skin friction and base, per the planform
	CHECK_THAT (r.wing.model.cd0 * r.wing.S, WithinRel (0.004 * r.wetted + 0.15 * r.base, 1e-9));
}

TEST_CASE ("The stable margin puts the reference points aft of the CG", "[shape]")
{
	std::vector<Vector> tri, nrm;
	Box (Vector (-3, -0.1, -2), Vector (3, 0.1, 6), tri, nrm);  // a plate mostly ahead of the CG
	AutoAeroOptions o;
	AutoAeroResult raw, st;
	o.stableMargin = -1;
	REQUIRE (ComputeAutoAero (tri, &nrm, o, &raw));
	o.stableMargin = 0.03;
	REQUIRE (ComputeAutoAero (tri, &nrm, o, &st));
	CHECK (raw.wing.ref.z > 0.0);                       // (raw: ahead, unstable)
	CHECK (raw.wing.ref.z == raw.wing.ac.z);
	CHECK_THAT (st.wing.ref.z, WithinAbs (-0.03 * st.wing.c, 1e-12));
	CHECK (st.wing.ac.z == raw.wing.ac.z);              // (the shape's centre still reported)
	// a plate behind the CG keeps its own (already stable) centre
	tri.clear(); nrm.clear();
	Box (Vector (-3, -0.1, -8), Vector (3, 0.1, -2), tri, nrm);
	REQUIRE (ComputeAutoAero (tri, &nrm, o, &st));
	CHECK (st.wing.ref.z == st.wing.ac.z);
	CHECK (st.wing.ref.z < -0.03 * st.wing.c);
}

TEST_CASE ("A thin wing: lift slope and stall from its aspect ratio, damping", "[shape]")
{
	std::vector<Vector> tri, nrm;
	Box (Vector (-6, -0.05, -1), Vector (6, 0.05, 1), tri, nrm);  // span 12, chord 2: A = 6
	AutoAeroResult r;
	REQUIRE (ComputeAutoAero (tri, &nrm, AutoAeroOptions(), &r));
	std::printf ("thin wing A 6: S %.1f, A %.2f, lift slope %.3f, stall %.1f deg, e %.2f, ref z %.2f (ac %.2f), rotdrag %.3f %.3f %.3f\n",
		r.wing.S, r.wing.A, r.wing.liftSlope, r.wing.model.stall * 180 / Pi, r.wing.model.oswald, r.wing.ref.z, r.wing.ac.z, r.rotdrag.x, r.rotdrag.y, r.rotdrag.z);
	CHECK_THAT (r.wing.S, WithinRel (24.0, 0.03));
	CHECK_THAT (r.wing.A, WithinRel (6.0, 0.05));
	CHECK_THAT (r.wing.liftSlope, WithinRel (2*Pi*6 / (2 + std::sqrt (40.0)), 0.1));
	CHECK (r.wing.model.stall < 15 * Pi / 180);
	CHECK (r.wing.model.oswald > 0.6);
	CHECK_THAT (r.wing.ac.z, WithinAbs (0.5, 0.15));   // (quarter chord: 1 - 0.25 * 2)
	CHECK (r.rotdrag.z > r.rotdrag.x);                  // (rolls slower than it pitches: span 12, chord 2)
}

// [shape-edit] golden: "From the shape" (the forced-stable model mesh ships keep, design 5, 3.4) on a
// stock mesh gives the same numbers as when "From the parts" was added (M4b): its wing, fin, cross
// sections and damping are unchanged
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
TEST_CASE ("AutoAero: a mesh ship's forced-stable aerodynamics are unchanged (golden)", "[shape-edit]")
{
	std::ifstream f (std::string (SOURCE_DIR) + "/Meshes/ShuttlePB.msh");
	REQUIRE (f.good ());
	std::vector<Vector> tri;
	std::string line;
	while (std::getline (f, line)) {
		if (line.rfind ("GEOM ", 0) != 0) continue;
		std::istringstream s (line.substr (5));
		int nv, nt;
		s >> nv >> nt;
		std::vector<Vector> v (nv);
		for (int i = 0; i < nv && std::getline (f, line); i++) { std::istringstream q (line); q >> v[i].x >> v[i].y >> v[i].z; }
		for (int i = 0; i < nt && std::getline (f, line); i++) { std::istringstream q (line); int a, b, c; q >> a >> b >> c; tri.push_back (v[a]); tri.push_back (v[b]); tri.push_back (v[c]); }
	}
	REQUIRE (tri.size () > 300);
	AutoAeroOptions opt;
	AutoAeroResult r;
	REQUIRE (ComputeAutoAero (tri, nullptr, opt, &r));
	printf ("golden: wing S %.6f c %.6f A %.6f ref %.6f %.6f %.6f slope %.6f; fin S %.6f ref z %.6f; cs %.6f %.6f %.6f; rotdrag %.6f %.6f %.6f\n",
		r.wing.S, r.wing.c, r.wing.A, r.wing.ref.x, r.wing.ref.y, r.wing.ref.z, r.wing.liftSlope, r.fin.S, r.fin.ref.z, r.cs.x, r.cs.y, r.cs.z, r.rotdrag.x, r.rotdrag.y, r.rotdrag.z);
	const double G[] = { 15.152848, 5.000292, 1.785856, -0.157885, 1.878235, 10.766984, -0.145934, 10.766984, 15.152848, 5.850516, 0.025987, 0.008444, 0.006753 };
	const double got[] = { r.wing.S, r.wing.c, r.wing.A, r.wing.ref.z, r.wing.liftSlope, r.fin.S, r.fin.ref.z, r.cs.x, r.cs.y, r.cs.z, r.rotdrag.x, r.rotdrag.y, r.rotdrag.z };
	for (int i = 0; i < 13; i++) CHECK_THAT (got[i], WithinAbs (G[i], 1e-5 + 1e-6 * std::fabs (G[i])));
	// (forced stable: the lift 3 % of a mean chord behind the CG, the origin)
	CHECK (r.wing.ref.z <= -0.03 * r.wing.c + 1e-9);
}
