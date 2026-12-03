// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapes] The shape generators (Src/Orbiter/ShapeGen.h; design 5, 3, M4a):
// - volume and area against closed forms (boxes, chamfered boxes, prisms, cones, a dome, round and
//   superelliptic lofts, wedge and NACA wings);
// - every hull convex (every point on its convex hull's surface), at most 200 points, the hulls
//   covering the drawn mesh within 3 cm: for every starter and a spread of other parameters;
// - the same parameters give the same bytes (and the same hulls and figures), however they are written;
//   different parameters give another name;
// - a fitted end's joint ring (and its bolt row) equals the kit's (the 3.0 m tank's and the 2.0 m
//   decoupler's meshes) within 1 mm;
// - the shell's CG and inertia against a thin cylinder's; nodes; baking; fitting a fairing.
// Utils/PartKit/shape_check.py (ctest Shapes.Check) holds the starters to the kit validator's checks.
// [v2] (design 19, generator version 2) freeform loft sections: the v1 starters' bytes kept (golden
// hashes), a superellipse turned to points the same skin within 5 mm, random freeform lofts (hulls
// within 1 mm, volume, no overshoot, the same bytes), sharp corners, crossing and degenerate outlines.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "ShapeGen.h"
#include "ConvexGeometry.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace shapegen;
using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

namespace {

	constexpr double PI = 3.14159265358979323846;

	Result Gen (const std::string &kind, const json &p)
	{
		Result r;
		std::string err;
		bool ok = Generate (kind, p, r, &err);
		INFO (kind << ": " << err << " " << p.dump ());
		REQUIRE (ok);
		return r;
	}

	// a group's vertex positions from a .msh file (by label)
	std::vector<Vec3> MshGroup (const std::string &path, const std::string &label)
	{
		std::ifstream f (path);
		REQUIRE (f.good ());
		std::string line;
		std::vector<Vec3> out;
		bool in = false;
		while (std::getline (f, line)) {
			if (line.rfind ("LABEL ", 0) == 0) in = line.substr (6) == label;
			else if (in && line.rfind ("GEOM ", 0) == 0) {
				std::istringstream s (line.substr (5));
				int nv, nt;
				s >> nv >> nt;
				for (int i = 0; i < nv && std::getline (f, line); i++) {
					std::istringstream v (line);
					Vec3 p;
					v >> p[0] >> p[1] >> p[2];
					out.push_back (p);
				}
				break;
			}
		}
		return out;
	}
	std::vector<Vec3> GroupPts (const Result &r, const std::string &label)
	{
		std::vector<Vec3> out;
		for (const Group &g : r.mesh.groups) if (g.label == label) for (const Vertex &v : g.vtx) out.push_back (v.p);
		return out;
	}
	double Dist (const Vec3 &a, const Vec3 &b) { return std::sqrt ((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
	/// the furthest any point of a is from the nearest point of b
	double Worst (const std::vector<Vec3> &a, const std::vector<Vec3> &b)
	{
		double w = 0;
		for (const Vec3 &p : a) {
			double best = 1e30;
			for (const Vec3 &q : b) best = std::min (best, Dist (p, q));
			w = std::max (w, best);
		}
		return w;
	}

	/// every hull: at most 200 points, each on the surface of its convex hull; every drawn vertex
	/// (but thin detail) inside the hulls or within 3 cm of one
	void CheckHulls (const Result &r)
	{
		INFO (r.kind << " " << r.params.dump ());
		REQUIRE (!r.hulls.empty ());
		std::vector<convex::Polytope> polys;
		for (size_t h = 0; h < r.hulls.size (); h++) {
			const auto &H = r.hulls[h];
			INFO ("hull " << h << " of " << r.hulls.size ());
			REQUIRE (H.size () >= 4);
			REQUIRE (H.size () <= 200);
			std::vector<Vector> pts;
			for (const Vec3 &p : H) pts.push_back (Vector (p[0], p[1], p[2]));
			convex::Polytope P;
			REQUIRE (convex::Build (pts, P));
			REQUIRE (P.volume > 1e-9);
			for (const Vector &p : pts) {
				double worst = -1e30;
				for (const convex::Face &f : P.f) worst = std::max (worst, dotp (f.n, p) - f.d);
				CHECK (std::fabs (worst) < 1e-4);   // on the surface: outside no face, on one (points kept to 0.1 mm, as part files keep them)
			}
			polys.push_back (P);
		}
		double miss = 0;
		std::string where;
		for (const Group &g : r.mesh.groups) {
			if (g.flag & 0x100) continue;
			for (const Vertex &v : g.vtx) {
				Vector p (v.p[0], v.p[1], v.p[2]);
				double best = 1e30;
				for (const convex::Polytope &P : polys) {
					double out = -1e30;
					for (const convex::Face &f : P.f) out = std::max (out, dotp (f.n, p) - f.d);
					best = std::min (best, out);
				}
				if (best > miss) miss = best, where = g.label;
			}
		}
		INFO ("the worst: group " << where);
		CHECK (miss <= 0.03);
	}

	json Sec (double at, double w, double h, double ex = 2, double raise = 0)
	{
		return json{ { "at", at }, { "width", w }, { "height", h }, { "exponent", ex }, { "raise", raise } };
	}
}

TEST_CASE ("Shapes: volume and area against closed forms", "[shapes]")
{
	SECTION ("a box, and a chamfered box") {
		Result r = Gen ("plate", json{ { "size", { 2.0, 0.4, 3.0 } }, { "bevel", 0.0 } });
		CHECK_THAT (r.volume, WithinRel (2.0 * 0.4 * 3.0, 1e-4));
		CHECK_THAT (r.area, WithinRel (2 * (2.0 * 0.4 + 0.4 * 3.0 + 2.0 * 3.0), 1e-4));
		double w = 2.0, h = 0.4, l = 3.0, e = 0.05;
		Result b = Gen ("plate", json{ { "size", { w, h, l } }, { "bevel", e } });
		CHECK_THAT (b.volume, WithinRel (w * h * l - 2 * e * e * (w + h + l) + 6 * e * e * e, 1e-4));
		double A = 2 * ((w - 2 * e) * (h - 2 * e) + (h - 2 * e) * (l - 2 * e) + (w - 2 * e) * (l - 2 * e))
			+ 4 * std::sqrt (2.0) * e * ((w - 2 * e) + (h - 2 * e) + (l - 2 * e)) + 4 * std::sqrt (3.0) * e * e;
		CHECK_THAT (b.area, WithinRel (A, 1e-4));
	}
	SECTION ("a closed cylinder and a cone (the 48-sided prism and pyramid they are drawn as)") {
		const double R = 0.5, L = 2.0, n = 48;
		const double poly = n / 2 * R * R * std::sin (2 * PI / n);      // the polygon's area
		Result c = Gen ("revolution", json{ { "profile", "cone" }, { "diameter", 2 * R }, { "top", 2 * R }, { "length", L } });
		CHECK_THAT (c.volume, WithinRel (poly * L, 1e-4));
		CHECK_THAT (c.area, WithinRel (n * 2 * R * std::sin (PI / n) * L + 2 * poly, 1e-4));
		Result k = Gen ("revolution", json{ { "profile", "cone" }, { "diameter", 2 * R }, { "top", 0 }, { "length", L } });
		CHECK_THAT (k.volume, WithinRel (poly * L / 3, 1e-4));
		double slant = std::sqrt (L * L + std::pow (R * std::cos (PI / n), 2));
		CHECK_THAT (k.area, WithinRel (n * R * std::sin (PI / n) * slant + poly, 1e-4));
		// against the round solids themselves, within the polygon's 0.3 %
		CHECK_THAT (c.volume, WithinRel (PI * R * R * L, 0.004));
		CHECK_THAT (k.volume, WithinRel (PI * R * R * L / 3, 0.004));
	}
	SECTION ("a hemisphere") {
		const double R = 0.8;
		Result d = Gen ("revolution", json{ { "profile", "spherecap" }, { "diameter", 2 * R }, { "length", R }, { "along", 64 } });
		CHECK_THAT (d.volume, WithinRel (2.0 / 3.0 * PI * R * R * R, 0.006));
		CHECK_THAT (d.area, WithinRel (3 * PI * R * R, 0.006));
	}
	SECTION ("round and superelliptic lofts with flat ends") {
		const double R = 1.0, L = 4.0;
		const int M = 72;
		Result t = Gen ("loft", json{ { "sections", { Sec (0, 2 * R, 2 * R), Sec (L, 2 * R, 2 * R) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } });
		const double poly = M / 2.0 * R * R * std::sin (2 * PI / M);
		CHECK_THAT (t.volume, WithinRel (poly * L, 1e-4));
		CHECK_THAT (t.area, WithinRel (M * 2 * R * std::sin (PI / M) * L + 2 * poly, 1e-4));
		// |x/a|^4 + |y/b|^4 = 1: area 4ab G(1 + 1/4)^2 / G(1 + 2/4)
		const double a = 1.2, b = 0.7;
		Result s = Gen ("loft", json{ { "sections", { Sec (0, 2 * a, 2 * b, 4), Sec (L, 2 * a, 2 * b, 4) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } }, { "around", 192 } });
		double As = 4 * a * b * std::pow (std::tgamma (1.25), 2) / std::tgamma (1.5);
		CHECK_THAT (s.volume, WithinRel (As * L, 0.004));
	}
	SECTION ("a wedge wing (exact) and a NACA wing") {
		const double c = 2.0, b = 3.0, t = 0.08;
		json p{ { "rootChord", c }, { "panels", { { { "span", b }, { "tipChord", c }, { "sweep", 0 } } } }, { "thickness", t }, { "family", "wedge" }, { "inset", 0 } };
		Result w = Gen ("panel", p);
		CHECK_THAT (w.volume, WithinRel (0.5 * t * c * c * b, 1e-4));
		CHECK_THAT (w.area, WithinRel (2 * b * c * std::sqrt (1 + t * t) + 2 * (0.5 * t * c * c), 1e-4));
		REQUIRE (w.planform);
		CHECK_THAT (w.planform->area, WithinRel (c * b, 1e-6));
		CHECK_THAT (w.planform->mac, WithinRel (c, 1e-6));
		CHECK_THAT (w.planform->cp[2], WithinAbs (c / 2 - 0.25 * c, 1e-4));    // (the root chord is centred on the origin)
		p["family"] = "symmetric";
		p["chordPoints"] = 60;
		Result n = Gen ("panel", p);
		// the NACA 4-digit section (closed trailing edge) holds 0.68485 t c^2
		CHECK_THAT (n.volume, WithinRel (0.68485 * t * c * c * b, 0.01));
	}
	SECTION ("a tapered swept wing's planform") {
		const double cr = 5, ct = 1.6, b = 4.5, sw = 35;
		Result w = Gen ("panel", json{ { "rootChord", cr }, { "panels", { { { "span", b }, { "tipChord", ct }, { "sweep", sw } } } } });
		double S = b * (cr + ct) / 2, lam = ct / cr;
		CHECK_THAT (w.planform->area, WithinRel (S, 1e-4));
		CHECK_THAT (w.planform->mac, WithinRel (2.0 / 3 * cr * (1 + lam + lam * lam) / (1 + lam), 1e-4));
		CHECK_THAT (w.planform->cp[0], WithinRel (b / 3 * (1 + 2 * lam) / (1 + lam), 1e-3));
		CHECK_THAT (w.planform->aspect, WithinRel (b * b / S, 1e-4));
	}
}

TEST_CASE ("Shapes: every hull convex and covering the mesh", "[shapes]")
{
	for (const char *k : KINDS)
		for (const auto &s : Starters (k)) {
			INFO (k << " " << s.first);
			CheckHulls (Gen (k, Starter (k, s.first)));
		}
	// a spread of other parameters
	std::vector<std::pair<std::string, json>> more = {
		{ "loft", json{ { "sections", { Sec (0, 2, 2), Sec (1.5, 2.6, 1.8, 6, 0.2), Sec (5, 3.2, 1.6, 8, 0.4), Sec (7, 1.0, 0.8, 3, 0.6) } }, { "aft", { { "end", "ring" }, { "fit", 2.0 } } }, { "fwd", { { "end", "point" }, { "blunt", 0.3 } } } } },
		{ "loft", json{ { "sections", { Sec (0, 1, 1), Sec (2, 3, 1), Sec (2.5, 3, 1.4), Sec (6, 0.4, 0.3) } }, { "aft", { { "end", "open" } } }, { "fwd", { { "end", "flat" } } } } },
		{ "loft", json{ { "sections", { Sec (-2, 0.1, 0.1), Sec (0, 1.3, 1.3), Sec (3, 1.3, 1.3) } }, { "aft", { { "end", "point" }, { "blunt", 1.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 1.3 } } } } },
		{ "loft", json{ { "sections", { Sec (0, 3, 3), json{ { "at", 2.0 }, { "width", 3.4 }, { "height", 2.6 }, { "sharp", true } }, Sec (4, 3, 3) } }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 1.3 } } } } },
		{ "panel", json{ { "rootChord", 3 }, { "panels", { { { "span", 2 }, { "tipChord", 2 }, { "sweep", 20 }, { "dihedral", 8 }, { "twist", -3 } }, { { "span", 3 }, { "tipChord", 0.5 }, { "sweep", 50 }, { "dihedral", -5 }, { "twist", -6 } } } },
			{ "family", "cambered" }, { "controls", { { { "from", 0.05 }, { "to", 0.4 }, { "chord", 0.3 } }, { { "from", 0.5 }, { "to", 0.95 }, { "chord", 0.2 } } } } } },
		{ "panel", json{ { "rootChord", 2 }, { "panels", { { { "span", 1.5 }, { "tipChord", 1 }, { "sweep", -10 } } } }, { "family", "flat" }, { "edge", "sharp" }, { "thickness", 0.05 } } },
		{ "panel", json{ { "rootChord", 2 }, { "panels", { { { "span", 1.5 }, { "tipChord", 1 } } } }, { "family", "flat" }, { "edge", "blunt" }, { "thickness", 0.05 } } },
		{ "revolution", json{ { "profile", "twocone" }, { "diameter", 3.0 }, { "top", 1.3 }, { "length", 3 }, { "break", { 0.5, 0.6 } } } },
		{ "revolution", json{ { "profile", "ogive" }, { "diameter", 2.0 }, { "top", 0.9 }, { "length", 2 }, { "hollow", true } } },
		{ "revolution", json{ { "profile", "parabola" }, { "diameter", 1.3 }, { "top", 0 }, { "length", 2.5 }, { "tip", 0.05 } } },
		{ "revolution", json{ { "profile", "curve" }, { "points", { { 0.65, 0 }, { 0.7, 0.4 }, { 0.6, 1.2 }, { 0.45, 1.6 } } } } },
		{ "fairing", json{ { "diameter", 3.0 }, { "cylinder", 2 }, { "nose", 3 }, { "petals", 3 }, { "profile", "cone" }, { "tip", 0.2 } } },
		{ "fairing", json{ { "diameter", 1.3 }, { "cylinder", 1 }, { "nose", 1.5 }, { "petals", 3 }, { "profile", "parabola" } } },
		{ "plate", json{ { "size", { 0.05, 0.05, 4 } }, { "bevel", 0.01 } } },
	};
	for (auto &m : more) CheckHulls (Gen (m.first, m.second));
}

TEST_CASE ("Shapes: the same parameters give the same bytes", "[shapes]")
{
	for (const char *k : KINDS)
		for (const auto &s : Starters (k)) {
			INFO (k << " " << s.first);
			Result a = Gen (k, Starter (k, s.first)), b = Gen (k, Starter (k, s.first));
			CHECK (a.hash == b.hash);
			CHECK (a.mesh.Text () == b.mesh.Text ());
			CHECK (a.hulls == b.hulls);
			CHECK (a.mass == b.mass);
			CHECK (a.inertia == b.inertia);
			// the canonical parameters make the same shape again
			Result c = Gen (k, a.params);
			CHECK (c.params == a.params);
			CHECK (c.mesh.Text () == a.mesh.Text ());
		}
	// written differently: key order, 3 for 3.0, height for upper and lower, defaults left out
	json p1 = json::parse (R"({"sections":[{"at":0,"width":3,"height":3},{"at":5,"width":2.5,"height":2}],"aft":{"end":"ring","fit":3},"fwd":{"end":"flat"}})");
	json p2 = json::parse (R"({"fwd":{"end":"flat"},"aft":{"fit":3.0,"end":"ring"},"sections":[{"width":3.0,"at":0.0,"upper":1.5,"lower":1.5,"exponent":2},{"lower":1.0,"upper":1.0,"width":2.5,"at":5.0,"raise":0}],"build":"light"})");
	Result a = Gen ("loft", p1), b = Gen ("loft", p2);
	CHECK (a.hash == b.hash);
	CHECK (a.MeshName () == b.MeshName ());
	CHECK (a.mesh.Text () == b.mesh.Text ());
	// another parameter, another name
	p1["sections"][1]["width"] = 2.6;
	Result d = Gen ("loft", p1);
	CHECK (d.hash != a.hash);
	CHECK (d.MeshName ().rfind ("gen/loft-", 0) == 0);
	CHECK (d.MeshName ().size () == std::string ("gen/loft-").size () + 8);
	// bad parameters are refused with a reason
	Result r;
	std::string err;
	CHECK_FALSE (Generate ("loft", json{ { "sections", { Sec (0, 3, 3) } } }, r, &err));
	CHECK (!err.empty ());
	CHECK_FALSE (Generate ("loft", json{ { "sections", { Sec (0, 3, 3), Sec (4, 2, 2) } }, { "aft", { { "end", "ring" }, { "fit", 2.5 } } } }, r, &err));
	CHECK (err.find ("ladder") != std::string::npos);
	CHECK_FALSE (Generate ("blob", json::object (), r, &err));
}

TEST_CASE ("Shapes: a fitted end's ring is the kit's within 1 mm", "[shapes]")
{
	const std::string stock = std::string (SOURCE_DIR) + "/Meshes/Kit/Stock/";
	// the 3.0 m tank (6 m long): its aft ring at z = 0 and its forward ring at z = 6
	std::vector<Vec3> kitRing = MshGroup (stock + "tank_30x06_p.msh", "rings"), kitBolts = MshGroup (stock + "tank_30x06_p.msh", "ring_bolts");
	REQUIRE (kitRing.size () > 100);
	Result tube = Gen ("loft", Starter ("loft", "tube"));   // 3.0 m, both ends fitted, 6 m
	std::vector<Vec3> ring = GroupPts (tube, "rings"), bolts = GroupPts (tube, "ring_bolts");
	CHECK (Worst (kitRing, ring) < 0.001);
	CHECK (Worst (ring, kitRing) < 0.001);
	CHECK (Worst (kitBolts, bolts) < 0.001);
	CHECK (Worst (bolts, kitBolts) < 0.001);
	// a loft raised off its axis carries the same ring, raised (its node there too)
	Result up = Gen ("loft", json{ { "sections", { Sec (0, 3, 3, 2, 0.5), Sec (6, 3, 3, 2, 0.5) } }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 3.0 } } } });
	std::vector<Vec3> raised = kitRing;
	for (Vec3 &p : raised) p[1] += 0.5;
	CHECK (Worst (raised, GroupPts (up, "rings")) < 0.001);
	REQUIRE (up.nodes.size () == 2);
	CHECK_THAT (up.nodes[0].pos[1], WithinAbs (0.5, 1e-9));
	// the 2.0 m decoupler's rings: an adapter's forward (2.0 m) end, put where the decoupler's aft ring is
	std::vector<Vec3> dec = MshGroup (stock + "decoupler_20.msh", "rings");
	REQUIRE (!dec.empty ());
	double zmin = 1e30;
	for (const Vec3 &p : dec) zmin = std::min (zmin, p[2]);
	std::vector<Vec3> decAft;
	for (const Vec3 &p : dec) if (p[2] < zmin + 0.1) decAft.push_back (p);
	// (a 2.0 m tube fitted at its aft end at the decoupler's aft joint plane)
	Result t20 = Gen ("loft", json{ { "sections", { Sec (zmin, 2, 2), Sec (zmin + 3, 2, 2) } }, { "aft", { { "end", "ring" }, { "fit", 2.0 } } }, { "fwd", { { "end", "flat" } } } });
	std::vector<Vec3> r20 = GroupPts (t20, "rings");
	CHECK (Worst (decAft, r20) < 0.001);
	CHECK (Worst (r20, decAft) < 0.001);
	// bodies of revolution and fairings end in the same rings
	Result ad = Gen ("revolution", Starter ("revolution", "adapter"));   // 3.0 m base at z = 0
	std::vector<Vec3> adr = GroupPts (ad, "rings"), kitAft;
	for (const Vec3 &p : kitRing) if (p[2] < 0.1) kitAft.push_back (p);
	std::vector<Vec3> adAft;
	for (const Vec3 &p : adr) if (p[2] < 0.1) adAft.push_back (p);
	CHECK (Worst (kitAft, adAft) < 0.001);
	CHECK (Worst (adAft, kitAft) < 0.001);
	Result f = Gen ("fairing", Starter ("fairing", "f30"));
	std::vector<Vec3> fr = GroupPts (f, "rings"), half;
	for (const Vec3 &p : kitAft) if (p[0] >= -1e-6) half.push_back (p);    // (petal one: the +x half)
	CHECK (Worst (half, fr) < 0.001);
	CHECK (Worst (fr, kitAft) < 0.001);
}

TEST_CASE ("Shapes: shell figures, nodes, baking, fitting a fairing", "[shapes]")
{
	SECTION ("a thin cylinder's CG and inertia") {
		// the round loft's skin between its rings: a thin cylinder of radius R, length L
		Result t = Gen ("loft", Starter ("loft", "tube"));
		const double R = 1.5, L = 6.0 - 2 * RING_LIP;
		CHECK_THAT (t.cg[2], WithinAbs (3.0, 1e-3));
		CHECK_THAT (t.cg[0], WithinAbs (0.0, 1e-6));
		CHECK_THAT (t.inertia[2], WithinRel (R * R, 0.003));
		CHECK_THAT (t.inertia[0], WithinRel (R * R / 2 + L * L / 12, 0.003));
		CHECK_THAT (t.area, WithinRel (2 * PI * R * L, 0.003));
		CHECK_THAT (t.mass, WithinRel (t.area * 12 * 1.25 * 1.05, 1e-3));
		CHECK (t.massRule.find ("12 kg/m2") != std::string::npos);
		REQUIRE (t.nodes.size () == 2);
		CHECK (t.nodes[0].id == "aft");
		CHECK (t.nodes[0].kind == "stack");
		CHECK (t.nodes[0].size == 3.0);
		CHECK (t.nodes[0].dir == Vec3{ 0, 0, -1 });
		CHECK (t.nodes[1].pos == Vec3{ 0, 0, 6 });
	}
	SECTION ("the adapter's skin is smooth by default; stiffened is a choice") {
		Result a = Gen ("revolution", Starter ("revolution", "adapter"));
		CHECK (a.params["skin"]["finish"] == "skin");
		const Group *g = a.mesh.Find ("skin");
		REQUIRE (g);
		CHECK (a.mesh.materials[g->material].texture == "Kit\\Stock\\kit_skin.dds");
		json p = Starter ("revolution", "adapter");
		p["skin"] = json{ { "finish", "stiffened" } };
		Result s = Gen ("revolution", p);
		CHECK (s.mesh.materials[s.mesh.Find ("skin")->material].texture == "Kit\\Stock\\kit_stiffened.dds");
		CHECK (s.hash != a.hash);
	}
	SECTION ("a wing's root node, its control surface") {
		Result w = Gen ("panel", Starter ("panel", "wing"));
		REQUIRE (w.nodes.size () == 1);
		CHECK (w.nodes[0].kind == "mount");
		CHECK (w.nodes[0].dir == Vec3{ -1, 0, 0 });
		REQUIRE (w.controls.size () == 1);
		CHECK (w.mesh.Find ("ctrl1"));
		CHECK (w.controls[0].hinge1[0] > w.controls[0].hinge0[0]);
		CHECK (w.controls[0].area > 0);
	}
	SECTION ("baking writes once") {
		namespace fs = std::filesystem;
		fs::path dir = fs::temp_directory_path () / "shapes_gen_test";
		fs::remove_all (dir);
		Result r = Gen ("plate", Starter ("plate", "deck"));
		bool wrote = false;
		REQUIRE (Bake (r, dir.string (), &wrote));
		CHECK (wrote);
		REQUIRE (Bake (r, dir.string (), &wrote));
		CHECK_FALSE (wrote);
		std::ifstream f (dir / (r.MeshName () + ".msh"), std::ios::binary);
		std::stringstream ss;
		ss << f.rdbuf ();
		CHECK (ss.str () == r.mesh.Text ());
		CHECK (ss.str ().rfind ("MSHX1\nGROUPS 1\nLABEL plate\n", 0) == 0);
		fs::remove_all (dir);
	}
	SECTION ("a fairing fitted round what it encloses") {
		json p = Starter ("fairing", "f30");
		std::vector<Vec3> pts = { { 0.5, 0.5, 0.5 }, { -1.0, 0.0, 3.0 }, { 0.0, 0.3, 6.5 } };
		REQUIRE (FitFairing (p, pts, 0.15));
		Result f = Gen ("fairing", p);
		CHECK (f.params["cylinder"].get<double> () > 0.1);
		// a little shorter and the top point is no longer inside
		json q = p;
		q["cylinder"] = p["cylinder"].get<double> () - 0.3;
		json q2 = q;
		REQUIRE (FitFairing (q2, pts, 0.15));
		CHECK (q2["cylinder"] == p["cylinder"]);
		std::vector<Vec3> wide = { { 1.6, 0, 1 } };
		std::string err;
		CHECK_FALSE (FitFairing (p, wide, 0.15, &err));
	}
}

// [shape-edit] random sections (M4b): every hull convex, covering the mesh; the volume the sections'
// areas integrated; the spline between two sections never overshoots them
#include <random>
TEST_CASE ("Shapes: hulls and volume under random sections", "[shape-edit]")
{
	std::mt19937 rng (20261128);
	std::uniform_real_distribution<double> U (0.0, 1.0);
	const char *ends[4] = { "point", "flat", "open", "ring" };
	for (int trial = 0; trial < 40; trial++) {
		int n = 2 + (int)(U (rng) * 5);
		json secs = json::array ();
		double z = 0;
		for (int k = 0; k < n; k++) {
			double w = 0.6 + 3.0 * U (rng);
			secs.push_back (json{ { "at", z }, { "width", w }, { "upper", 0.3 + 1.5 * U (rng) }, { "lower", 0.3 + 1.5 * U (rng) },
				{ "exponent", 2 + 6 * U (rng) }, { "raise", 0.6 * (U (rng) - 0.5) }, { "flatBottom", U (rng) < 0.3 } });
			z += 0.4 + 4 * U (rng);
		}
		json p{ { "sections", secs } };
		for (const char *e : { "aft", "fwd" }) {
			const char *end = ends[(int)(U (rng) * 4)];
			if (n < 3 && std::string (end) == "point") end = "flat";
			p[e] = json{ { "end", end } };
			if (std::string (end) == "ring") p[e]["fit"] = LADDER[1 + (int)(U (rng) * 4)];
		}
		if (p["aft"]["end"] == "point" && p["fwd"]["end"] == "point") p["fwd"]["end"] = "flat";
		Result r;
		std::string err;
		bool ok = Generate ("loft", p, r, &err);
		INFO ("trial " << trial << ": " << err << " " << p.dump ());
		if (!ok) { CHECK (!err.empty ()); continue; }   // (sections too close for a ring: refused with a reason)
		CheckHulls (r);
		// the volume: the rings' areas along the spine, plus the fitted ends' bands to their joints
		double v = VolumeBetween (r, -1e3, 1e3);
		for (const char *e : { "aft", "fwd" })
			if (r.params[e]["end"] == "ring") { double R = r.params[e]["fit"].get<double> () / 2; int m = Sides (2 * R); v += m / 2.0 * R * R * std::sin (2 * PI / m) * RING_LIP; }
		CHECK_THAT (r.volume, WithinRel (v, 0.02));
		// between two smooth sections the spline stays within their values
		const json &S = r.params["sections"];
		for (size_t k = 0; k + 1 < S.size (); k++) {
			if ((k == 0 && r.params["aft"]["end"] == "point") || (k + 2 == S.size () && r.params["fwd"]["end"] == "point")) continue;
			double za = S[k]["at"].get<double> (), zb = S[k + 1]["at"].get<double> ();
			json m;
			if (!LoftSectionAt (r.params, 0.5 * (za + zb), m)) continue;
			for (const char *key : { "width", "upper", "lower" }) {
				double a = S[k][key].get<double> (), b = S[k + 1][key].get<double> ();
				CHECK (m[key].get<double> () >= std::min (a, b) - 1e-3);
				CHECK (m[key].get<double> () <= std::max (a, b) + 1e-3);
			}
		}
	}
}

TEST_CASE ("Shapes: a left wing is the right one turned over", "[shape-edit]")
{
	json p = Starter ("panel", "delta");
	Result r = Gen ("panel", p);
	p["hand"] = "left";
	Result l = Gen ("panel", p);
	CHECK (l.hash != r.hash);
	CHECK_THAT (l.volume, WithinRel (r.volume, 1e-6));
	CHECK_THAT (l.mass, WithinRel (r.mass, 1e-6));
	CHECK_THAT (l.cg[1], WithinAbs (-r.cg[1], 1e-4));
	CHECK_THAT (l.planform->normal[1], WithinAbs (-r.planform->normal[1], 1e-9));
	CheckHulls (l);
	// (Rz(180) of the left one is the right one mirrored in x)
	for (size_t i = 0; i < l.hulls.size (); i++)
		for (size_t k = 0; k < l.hulls[i].size (); k++) {
			CHECK_THAT (l.hulls[i][k][1], WithinAbs (-r.hulls[i][k][1], 1e-9));
			CHECK_THAT (l.hulls[i][k][0], WithinAbs (r.hulls[i][k][0], 1e-9));
		}
	CHECK_FALSE (r.params.contains ("hand"));
}

// =======================================================================
// [v2] design 19 (task 2.1): freeform loft sections, generator VERSION 2; v1 parameters keep v1 bytes

namespace {
	/// FNV-1a 64 of a mesh's text (16 hex digits)
	std::string TextHash (const std::string &s)
	{
		uint64_t h = 1469598103934665603ULL;
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
		char buf[17];
		snprintf (buf, sizeof (buf), "%016llx", (unsigned long long)h);
		return buf;
	}
	/// [v2] Step 0: every starter's name hash and mesh-text hash as generator version 1 made them
	/// (recorded at 897fb41b, before any v2 change)
	struct Golden { const char *kind, *id, *name, *text; };
	const Golden GOLDEN_V1[] = {
		{ "loft", "tube", "eaa6cea2", "2a3a3bdbf1416717" },
		{ "loft", "tapered", "d5dc229b", "d15ee31e79aef95b" },
		{ "loft", "body", "68379e5a", "e31c55e2270089c7" },
		{ "loft", "capsule", "1c399ca0", "1bd5cbe9afa0d6f8" },
		{ "panel", "wing", "7770dd92", "c61fd790574683e5" },
		{ "panel", "delta", "4b612866", "fa87e7a0553659eb" },
		{ "panel", "tail", "a6630cad", "d18bd4335d7a2636" },
		{ "panel", "canard", "e15f49f5", "740973bf6dae1bfd" },
		{ "revolution", "ogive", "52190e1e", "e242ef8d02cc0427" },
		{ "revolution", "cone", "6ed82ef5", "8df991c7bba6c3e1" },
		{ "revolution", "adapter", "eef45295", "6d30400151343ee5" },
		{ "revolution", "dome", "5313c062", "8627856ca30b434c" },
		{ "fairing", "f30", "bdb97a25", "0725ede92c7ff475" },
		{ "fairing", "f20", "07e43a48", "3d7cb7d00cb322a4" },
		{ "plate", "deck", "7bab2505", "f33d69dc93b1e5b9" },
		{ "plate", "beam", "f6891f13", "656c20f7adbb26d9" },
		{ "plate", "pylon", "496b1c94", "4ef8a494352800f2" },
	};
}

TEST_CASE ("[v2] v1 parameters still give v1 bytes", "[v2]")
{
	// [r19] (task 5.1) the 17 starters held by name: the airframe templates added since are not v1 shapes
	// (or are new v1 panels, plates and bodies: their own names), so the goldens are walked, not Starters ()
	size_t n = 0;
	for (const Golden &g : GOLDEN_V1) {
		bool listed = false;
		for (const auto &s : Starters (g.kind)) if (s.first == g.id) listed = true;
		INFO (g.kind << " " << g.id);
		CHECK (listed);
		Result r = Gen (g.kind, Starter (g.kind, g.id));
		std::string text = TextHash (r.mesh.Text ());
		INFO ("{ \"" << g.kind << "\", \"" << g.id << "\", \"" << r.hash << "\", \"" << text << "\" },");
		CHECK (r.version == 1);
		CHECK (r.hash == g.name);
		CHECK (text == g.text);
		n++;
	}
	CHECK (n == 17);
	// the starter loft/body by name (the brief's case)
	Result b = Gen ("loft", Starter ("loft", "body"));
	bool found = false;
	for (const Golden &x : GOLDEN_V1)
		if (std::string (x.kind) == "loft" && std::string (x.id) == "body") { found = true; CHECK (TextHash (b.mesh.Text ()) == x.text); CHECK (b.hash == x.name); }
	CHECK (found);
}

namespace {
	using P2 = std::array<double, 2>;
	/// a points section: at, the points (x, y), raise, the sharp points' indices
	json PtSec (double at, const std::vector<P2> &pts, double raise = 0, std::vector<int> sharp = {})
	{
		json a = json::array ();
		for (size_t i = 0; i < pts.size (); i++) {
			json q{ { "x", pts[i][0] }, { "y", pts[i][1] } };
			for (int k : sharp) if ((int)i == k) q["sharp"] = true;
			a.push_back (q);
		}
		return json{ { "at", at }, { "raise", raise }, { "points", a } };
	}
	/// the skin's vertices (the zones of the hull's skin and its flat caps)
	std::vector<Vec3> SkinPts (const Result &r)
	{
		std::vector<Vec3> out;
		for (const Group &g : r.mesh.groups)
			if (g.label == "skin" || g.label == "belly" || g.label == "nose" || g.label == "caps" || g.label.rfind ("band", 0) == 0)
				for (const Vertex &v : g.vtx) out.push_back (v.p);
		return out;
	}
	/// every hull convex (every point on its surface), at most 200 points; every skin vertex inside a hull within tol
	void CheckHullsTight (const Result &r, double tol)
	{
		INFO (r.params.dump ());
		REQUIRE (!r.hulls.empty ());
		std::vector<convex::Polytope> polys;
		for (size_t h = 0; h < r.hulls.size (); h++) {
			const auto &H = r.hulls[h];
			INFO ("hull " << h << " of " << r.hulls.size ());
			REQUIRE (H.size () >= 4);
			CHECK (H.size () <= 200);
			std::vector<Vector> pts;
			for (const Vec3 &p : H) pts.push_back (Vector (p[0], p[1], p[2]));
			convex::Polytope P;
			REQUIRE (convex::Build (pts, P));
			REQUIRE (P.volume > 1e-9);
			double worst = 0;
			for (const Vector &p : pts) {
				double w = -1e30;
				for (const convex::Face &f : P.f) w = std::max (w, dotp (f.n, p) - f.d);
				worst = std::max (worst, std::fabs (w));
			}
			CHECK (worst < 1e-4);
			polys.push_back (P);
		}
		double miss = 0;
		for (const Vec3 &v : SkinPts (r)) {
			Vector p (v[0], v[1], v[2]);
			double best = 1e30;
			for (const convex::Polytope &P : polys) {
				double out = -1e30;
				for (const convex::Face &f : P.f) out = std::max (out, dotp (f.n, p) - f.d);
				best = std::min (best, out);
			}
			miss = std::max (miss, best);
		}
		CHECK (miss <= tol);
	}
	/// the distance from p to a closed polyline
	double ToLoop (const P2 &p, const std::vector<P2> &L)
	{
		double best = 1e30;
		for (size_t i = 0; i < L.size (); i++) {
			const P2 &a = L[i], &b = L[(i + 1) % L.size ()];
			double dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
			double t = l2 > 0 ? std::max (0.0, std::min (1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2)) : 0;
			best = std::min (best, std::hypot (p[0] - a[0] - t * dx, p[1] - a[1] - t * dy));
		}
		return best;
	}
	/// a superellipse section's outline (as the v1 loft draws it), densely
	std::vector<P2> SuperLoop (const json &s, int n)
	{
		double a = s["width"].get<double> () / 2, bu = s["upper"].get<double> (), bl = s["lower"].get<double> (), ra = s["raise"].get<double> ();
		double nu = s["exponent"].get<double> (), nl = s.value ("flatBottom", false) ? 12.0 : nu;
		std::vector<P2> L;
		for (int i = 0; i < n; i++) {
			double th = 2 * PI * i / n, c = std::cos (th), si = std::sin (th);
			double e = si >= 0 ? nu : nl;
			L.push_back ({ a * (c < 0 ? -1 : 1) * std::pow (std::fabs (c), 2.0 / e), ra + (si >= 0 ? bu * std::pow (std::fabs (si), 2.0 / nu) : -bl * std::pow (std::fabs (si), 2.0 / nl)) });
		}
		return L;
	}
	double LoopArea (const std::vector<P2> &L)
	{
		double A = 0;
		for (size_t i = 0; i < L.size (); i++) { const P2 &a = L[i], &b = L[(i + 1) % L.size ()]; A += a[0] * b[1] - b[0] * a[1]; }
		return std::fabs (A) / 2;
	}
	/// the turning angle [deg] of a closed polyline at vertex i
	double Turn (const std::vector<P2> &L, size_t i)
	{
		size_t n = L.size ();
		const P2 &a = L[(i + n - 1) % n], &b = L[i], &c = L[(i + 1) % n];
		double ux = b[0] - a[0], uy = b[1] - a[1], vx = c[0] - b[0], vy = c[1] - b[1];
		return std::fabs (std::atan2 (ux * vy - uy * vx, ux * vx + uy * vy)) * 180 / PI;
	}
	size_t Nearest (const std::vector<P2> &L, const P2 &p)
	{
		size_t k = 0;
		for (size_t i = 1; i < L.size (); i++) if (std::hypot (L[i][0] - p[0], L[i][1] - p[1]) < std::hypot (L[k][0] - p[0], L[k][1] - p[1])) k = i;
		return k;
	}
	/// the brief's example section (a chine at x = 1.3, sharp)
	json Example (double at = 4.0)
	{
		return PtSec (at, { { 0.0, 1.1 }, { 0.9, 0.8 }, { 1.3, 0.0 }, { 0.0, -0.6 } }, 0.0, { 2 });
	}
}

TEST_CASE ("[v2] a superellipse section turned to points gives the same skin within 5 mm", "[v2]")
{
	// (each loft's sections share their exponents: between the sections the two skins are then the same surface)
	std::vector<json> lofts = {
		json{ { "sections", { Sec (0, 2.0, 2.0, 3, 0), Sec (3, 3.0, 2.2, 3, 0.2), Sec (7, 2.6, 1.6, 3, 0.3), Sec (9, 1.2, 1.0, 3, 0.4) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } },
		json{ { "sections", { Sec (0, 3.0, 3.0), Sec (2.5, 3.4, 2.8), Sec (6, 2.0, 1.6) } }, { "aft", { { "end", "open" } } }, { "fwd", { { "end", "flat" } } }, { "around", 96 } },
		Starter ("loft", "tube"),
	};
	// a flat-bottomed body (exponent 3 above, 12 below)
	{
		json s = json::array ({ Sec (0, 3, 2.4, 3, 0), Sec (4, 3.6, 2.8, 3, 0.1), Sec (8, 3.0, 2.2, 3, 0.1) });
		for (json &q : s) q["flatBottom"] = true;
		lofts.push_back (json{ { "sections", s }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } });
	}
	for (const json &p1 : lofts) {
		Result v1 = Gen ("loft", p1);
		json p2 = p1;
		for (json &s : p2["sections"]) {
			json q;
			REQUIRE (SectionToPoints (s, POINTS_PER_HALF, q));
			CHECK (q["points"].size () == (size_t)POINTS_PER_HALF);
			CHECK (q["points"].front ()["x"].get<double> () == 0.0);
			CHECK (q["points"].back ()["x"].get<double> () == 0.0);
			s = q;
		}
		Result v2 = Gen ("loft", p2);
		INFO (p1.dump ());
		CHECK (v2.version == 2);
		CHECK (v1.version == 1);
		// v2's skin vertices from v1's surface (its section at their station)
		double worst = 0;
		size_t n = 0;
		// (the skin's zones: a v1 flat cap's centre is not on the outline)
		auto skinOnly = [](const Result &r) { std::vector<Vec3> o; for (const Group &g : r.mesh.groups) if (g.label == "skin") for (const Vertex &v : g.vtx) o.push_back (v.p); return o; };
		for (const Vec3 &v : skinOnly (v2)) {
			json s;
			if (!LoftSectionAt (v1.params, v[2], s)) continue;
			worst = std::max (worst, ToLoop ({ v[0], v[1] }, SuperLoop (s, 4000)));
			n++;
		}
		CHECK (n > 500);
		CHECK (worst < 0.005);
		// and v1's from v2's (its outline at their station)
		worst = 0, n = 0;
		for (const Vec3 &v : skinOnly (v1)) {
			json s;
			if (!LoftSectionAt (v2.params, v[2], s)) continue;
			worst = std::max (worst, ToLoop ({ v[0], v[1] }, Outline (s, true, 4000)));
			n++;
		}
		CHECK (n > 500);
		CHECK (worst < 0.005);
		CHECK_THAT (v2.volume, WithinRel (v1.volume, 0.005));
		CHECK_THAT (v2.area, WithinRel (v1.area, 0.005));
	}
}

TEST_CASE ("[v2] 40 random freeform lofts", "[v2]")
{
	std::mt19937 rng (20261201);
	std::uniform_real_distribution<double> U (0.0, 1.0);
	const char *ends[4] = { "point", "flat", "open", "ring" };
	int made = 0, volumes = 0;
	for (int trial = 0; trial < 40; trial++) {
		const bool mirror = U (rng) < 0.75;
		const int np = 4 + (int)(U (rng) * 9);            // points per section
		const int ns = 2 + (int)(U (rng) * 5);            // sections
		std::vector<double> ang (np), rad (np);
		std::vector<int> sharp;
		for (int k = 0; k < np; k++) {
			// star-shaped about the centre: the angle down the right side (mirror) or clockwise round
			double f = mirror ? (double)k / (np - 1) : (double)k / np;
			ang[k] = PI / 2 - (mirror ? PI : 2 * PI) * f;
			if (k > 0 && (!mirror || k < np - 1)) ang[k] += (U (rng) - 0.5) * (mirror ? PI : 2 * PI) / np * 0.6;
			rad[k] = 0.5 + 1.2 * U (rng);
			if (U (rng) < 0.2) sharp.push_back (k);         // (a chine all along)
		}
		json secs = json::array ();
		double z = 0;
		for (int s = 0; s < ns; s++) {
			double sx = 0.6 + 0.8 * U (rng), sy = 0.6 + 0.8 * U (rng);
			std::vector<P2> pts;
			for (int k = 0; k < np; k++) {
				double r = rad[k] * (0.8 + 0.4 * U (rng));
				double x = sx * r * std::cos (ang[k]), y = sy * r * std::sin (ang[k]);
				if (mirror && (k == 0 || k == np - 1)) x = 0;
				pts.push_back ({ x, y });
			}
			secs.push_back (PtSec (z, pts, 0.4 * (U (rng) - 0.5), sharp));
			z += 0.5 + 3.5 * U (rng);
		}
		json p{ { "sections", secs }, { "mirror", mirror } };
		for (const char *e : { "aft", "fwd" }) {
			const char *end = ends[(int)(U (rng) * 4)];
			if (ns < 3 && std::string (end) == "point") end = "flat";
			p[e] = json{ { "end", end } };
			if (std::string (end) == "ring") p[e]["fit"] = LADDER[1 + (int)(U (rng) * 4)];
		}
		if (p["aft"]["end"] == "point" && p["fwd"]["end"] == "point") p["fwd"]["end"] = "flat";
		Result r;
		std::string err;
		bool ok = Generate ("loft", p, r, &err);
		INFO ("trial " << trial << ": " << err << " " << p.dump ());
		if (!ok) { CHECK (!err.empty ()); continue; }   // (sections too close for a ring, an outline that crosses: refused with a reason)
		made++;
		CHECK (r.version == 2);
		CHECK (r.params["mirror"] == mirror);
		CHECK (std::isfinite (r.mass));
		CHECK (std::isfinite (r.cg[0])); CHECK (std::isfinite (r.cg[1])); CHECK (std::isfinite (r.cg[2]));
		CHECK (std::isfinite (r.inertia[0])); CHECK (std::isfinite (r.inertia[1])); CHECK (std::isfinite (r.inertia[2]));
		// every hull convex, holding its piece of skin within 1 mm
		CheckHullsTight (r, 0.001);
		CheckHulls (r);
		// the same parameters, the same bytes; the canonical ones make the same shape
		Result b = Gen ("loft", p);
		CHECK (b.mesh.Text () == r.mesh.Text ());
		CHECK (b.hulls == r.hulls);
		CHECK (b.mass == r.mass);
		CHECK (b.hash == r.hash);
		Result c = Gen ("loft", r.params);
		CHECK (c.params == r.params);
		CHECK (c.mesh.Text () == r.mesh.Text ());
		const json &S = r.params["sections"];
		const bool tip0 = r.params["aft"]["end"] == "point", tip1 = r.params["fwd"]["end"] == "point";
		// no overshoot along the spine: each point's track between two sections stays within their values
		for (size_t k = 0; k + 1 < S.size (); k++) {
			if ((k == 0 && tip0) || (k + 2 == S.size () && tip1)) continue;
			double za = S[k]["at"].get<double> (), zb = S[k + 1]["at"].get<double> ();
			for (int i = 1; i < 5; i++) {
				json m;
				if (!LoftSectionAt (r.params, za + (zb - za) * i / 5, m)) continue;
				REQUIRE (m["points"].size () == S[k]["points"].size ());
				for (size_t q = 0; q < m["points"].size (); q++)
					for (const char *key : { "x", "y" }) {
						double a = S[k]["points"][q][key].get<double> (), bb = S[k + 1]["points"][q][key].get<double> (), v = m["points"][q][key].get<double> ();
						CHECK (v >= std::min (a, bb) - 1e-3);
						CHECK (v <= std::max (a, bb) + 1e-3);
					}
			}
		}
		// the volume: the outlines' areas integrated along the spine (not checked: a pointed end's nose, which is
		// not an outline; a point sharp on one section and smooth on the next (a fitted end's circle), which is
		// part-way sharp between them, as a section's yes-or-no "sharp" cannot say)
		if (tip0 || tip1) continue;
		bool mixed = false;
		for (size_t k = 0; k + 1 < S.size (); k++)
			for (size_t q = 0; q < S[k]["points"].size (); q++)
				if (S[k]["points"][q].value ("sharp", false) != S[k + 1]["points"][q].value ("sharp", false)) mixed = true;
		if (mixed) continue;
		const int M = r.params["around"].get<int> ();
		const bool ring0 = r.params["aft"]["end"] == "ring", ring1 = r.params["fwd"]["end"] == "ring";
		double z0 = S.front ()["at"].get<double> () + (ring0 ? RING_LIP : 0), z1 = S.back ()["at"].get<double> () - (ring1 ? RING_LIP : 0);
		const int steps = 600;
		double v = 0;
		for (int i = 0; i <= steps; i++) {
			double zz = z0 + (z1 - z0) * i / steps;
			json m;
			REQUIRE (LoftSectionAt (r.params, zz, m));
			double w = (i == 0 || i == steps) ? 1 : (i % 2 ? 4 : 2);
			v += w * LoopArea (Outline (m, mirror, M));
		}
		v *= (z1 - z0) / steps / 3;
		for (const char *e : { "aft", "fwd" })
			if (r.params[e]["end"] == "ring") { double R = r.params[e]["fit"].get<double> () / 2; int m = Sides (2 * R); v += m / 2.0 * R * R * std::sin (2 * PI / m) * RING_LIP; }
		CHECK_THAT (r.volume, WithinRel (v, 0.005));
		volumes++;
	}
	CHECK (made >= 30);
	CHECK (volumes >= 15);
}

TEST_CASE ("[v2] a sharp point stays a corner", "[v2]")
{
	json s = Example ();
	std::vector<P2> L = Outline (s, true, 64);
	REQUIRE (L.size () == 64);
	CHECK (L[0][0] == 0.0);                 // (clockwise from top centre)
	CHECK_THAT (L[0][1], WithinAbs (1.1, 1e-12));
	size_t k = Nearest (L, { 1.3, 0.0 });
	CHECK (std::hypot (L[k][0] - 1.3, L[k][1]) < 1e-9);
	CHECK (Turn (L, k) > 30);
	// the same point smooth: no corner (its turning shrinks as the samples grow; a corner's does not)
	json sm = s;
	sm["points"][2].erase ("sharp");
	std::vector<P2> Ls = Outline (sm, true, 256), Lf = Outline (s, true, 256);
	size_t ks = Nearest (Ls, { 1.3, 0.0 });
	CHECK (Turn (Ls, ks) < 10);
	CHECK (Turn (Lf, Nearest (Lf, { 1.3, 0.0 })) > 30);
	// the mirrored half: the left side the right one's mirror image
	for (size_t i = 1; i < L.size (); i++) {
		CHECK_THAT (L[i][0], WithinAbs (-L[L.size () - i][0], 1e-12));
		CHECK_THAT (L[i][1], WithinAbs (L[L.size () - i][1], 1e-12));
	}
	// a loft of it: the skin keeps the crease (the corner's vertex twice, with normals apart)
	Result r = Gen ("loft", json{ { "sections", { Example (0.0), Example (4.0) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } });
	const Group *g = r.mesh.Find ("skin");
	REQUIRE (g);
	double apart = 0;
	for (size_t i = 0; i < g->vtx.size (); i++)
		for (size_t j = i + 1; j < g->vtx.size (); j++)
			if (Dist (g->vtx[i].p, g->vtx[j].p) < 1e-9 && std::fabs (g->vtx[i].p[0] - 1.3) < 1e-6) {
				const Vec3 &a = g->vtx[i].n, &b = g->vtx[j].n;
				apart = std::max (apart, std::acos (std::max (-1.0, std::min (1.0, a[0] * b[0] + a[1] * b[1] + a[2] * b[2]))) * 180 / PI);
			}
	CHECK (apart > 30);
}

TEST_CASE ("[v2] a fitted end's skin meets the kit's ring with few points", "[v2]")
{
	// (4 points a half: the curve through the six points on the circle falls 2.6 % inside it between them)
	for (bool mirror : { true, false }) {
		json p = mirror
			? json{ { "sections", { Example (0), Example (3) } }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 2.0 } } } }
			: json{ { "mirror", false }, { "sections", { PtSec (0, { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } }, 0.2), PtSec (3, { { 0, 1.2 }, { 1.1, 0 }, { 0, -0.8 }, { -1.1, 0 } }, 0.2) } },
				{ "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 2.0 } } } };
		INFO ("mirror " << mirror);
		Result r = Gen ("loft", p);
		for (int e = 0; e < 2; e++) {
			const double zl = e ? 3.0 - RING_LIP : RING_LIP, R = e ? 1.0 : 1.5;
			const double ra = r.params["sections"][e]["raise"].get<double> ();
			const Group *g = r.mesh.Find ("skin");
			REQUIRE (g);
			double lo = 1e30, hi = 0;
			size_t n = 0;
			for (const Vertex &v : g->vtx)
				if (std::fabs (v.p[2] - zl) < 1e-6) { double d = std::hypot (v.p[0], v.p[1] - ra); lo = std::min (lo, d), hi = std::max (hi, d); n++; }
			INFO ("end " << e << ": radius " << lo << " .. " << hi);
			CHECK (n >= 64);
			CHECK (lo > R - 0.001);
			CHECK (hi < R + 0.001);
		}
		CheckHulls (r);
	}
}

TEST_CASE ("[v2] a crossing outline is refused", "[v2]")
{
	Result r;
	std::string err;
	// a point dragged across the mirror line: held on it
	json p{ { "sections", { PtSec (0, { { 0, 1 }, { 1, 0.4 }, { -0.3, -0.2 }, { 0.8, -0.7 }, { 0, -1 } }), PtSec (3, { { 0, 1 }, { 1, 0.4 }, { 0.6, -0.2 }, { 0.8, -0.7 }, { 0, -1 } }) } },
		{ "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	REQUIRE (Generate ("loft", p, r, &err));
	CHECK (r.params["sections"][0]["points"][2]["x"].get<double> () == 0.0);
	CHECK (std::isfinite (r.mass));
	for (const Vec3 &v : SkinPts (r)) CHECK (std::isfinite (v[0]));
	// an outline crossing itself: refused with a reason
	json x{ { "sections", { PtSec (0, { { 0, 1 }, { 1, -0.5 }, { 1, 0.5 }, { 0, -1 } }), PtSec (3, { { 0, 1 }, { 1, 0.6 }, { 1, -0.6 }, { 0, -1 } }) } },
		{ "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	err.clear ();
	CHECK_FALSE (Generate ("loft", x, r, &err));
	CHECK (err.find ("crosses") != std::string::npos);
	// a whole outline (no mirror) crossing itself
	json y{ { "sections", { PtSec (0, { { 0, 1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { -1, 1 } }), PtSec (3, { { 0, 1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { -1, 1 } }) } },
		{ "mirror", false }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	err.clear ();
	CHECK_FALSE (Generate ("loft", y, r, &err));
	CHECK (err.find ("crosses") != std::string::npos);
	// superellipse and points sections mixed, or points counts that differ: refused
	json m{ { "sections", { Sec (0, 2, 2), Example (3) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	err.clear ();
	CHECK_FALSE (Generate ("loft", m, r, &err));
	CHECK (!err.empty ());
	json c{ { "sections", { Example (0), PtSec (3, { { 0, 1 }, { 1, 0 }, { 0, -1 } }) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	err.clear ();
	CHECK_FALSE (Generate ("loft", c, r, &err));
	CHECK (err.find ("same number of points") != std::string::npos);
}

TEST_CASE ("[v2] degenerate lofts are refused or clamped", "[v2]")
{
	auto ends = [](json p) { p["aft"] = json{ { "end", "flat" } }; p["fwd"] = json{ { "end", "flat" } }; return p; };
	std::vector<std::pair<std::string, json>> cases = {
		{ "a zero-width section", ends (json{ { "sections", { Example (0), PtSec (3, { { 0, 1.1 }, { 0, 0.8 }, { 0, 0 }, { 0, -0.6 } }) } } }) },
		{ "all points equal", ends (json{ { "sections", { Example (0), PtSec (3, { { 0.5, 0.5 }, { 0.5, 0.5 }, { 0.5, 0.5 }, { 0.5, 0.5 } }) } } }) },
		{ "all points equal (no mirror)", ends (json{ { "mirror", false }, { "sections", { PtSec (0, { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } }), PtSec (3, { { 0.2, 0.2 }, { 0.2, 0.2 }, { 0.2, 0.2 }, { 0.2, 0.2 } }) } } }) },
		{ "two sections at the same station", ends (json{ { "sections", { Example (0), Example (2), Example (2) } } }) },
		{ "a section only a millimetre wide", ends (json{ { "sections", { Example (0), PtSec (3, { { 0, 1.1 }, { 0.0005, 0.8 }, { 0.0005, 0 }, { 0, -0.6 } }) } } }) },
	};
	for (auto &cs : cases) {
		INFO (cs.first << ": " << cs.second.dump ());
		Result r;
		std::string err;
		bool ok = Generate ("loft", cs.second, r, &err);
		if (!ok) { CHECK (!err.empty ()); continue; }
		CHECK (std::isfinite (r.mass));
		for (int i = 0; i < 3; i++) { CHECK (std::isfinite (r.cg[i])); CHECK (std::isfinite (r.inertia[i])); }
		double lo = 1e30, hi = -1e30;
		for (const Vec3 &v : SkinPts (r)) lo = std::min (lo, v[0]), hi = std::max (hi, v[0]);
		CHECK (hi - lo >= 0.01);
	}
}

TEST_CASE ("[v2] points added and taken off every section; versions", "[v2]")
{
	json p{ { "sections", { Example (0), Example (3), Example (6) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "point" } } } };
	Result a = Gen ("loft", p);
	json q = a.params;
	REQUIRE (InsertPoint (q, 0, 0.5));
	for (const json &s : q["sections"]) CHECK (s["points"].size () == 5);
	// (on the curve: the shape kept, but for the corner's span)
	std::vector<P2> before = Outline (a.params["sections"][1], true, 400), after = Outline (q["sections"][1], true, 400);
	const json &np = q["sections"][1]["points"][1];
	CHECK (ToLoop ({ np["x"].get<double> (), np["y"].get<double> () }, before) < 1e-3);
	Result b = Gen ("loft", q);
	CHECK (b.hash != a.hash);
	REQUIRE (DeletePoint (q, 1));
	for (const json &s : q["sections"]) CHECK (s["points"].size () == 4);
	CHECK (Gen ("loft", q).mesh.Text () == a.mesh.Text ());
	CHECK_FALSE (DeletePoint (q, 0));          // (a mirrored outline's centre points stay)
	CHECK_FALSE (DeletePoint (q, 3));
	CHECK_FALSE (InsertPoint (q, 3, 0.5));     // (no span after the last point of a mirrored half)
	json t = Starter ("loft", "tube");
	CHECK_FALSE (InsertPoint (t, 0, 0.5));     // (a superellipse loft)
	CHECK (DeletePoint (q, 2));
	CHECK_FALSE (DeletePoint (q, 1));          // (three points left)
	// a superellipse section as points: 16 per half by default, from top centre to bottom centre
	json sp;
	REQUIRE (SectionToPoints (Sec (2, 3, 2, 2, 0.5), POINTS_PER_HALF, sp));
	CHECK (sp["at"].get<double> () == 2.0);
	CHECK (sp["raise"].get<double> () == 0.5);
	CHECK (sp["points"].size () == 16);
	CHECK_THAT (sp["points"][0]["y"].get<double> (), WithinAbs (1.0, 1e-9));
	CHECK_THAT (sp["points"][15]["y"].get<double> (), WithinAbs (-1.0, 1e-9));
	CHECK_FALSE (SectionToPoints (Example (), 16, sp));
	// versions: a points loft is version 2 (a new name); asked for version 1, it is refused
	CHECK (VERSION == 2);
	CHECK (a.version == 2);
	CHECK (VersionOf ("loft", p) == 2);
	CHECK (VersionOf ("loft", t) == 1);
	CHECK (VersionOf ("panel", Starter ("panel", "wing")) == 1);
	Result r;
	std::string err;
	CHECK_FALSE (Generate ("loft", p, r, &err, 1));
	CHECK (!err.empty ());
	CHECK (Generate ("loft", t, r, &err, 1));
	CHECK (r.version == 1);
}

// =======================================================================
// [regions] design 19 (task 2.2): a cabin and a solid motor inside a loft or a body of revolution; a lifting
// body's planform

TEST_CASE ("[v2] a solid region's volume equals VolumeBetween", "[v2]")
{
	// a 3.0 m tube (both ends fitted, 6 m long; 64 sides) with a solid motor from 1 to 5 m
	json p = Starter ("loft", "tube");
	Result plain = Gen ("loft", p);
	CHECK_FALSE (plain.solid);
	p["solid"] = json{ { "from", 1.0 }, { "to", 5.0 }, { "burn", 40 } };
	Result r = Gen ("loft", p);
	REQUIRE (r.solid);
	CHECK (r.solid->z0 == 1.0);
	CHECK (r.solid->z1 == 5.0);
	CHECK_THAT (r.solid->volume, WithinRel (VolumeBetween (r, 1.0, 5.0), 0.001));
	const double poly = 64 / 2.0 * 1.5 * 1.5 * std::sin (2 * PI / 64);   // (the 64-sided section)
	CHECK_THAT (r.solid->volume, WithinRel (poly * 4.0, 0.001));
	CHECK (r.params["solid"]["burn"].get<double> () == 40.0);
	CHECK (r.mesh.Text () == plain.mesh.Text ());    // (a region is inside: the hull's mesh is the same)
	CHECK (r.hash != plain.hash);
	// a body of revolution (the 3.0 m ogive nose cone) and a freeform loft
	json o = Starter ("revolution", "ogive");
	o["solid"] = json{ { "from", 0.5 }, { "to", 3.0 } };
	Result ro = Gen ("revolution", o);
	REQUIRE (ro.solid);
	CHECK_THAT (ro.solid->volume, WithinRel (VolumeBetween (ro, 0.5, 3.0), 0.001));
	CHECK (ro.params["solid"]["burn"].get<double> () > 0);   // (a default burn time)
	json f{ { "sections", { Example (0), Example (3), Example (6) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "point" } } }, { "solid", { { "from", 0.5 }, { "to", 4.0 }, { "burn", 25.5 } } } };
	Result rf = Gen ("loft", f);
	REQUIRE (rf.solid);
	CHECK_THAT (rf.solid->volume, WithinRel (VolumeBetween (rf, 0.5, 4.0), 0.001));
	CHECK (rf.solid->volume > 0.5);
	// refused with a reason: backwards, outside the shape, no burn time, in a hollow shape
	Result x;
	std::string err;
	for (const json &bad : { json{ { "from", 5.0 }, { "to", 1.0 } }, json{ { "from", -1.0 }, { "to", 3.0 } }, json{ { "from", 1.0 }, { "to", 7.0 } }, json{ { "from", 1.0 }, { "to", 3.0 }, { "burn", 0 } } }) {
		json q = Starter ("loft", "tube");
		q["solid"] = bad;
		err.clear ();
		INFO (bad.dump ());
		CHECK_FALSE (Generate ("loft", q, x, &err));
		CHECK (!err.empty ());
	}
	json h = Starter ("revolution", "adapter");
	h["solid"] = json{ { "from", 0.2 }, { "to", 1.2 } };
	err.clear ();
	CHECK_FALSE (Generate ("revolution", h, x, &err));
	CHECK (!err.empty ());
}

TEST_CASE ("[v2] a cabin region is reported", "[v2]")
{
	json p = Starter ("loft", "body");
	Result plain = Gen ("loft", p);
	CHECK_FALSE (plain.cabin);
	p["cabin"] = json{ { "from", 9.0 }, { "to", 12.0 } };
	Result r = Gen ("loft", p);
	REQUIRE (r.cabin);
	CHECK ((*r.cabin)[0] == 9.0);
	CHECK ((*r.cabin)[1] == 12.0);
	CHECK (r.params["cabin"] == json ({ { "from", 9.0 }, { "to", 12.0 } }));
	CHECK (r.mesh.Text () == plain.mesh.Text ());
	CHECK (r.hash != plain.hash);
	CHECK_FALSE (r.solid);
	// the canonical parameters make it again; a body of revolution too; a freeform loft
	Result c = Gen ("loft", r.params);
	CHECK (c.params == r.params);
	REQUIRE (c.cabin);
	json o = Starter ("revolution", "dome");
	o["cabin"] = json{ { "from", 0.1 }, { "to", 0.6 } };
	REQUIRE (Gen ("revolution", o).cabin);
	json f{ { "sections", { Example (0), Example (3) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } }, { "cabin", { { "from", 1.0 }, { "to", 2.5 } } } };
	REQUIRE (Gen ("loft", f).cabin);
	// a cabin and a solid motor in the same place, a cabin outside the shape: refused
	Result x;
	std::string err;
	json both = p;
	both["solid"] = json{ { "from", 2.0 }, { "to", 10.0 } };
	CHECK_FALSE (Generate ("loft", both, x, &err));
	CHECK (err.find ("overlap") != std::string::npos);
	both["solid"] = json{ { "from", 2.0 }, { "to", 8.0 } };
	REQUIRE (Generate ("loft", both, x, &err));
	CHECK (x.cabin);
	CHECK (x.solid);
	json out = p;
	out["cabin"] = json{ { "from", 12.0 }, { "to", 14.0 } };
	err.clear ();
	CHECK_FALSE (Generate ("loft", out, x, &err));
	CHECK (!err.empty ());
}

TEST_CASE ("[v2] a lifting body's planform", "[v2]")
{
	// a 10 m x 4 m flat box (0.5 m thick), as superellipse (squarest) and freeform sections; the nose at +z
	json box{ { "sections", { Sec (0, 4, 0.5, 8), Sec (10, 4, 0.5, 8) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	json fbox{ { "sections", { PtSec (0, { { 0, 0.25 }, { 2, 0.25 }, { 2, -0.25 }, { 0, -0.25 } }, 0.0, { 1, 2 }), PtSec (10, { { 0, 0.25 }, { 2, 0.25 }, { 2, -0.25 }, { 0, -0.25 } }, 0.0, { 1, 2 }) } },
		{ "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
	for (json p : { box, fbox }) {
		INFO (p.dump ());
		CHECK_FALSE (Gen ("loft", p).body);
		p["liftingBody"] = true;
		Result r = Gen ("loft", p);
		REQUIRE (r.body);
		const Planform &b = *r.body;
		CHECK_THAT (b.area, WithinRel (40.0, 0.01));
		CHECK_THAT (b.span, WithinRel (4.0, 0.01));
		CHECK_THAT (b.mac, WithinRel (10.0, 0.01));
		CHECK_THAT (b.aspect, WithinRel (16.0 / 40.0, 0.02));
		CHECK_THAT (b.cp[2], WithinAbs (10.0 - 2.5, 0.05));
		CHECK_THAT (b.cp[0], WithinAbs (0.0, 1e-6));
		CHECK_THAT (b.normal[1], WithinAbs (1.0, 1e-12));
		CHECK (r.params["liftingBody"] == true);
	}
	// a tapered body (a delta in plan): its centroid aft of the middle, its quarter chord there
	json d{ { "sections", { Sec (0, 4, 0.5, 8), Sec (10, 0.4, 0.3, 8) } }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } }, { "liftingBody", true } };
	Result t = Gen ("loft", d);
	REQUIRE (t.body);
	CHECK_THAT (t.body->area, WithinRel (10 * (4 + 0.4) / 2, 0.02));
	CHECK (t.body->cp[2] > 3.0);
	CHECK (t.body->cp[2] < 7.5);
	// the v1 starters keep their bytes without the key (the goldens); false is not written
	json q = Starter ("loft", "body");
	q["liftingBody"] = false;
	CHECK (Gen ("loft", q).hash == Gen ("loft", Starter ("loft", "body")).hash);
}

// [r19] (design 19, task 5.1) the airframe templates: the bin's "Airframe" group (Creator/KitShapes.cpp),
// traced from the stock Delta-glider and Atlantis meshes
namespace {
	struct Template { const char *kind, *id, *title; };
	const Template AIRFRAME[] = {
		{ "loft", "dg_body", "Fuselage: DG lifting body" }, { "loft", "orbiter_body", "Fuselage: Shuttle orbiter body" },
		{ "loft", "slim_tube", "Fuselage: slim tube" }, { "loft", "cargo_body", "Fuselage: cargo body" },
		{ "loft", "dg_nose", "Nose: DG" }, { "loft", "blunt_nose", "Nose: blunt" }, { "loft", "pointed_nose", "Nose: pointed" },
		{ "loft", "dg_canopy", "Canopy: DG bubble" }, { "loft", "orbiter_canopy", "Canopy: Shuttle windscreen" },
		{ "loft", "dg_nacelle", "Nacelle: DG engine pod" }, { "loft", "oms_pod", "Nacelle: OMS pod" }, { "loft", "slim_pod", "Nacelle: slim" },
		{ "panel", "dg_delta", "Wing: DG delta" }, { "panel", "double_delta", "Wing: Shuttle double delta" },
		{ "panel", "straight", "Wing: straight" }, { "panel", "swept", "Wing: swept" },
		{ "panel", "fin", "Tail: single fin" }, { "panel", "dg_tipfins", "Tail: DG wingtip fins" }, { "panel", "vtail", "Tail: V-tail" },
		{ "panel", "canard_delta", "Canard: small delta" }, { "panel", "canard_straight", "Canard: straight" },
		{ "plate", "body_flap", "Flap: body flap" },
		{ "revolution", "ext_tank", "External tank" }, { "revolution", "srb", "Solid booster" },
	};
	bool Finite3 (const Vec3 &v) { return std::isfinite (v[0]) && std::isfinite (v[1]) && std::isfinite (v[2]); }
	const Node *NodeOf (const Result &r, const std::string &id) { for (const Node &n : r.nodes) if (n.id == id) return &n; return nullptr; }
}

TEST_CASE ("[r19] every airframe template generates, hulls convex, finite figures", "[r19]")
{
	for (const Template &t : AIRFRAME) {
		INFO (t.kind << "/" << t.id);
		std::string title;
		for (const auto &s : Starters (t.kind)) if (s.first == t.id) title = s.second;
		CHECK (title == t.title);
		json p = Starter (t.kind, t.id);
		REQUIRE (p.is_object ());
		Result r = Gen (t.kind, p);
		INFO (t.kind << "/" << t.id << ": " << r.hulls.size () << " hulls, " << r.mesh.Triangles () << " triangles, "
			<< r.volume << " m3, " << r.area << " m2, " << r.mass << " kg"); // [r19] (task 5.2: shown only on a failure)
		CheckHulls (r);
		CHECK (std::isfinite (r.volume));
		CHECK (r.volume > 0);
		CHECK (std::isfinite (r.area));
		CHECK (r.area > 0);
		CHECK (std::isfinite (r.mass));
		CHECK (r.mass > 0);
		CHECK (Finite3 (r.cg));
		CHECK (Finite3 (r.inertia));
		CHECK (r.inertia[0] > 0);
		CHECK (r.inertia[1] > 0);
		CHECK (r.inertia[2] > 0);
		for (const Group &g : r.mesh.groups) for (const Vertex &v : g.vtx) { if (!Finite3 (v.p) || !Finite3 (v.n)) FAIL ("a vertex not finite in " << g.label); }
		// the same bytes again
		Result again = Gen (t.kind, p);
		CHECK (again.mesh.Text () == r.mesh.Text ());
		CHECK (again.hulls == r.hulls);
		if (std::string (t.kind) == "loft") {
			// freeform sections (generator version 2), 8 points a half (a whole outline: 14)
			CHECK (r.version == 2);
			bool mirror = r.params.value ("mirror", true);
			for (const json &s : r.params["sections"]) CHECK (s["points"].size () == (mirror ? 8u : 14u));
		}
	}
	// the lifting bodies: a cabin and a top-view planform
	for (const char *id : { "dg_body", "orbiter_body" }) {
		INFO (id);
		Result r = Gen ("loft", Starter ("loft", id));
		CHECK (r.params.value ("liftingBody", false));
		REQUIRE (r.body);
		CHECK (r.body->area > 20);
		REQUIRE (r.cabin);
		CHECK ((*r.cabin)[1] > (*r.cabin)[0]);
	}
	// the DG nose ends in a 1.3 m ring (a dock fits it); a nacelle's open aft end is sized to an engine node
	{
		Result n = Gen ("loft", Starter ("loft", "dg_nose"));
		const Node *f = NodeOf (n, "fwd");
		REQUIRE (f);
		CHECK (f->kind == "stack");
		CHECK_THAT (f->size, WithinAbs (1.3, 1e-9));
	}
	for (const char *id : { "dg_nacelle", "oms_pod", "slim_pod" }) {
		INFO (id);
		Result n = Gen ("loft", Starter ("loft", id));
		CHECK (n.params["aft"]["end"] == "open");
		const Node *a = NodeOf (n, "aft");
		REQUIRE (a);
		bool near = false;
		for (double d : LADDER) if (std::fabs (a->size - d) < 0.05 * d) near = true;
		CHECK (near);
	}
	// the solid booster: a solid motor inside, its aft end node the nozzle's, the profile ending in a bell flare
	{
		Result s = Gen ("revolution", Starter ("revolution", "srb"));
		REQUIRE (s.solid);
		CHECK (s.solid->volume > 100);
		const Node *a = NodeOf (s, "aft");
		REQUIRE (a);
		CHECK (a->pos[2] == 0);
		const json &pts = s.params["points"];
		REQUIRE (pts.size () >= 3);
		CHECK (pts[0][0].get<double> () > pts[1][0].get<double> ()); // (the bell: widest at its exit, narrowing to the throat)
	}
}
