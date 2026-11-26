// Vessel definitions built from parts (stage 5): part transforms (rot,
// scale, mirrorOf), nodes and attachments, per-part collision, drag and
// structure keys, mass properties of rotated parts; without Orbiter.
// The schema: Doc/VesselDef.md (Part).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "VesselDef.h"
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>

using namespace vdef;
using Catch::Matchers::WithinAbs;

namespace {

bool HasPath (const std::vector<Finding> &f, Finding::Level lvl, const std::string &path)
{
	for (const auto &x : f) if (x.level == lvl && x.path == path) return true;
	return false;
}

void CheckVec (const Vec3 &a, const Vec3 &b, double tol = 1e-9)
{
	for (int i = 0; i < 3; i++) CHECK_THAT(a[i], WithinAbs(b[i], tol));
}

std::string ReadText (const std::string &path)
{
	std::ifstream in(path, std::ios::binary);
	std::stringstream ss; ss << in.rdbuf();
	return ss.str();
}

// a small parts tree to break in the tests below
const char *TREE = R"({
  "format": 1, "class": "Tree", "size": 3,
  "parts": [
    {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [1, 1, 1],
     "nodes": [ {"id": "r", "pos": [2, 0, 0], "dir": [1, 0, 0]}, {"id": "l", "pos": [-2, 0, 0], "dir": [-1, 0, 0]} ]},
    {"id": "wing_r", "mesh": "Cyl", "attach": {"to": "core", "node": "r", "at": "root"},
     "pos": [3, 0, 0], "rot": [0, 0, -90], "mass": 50, "inertia": [1, 2, 3],
     "nodes": [ {"id": "root", "pos": [0, -1, 0], "dir": [0, -1, 0]} ],
     "collision": {"hulls": [ [[0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]] ]},
     "drag": {"cw": 1.2, "area": 2},
     "structure": {"strength": 5000, "maxTemp": 900, "leaf": true}},
    {"id": "wing_l", "mirrorOf": "wing_r", "attach": {"to": "core", "node": "l", "at": "root"}}
  ]
})";

} // namespace

TEST_CASE("Part rotations: Orbiter's sense, x then y then z", "[VesselDef][Parts]")
{
	auto apply = [](const Vec3 &rot, const Vec3 &p) {
		Mat3 R = RotationDeg(rot);
		return Vec3{R[0]*p[0] + R[1]*p[1] + R[2]*p[2], R[3]*p[0] + R[4]*p[1] + R[5]*p[2], R[6]*p[0] + R[7]*p[1] + R[8]*p[2]};
	};
	CheckVec(apply({0, 0, 90}, {1, 0, 0}), {0, 1, 0});   // (as an animation's rotate about +z: +x to +y)
	CheckVec(apply({90, 0, 0}, {0, 1, 0}), {0, 0, 1});
	CheckVec(apply({0, 90, 0}, {0, 0, 1}), {1, 0, 0});
	// x first: +y turned to +z by x, then z leaves it
	CheckVec(apply({90, 0, 90}, {0, 1, 0}), {0, 0, 1});
	CheckVec(apply({90, 0, 90}, {1, 0, 0}), {0, 1, 0});
	// back from the matrix (the exporter): any rotation and scale
	std::mt19937 rng(7);
	std::uniform_real_distribution<double> ang(-179, 179), sc(0.1, 5);
	for (int i = 0; i < 50; i++) {
		Vec3 r{ang(rng), ang(rng) / 2.05, ang(rng)};
		double s = sc(rng);
		Mat3 L = RotationDeg(r);
		for (double &x : L) x *= s;
		Vec3 r2; double s2;
		REQUIRE(FromLinear(L, r2, s2));
		CHECK_THAT(s2, WithinAbs(s, 1e-9));
		Mat3 L2 = RotationDeg(r2);
		for (int k = 0; k < 9; k++) CHECK_THAT(L2[k] * s2, WithinAbs(L[k], 1e-9));
	}
	Mat3 M{-1, 0, 0, 0, 1, 0, 0, 0, 1};
	Vec3 r; double s;
	CHECK_FALSE(FromLinear(M, r, s)); // (a mirror is not a rot and scale)
}

TEST_CASE("Parts parse, validate and write back", "[VesselDef][Parts]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(TREE, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	REQUIRE(d.parts.size() == 3);
	const Part &w = d.parts[1];
	CHECK(w.parent == "core");
	CHECK(w.attachNode == "r");
	CHECK(w.attachAt == "root");
	CHECK(w.collision == "hulls");
	CHECK(w.hulls.size() == 1);
	REQUIRE(w.drag);
	CHECK(w.drag->cw == 1.2);
	CHECK(*w.structure.strength == 5000);
	CHECK(w.structure.leaf);
	// the mirror image takes everything from its source
	const Part &m = d.parts[2];
	CHECK(&DataOf(d, m) == &d.parts[1]);
	Placement pr = PlacementOf(d, w), pl = PlacementOf(d, m);
	CHECK(pl.mirrored);
	CheckVec(pl.pos, {-3, 0, 0});
	// a point of the wing: mirrored in x = 0
	Vec3 a = pr.Apply({0.3, 0.7, 0.2}), b = pl.Apply({0.3, 0.7, 0.2});
	CheckVec(b, {-a[0], a[1], a[2]});
	// the nodes meet (no warnings about them)
	CHECK_FALSE(HasPath(f, Finding::WARNING, "parts/wing_r/attach"));
	CHECK_FALSE(HasPath(f, Finding::WARNING, "parts/wing_l/attach"));
	// canonical: written, read, written the same
	std::string t = Write(d);
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(t, d2, f2));
	CHECK(Write(d2) == t);
	// a mirror part writes only what it gives
	CHECK(t.find("\"mirrorOf\": \"wing_r\"") != std::string::npos);
	auto j = json::parse(t);
	CHECK(j["parts"][2].size() == 3); // id, attach, mirrorOf
	CHECK(j["parts"][1]["attach"]["node"] == "r");
	CHECK(j["parts"][1]["rot"][2] == -90);
	CHECK_FALSE(j["parts"][1].contains("scale")); // (default 1: left out)
}

TEST_CASE("Part tree errors name the element", "[VesselDef][Parts]")
{
	auto check = [](const std::string &edit, Finding::Level lvl, const std::string &path) {
		json j = json::parse(TREE, nullptr, true, true);
		json e = json::parse(edit);
		j.merge_patch(e);
		VesselDef d;
		std::vector<Finding> f;
		Parse(j.dump(), d, f);
		Validate(d, f);
		INFO(edit);
		for (const auto &x : f) INFO(ToString(x));
		CHECK(HasPath(f, lvl, path));
	};
	auto parts = [](const std::string &p1, const std::string &p2) {
		json j = json::parse(TREE, nullptr, true, true);
		json a = j["parts"];
		if (!p1.empty()) a[1].merge_patch(json::parse(p1));
		if (!p2.empty()) a[2].merge_patch(json::parse(p2));
		return json({{"parts", a}}).dump();
	};
	// an attachment to a node the parent does not have; its own node missing
	check(parts(R"({"attach": {"node": "nose"}})", ""), Finding::ERROR, "parts/wing_r/attach/node");
	check(parts(R"({"attach": {"at": "tip"}})", ""), Finding::ERROR, "parts/wing_r/attach/at");
	// nodes that do not meet (moved off), or face the same way
	check(parts(R"({"pos": [3.5, 0, 0]})", ""), Finding::WARNING, "parts/wing_r/attach");
	// duplicate node ids
	check(parts(R"({"nodes": [ {"id": "root", "pos": [0, -1, 0], "dir": [0, -1, 0]}, {"id": "root", "pos": [0, 1, 0]} ]})", ""),
		Finding::ERROR, "parts/wing_r/nodes/root");
	// no parent part; two roots; a cycle
	check(parts(R"({"attach": {"to": "nobody"}})", ""), Finding::ERROR, "parts/wing_r/attach/to");
	check(parts("", R"({"attach": null})"), Finding::ERROR, "parts");
	check(parts(R"({"attach": {"to": "wing_l", "node": null, "at": null}})", R"({"attach": {"to": "wing_r", "node": null, "at": null}})"),
		Finding::ERROR, "parts/wing_r/parent");
	// a mirror image gives no data of its own, and mirrors no mirror image
	check(parts("", R"({"mesh": "ShuttlePB"})"), Finding::ERROR, "parts/wing_l/mesh");
	check(parts("", R"({"mirrorOf": "nothing"})"), Finding::ERROR, "parts/wing_l/mirrorOf");
	{
		json j = json::parse(TREE, nullptr, true, true);
		j["parts"].push_back(json::parse(R"({"id": "wing_x", "mirrorOf": "wing_l", "parent": "core"})"));
		VesselDef d; std::vector<Finding> f;
		Parse(j.dump(), d, f); Validate(d, f);
		CHECK(HasPath(f, Finding::ERROR, "parts/wing_x/mirrorOf"));
	}
	// bad values
	check(parts(R"({"scale": 0})", ""), Finding::ERROR, "parts/wing_r/scale");
	check(parts(R"({"inertia": "guess"})", ""), Finding::ERROR, "parts/wing_r/inertia");
	check(parts(R"({"collision": "sometimes"})", ""), Finding::ERROR, "parts/wing_r/collision");
	check(parts(R"({"structure": {"strength": -1}})", ""), Finding::ERROR, "parts/wing_r/structure/strength");
	check(parts(R"({"id": "wing r"})", ""), Finding::ERROR, "parts/wing r");
	// a touchdown point in a part's frame: the part must exist
	check(R"({"gear": {"sets": [ {"id": "g", "points": [
		{"part": "nope", "pos": [0, -1, 1], "stiffness": 1e4, "damping": 1e3},
		{"pos": [1, -1, -1], "stiffness": 1e4, "damping": 1e3},
		{"pos": [-1, -1, -1], "stiffness": 1e4, "damping": 1e3} ]} ]}})", Finding::ERROR, "gear/sets/g/points/#0/part");
}

TEST_CASE("Mass properties of rotated, scaled and mirrored parts", "[VesselDef][Parts]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(TREE, d, f));
	// the wing's moments turn with it: rot z -90 swaps x and y
	MassProps m = ComputeMassProps(d);
	const Vec3 &cr = m.partCg[1], &cl = m.partCg[2];
	CheckVec(cr, {3, 0, 0});
	CheckVec(cl, {-3, 0, 0});
	CheckVec(m.cg, {0, 0, 0});
	// Ixx: core 500*1 + each wing 50*(2 [its y moment, now along x]); Iyy: 500 + 2*50*(1 + 9); Izz: 500 + 2*50*(3 + 9)
	CHECK_THAT(m.pmi[0] * 600, WithinAbs(500 + 2 * 50 * 2.0, 1e-9));
	CHECK_THAT(m.pmi[1] * 600, WithinAbs(500 + 2 * 50 * (1.0 + 9), 1e-9));
	CHECK_THAT(m.pmi[2] * 600, WithinAbs(500 + 2 * 50 * (3.0 + 9), 1e-9));
	for (double v : m.offdiag) CHECK_THAT(v, WithinAbs(0, 1e-9)); // (symmetric)

	// a turned part's products of inertia: kept as dropped products (yz:
	// the same for the mirror image; xy, xz: opposite, they cancel)
	d.parts[1].rot = {45, 0, 0};
	m = ComputeMassProps(d);
	CHECK_THAT(m.offdiag[1] * 600, WithinAbs(2 * 50 * 0.5, 1e-9)); // (-(I_yz): (3 - 2)/2 per wing)
	CHECK_THAT(m.offdiag[0], WithinAbs(0, 1e-9));
	d.parts[1].rot = {0, 0, -45};
	m = ComputeMassProps(d);
	CHECK_THAT(m.offdiag[0], WithinAbs(0, 1e-9));

	// a cg given in the part's frame: turned and scaled with it, mirrored
	// for the mirror image (the wing: rot z -90, so its +y is +x)
	d.parts[1].rot = {0, 0, -90};
	d.parts[1].scale = 2;
	d.parts[1].cg = Vec3{0, 0.5, 0};
	m = ComputeMassProps(d);
	CheckVec(m.partCg[1], {4, 0, 0});
	CheckVec(m.partCg[2], {-4, 0, 0});
	CheckVec(PlacementOf(d, d.parts[1]).Unapply(m.partCg[1]), {0, 0.5, 0});
	CheckVec(PlacementOf(d, d.parts[2]).Unapply(m.partCg[2]), {0, 0.5, 0});
	d.parts[1].scale = 1;
	d.parts[1].cg.reset();

	// "auto": a unit cube's solid, about its centroid, scaled by 2
	VesselDef c;
	Part p; p.id = "box"; p.mass = 10; p.inertiaAuto = true; p.scale = 2; p.pos = {1, 0, 0};
	c.parts = {p};
	auto cube = [](const Part &, Vec3 &cen, Mat3 &I) {
		cen = {0.5, 0.5, 0.5};
		I = {1.0/6, 0, 0, 0, 1.0/6, 0, 0, 0, 1.0/6};
		return true;
	};
	m = ComputeMassProps(c, cube);
	CheckVec(m.cg, {2, 1, 1});             // (pos + 2 * centroid)
	CheckVec(m.pmi, {4.0/6, 4.0/6, 4.0/6}); // (scale squared)
	// without the solid: a point mass at pos
	m = ComputeMassProps(c);
	CheckVec(m.cg, {1, 0, 0});
	CheckVec(m.pmi, {0, 0, 0});
}

TEST_CASE("Positions in a part's frame move to the design frame", "[VesselDef][Parts]")
{
	VesselDef d;
	std::vector<Finding> f;
	json j = json::parse(TREE, nullptr, true, true);
	j["gear"] = json::parse(R"({"sets": [ {"id": "g", "points": [
		{"part": "wing_r", "pos": [0, 1, 0], "stiffness": 1e4, "damping": 1e3},
		{"part": "wing_l", "pos": [0, 1, 0], "stiffness": 1e4, "damping": 1e3},
		{"pos": [0, -1, 2], "stiffness": 1e4, "damping": 1e3} ]} ]})");
	REQUIRE(Parse(j.dump(), d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	std::string before = Write(d);
	CHECK(before.find("\"part\": \"wing_r\"") != std::string::npos); // (written as given)
	ResolvePartFrames(d);
	// the wing's +y (rot z -90) is +x: 1 m beyond its pos; the mirror's -x
	CheckVec(d.gear.sets[0].points[0].pos, {4, 0, 0});
	CheckVec(d.gear.sets[0].points[1].pos, {-4, 0, 0});
	CheckVec(d.gear.sets[0].points[2].pos, {0, -1, 2});
	CHECK(d.gear.sets[0].points[0].part.empty());
}

TEST_CASE("The parts test vessel is valid and its nodes meet", "[VesselDef][Parts]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(ParseFile(std::string(SOURCE_DIR) + "/Tests/Parts/PartsTest/vessel.def", d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	for (const auto &x : f) CHECK_FALSE(x.path.find("/attach") != std::string::npos); // (every joint's nodes meet)
	CHECK(d.parts.size() == 7);
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(Write(d), d2, f2));
	CHECK(Write(d2) == Write(d));
}
