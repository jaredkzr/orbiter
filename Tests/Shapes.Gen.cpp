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
				miss = std::max (miss, best);
			}
		}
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
	size_t n = 0;
	for (const char *k : KINDS)
		for (const auto &s : Starters (k)) {
			Result r = Gen (k, Starter (k, s.first));
			std::string text = TextHash (r.mesh.Text ());
			const Golden *g = nullptr;
			for (const Golden &x : GOLDEN_V1) if (std::string (x.kind) == k && s.first == x.id) g = &x;
			INFO ("{ \"" << k << "\", \"" << s.first << "\", \"" << r.hash << "\", \"" << text << "\" },");
			CHECK (g);
			if (!g) continue;
			CHECK (r.hash == g->name);
			CHECK (text == g->text);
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
