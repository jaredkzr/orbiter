// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "BaseKit.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace basekit {

std::string Lower (std::string s)
{
	for (char &c : s) c = (char)std::tolower ((unsigned char)c);
	return s;
}

static bool Numbers (std::istringstream &ss, double *v, int n)
{
	for (int i = 0; i < n; i++) if (!(ss >> v[i])) return false;
	std::string rest;
	return !(ss >> rest);
}

bool Catalogue::Parse (const std::string &text, std::string *err)
{
	std::vector<Piece> out;
	std::map<std::string, std::string> body, cls;
	std::string def;
	Piece *cur = nullptr;
	auto fail = [&](int line, const std::string &why) {
		if (err) *err = "line " + std::to_string (line) + ": " + why;
		return false;
	};
	std::istringstream in (text);
	std::string line;
	int n = 0;
	while (std::getline (in, line)) {
		n++;
		if (!line.empty () && line.back () == '\r') line.pop_back ();
		size_t c = line.find (';');
		if (c != std::string::npos) line.erase (c);
		std::istringstream ss (line);
		std::string key;
		if (!(ss >> key)) continue;
		std::string K = key;
		std::transform (K.begin (), K.end (), K.begin (), [](unsigned char ch) { return (char)std::toupper (ch); });
		if (!cur) {
			if (K == "PIECE") {
				std::string mesh, rest;
				if (!(ss >> mesh) || (ss >> rest)) return fail (n, "PIECE takes one mesh name");
				out.push_back (Piece ());
				cur = &out.back ();
				cur->mesh = mesh;
			} else if (K == "VARIANT_BODY" || K == "VARIANT_CLASS") {
				std::string a, b, rest;
				if (!(ss >> a >> b) || (ss >> rest)) return fail (n, key + " takes a name and a variant");
				(K == "VARIANT_BODY" ? body : cls)[Lower (a)] = b;
			} else if (K == "VARIANT_DEFAULT") {
				std::string rest;
				if (!(ss >> def) || (ss >> rest)) return fail (n, "VARIANT_DEFAULT takes a variant");
			} else return fail (n, "unknown keyword " + key);
			continue;
		}
		if (K == "END") { cur = nullptr; continue; }
		if (K == "NAME") {
			std::string rest;
			std::getline (ss >> std::ws, rest);
			if (rest.empty ()) return fail (n, "NAME without a name");
			cur->name = rest;
		} else if (K == "CATEGORY") {
			std::string rest;
			if (!(ss >> cur->category) || (ss >> rest)) return fail (n, "CATEGORY takes one word");
		} else if (K == "GROUP") {
			std::string rest;
			if (!(ss >> cur->group >> cur->variant) || (ss >> rest)) return fail (n, "GROUP takes a group and a variant");
		} else if (K == "BOX") {
			double v[6];
			if (!Numbers (ss, v, 6)) return fail (n, "BOX takes six numbers");
			std::copy (v, v + 3, cur->lo), std::copy (v + 3, v + 6, cur->hi);
			cur->hasBox = true;
		} else if (K == "LIGHT") {
			double v[7];
			if (!Numbers (ss, v, 7)) return fail (n, "LIGHT takes seven numbers");
			cur->lights.push_back ({ v[0], v[1], v[2], v[3], v[4], v[5], v[6] });
		} else if (K == "PORT") {
			double v[5];
			if (!Numbers (ss, v, 5)) return fail (n, "PORT takes five numbers");
			cur->ports.push_back ({ v[0], v[1], v[2], v[3], v[4] });
		} else if (K == "PAD") {
			double v[3];
			if (!Numbers (ss, v, 3)) return fail (n, "PAD takes three numbers");
			cur->hasPad = true, cur->padR = v[0], cur->padH = v[1], cur->padScale = v[2];
		} else return fail (n, "unknown keyword " + key);
	}
	if (cur) return fail (n, "PIECE " + cur->mesh + " without END");
	std::map<std::string, size_t> idx;
	for (size_t i = 0; i < out.size (); i++) {
		if (idx.count (Lower (out[i].mesh))) return fail (n, "PIECE " + out[i].mesh + " twice");
		idx[Lower (out[i].mesh)] = i;
	}
	pieces = std::move (out);
	index = std::move (idx);
	byBody = std::move (body);
	byClass = std::move (cls);
	defVariant = def;
	return true;
}

bool Catalogue::Load (const std::string &path, std::string *err)
{
	std::ifstream f (path, std::ios::binary);
	if (!f) {
		if (err) *err = "cannot read " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf ();
	if (!Parse (ss.str (), err)) {
		if (err) *err = path + ": " + *err;
		return false;
	}
	return true;
}

const Piece *Catalogue::Find (const std::string &mesh) const
{
	auto it = index.find (Lower (mesh));
	return it == index.end () ? nullptr : &pieces[it->second];
}

std::string Catalogue::Resolve (const std::string &group, const std::string &body, const std::string &surfaceClass) const
{
	auto mesh = [&](const std::string &variant) -> std::string {
		for (const Piece &p : pieces)
			if (p.group == group && p.variant == variant) return p.mesh;
		return "";
	};
	auto b = byBody.find (Lower (body));
	if (b != byBody.end ()) { std::string m = mesh (b->second); if (!m.empty ()) return m; }
	if (!surfaceClass.empty ()) {
		auto c = byClass.find (Lower (surfaceClass));
		if (c != byClass.end ()) { std::string m = mesh (c->second); if (!m.empty ()) return m; }
	}
	return mesh (defVariant);
}

// ---- kit lights

namespace {
const char *KIT_BEGIN = "; BEGIN kitlights";
const char *KIT_END = "; END kitlights";

// an object's line "KEY v..." (any case, leading blanks): its words after the key
bool Line (const basetext::Object &o, const char *key, std::vector<std::string> &words)
{
	for (const std::string &l : o.lines) {
		std::istringstream ss (l);
		std::string k;
		if (!(ss >> k) || Lower (k) != Lower (key)) continue;
		words.clear ();
		for (std::string w; ss >> w;) words.push_back (w);
		return true;
	}
	return false;
}
} // namespace

std::string SetKitLights (const std::string &vk, const basetext::Doc &d, const Catalogue &c)
{
	const bool floating = !basetext::Header (d, "Altitude").empty ();
	std::string lines;
	char buf[160];
	for (const basetext::Object &o : d.objects) {
		if (Lower (o.keyword) != "mesh") continue;
		std::vector<std::string> w;
		if (!Line (o, "FILE", w) || w.empty ()) continue;
		std::string f = Lower (w[0]);
		if (f.compare (0, 8, "basekit\\") != 0 && f.compare (0, 8, "basekit/") != 0) continue;
		const Piece *p = c.Find (f.substr (8));
		if (!p) continue;
		double pos[3] = { 0, 0, 0 }, rot = 0, sc[3] = { 1, 1, 1 };
		if (Line (o, "POS", w) && w.size () >= 3) for (int i = 0; i < 3; i++) pos[i] = std::atof (w[i].c_str ());
		if (Line (o, "ROT", w) && !w.empty ()) rot = std::atof (w[0].c_str ());
		if (Line (o, "SCALE", w) && !w.empty ()) {
			if (w.size () >= 3) for (int i = 0; i < 3; i++) sc[i] = std::atof (w[i].c_str ());
			else sc[0] = sc[1] = sc[2] = std::atof (w[0].c_str ());
		}
		double a = rot * 3.14159265358979323846 / 180.0;
		for (const Light &l : p->lights) {
			double x = l.x * sc[0], y = l.y * sc[1], z = l.z * sc[2];
			double X = std::cos (a) * x - std::sin (a) * z; // (Mesh::Rotate ROTATE_Y)
			double Z = std::sin (a) * x + std::cos (a) * z;
			snprintf (buf, sizeof (buf), "%s %.2f %.2f %.2f  %.2f %.2f %.2f  %.2f\n", floating ? "LIGHTABS" : "LIGHT",
				pos[0] + X, pos[1] + y, pos[2] + Z, l.r, l.g, l.b, l.size);
			lines += buf;
		}
	}
	size_t a = vk.find (KIT_BEGIN);
	if (a == std::string::npos && lines.empty ()) return vk;
	std::string block = std::string (KIT_BEGIN) + "\n; (made by Utils/BaseKit/kitlights.py: the kit's lights where the base puts its assets)\n" + lines + KIT_END + "\n";
	if (a != std::string::npos) {
		size_t b = vk.find (KIT_END, a);
		b = b == std::string::npos ? std::string::npos : vk.find ('\n', b);
		return vk.substr (0, a) + block + (b == std::string::npos ? std::string () : vk.substr (b + 1));
	}
	std::string text = vk;
	if (text.empty ()) text = "; Lights of " + basetext::Header (d, "Name") + " for the Vulkan client (base frame [m]: x south, y up, z east)\n";
	while (!text.empty () && text.back () == '\n') text.pop_back ();
	return text + "\n" + block;
}

// ---- footprints

namespace {
bool Numbers (const basetext::Object &o, const char *key, std::vector<double> &v)
{
	std::vector<std::string> w;
	if (!Line (o, key, w)) return false;
	v.clear ();
	for (const std::string &s : w) {
		char *end;
		double x = std::strtod (s.c_str (), &end);
		if (end == s.c_str ()) break;
		v.push_back (x);
	}
	return true;
}
} // namespace

namespace {
// an object's footprint; false: none of its own
bool FootprintOf (const basetext::Object &o, const Catalogue &c, Rect &r)
{
	const double PI = 3.14159265358979323846;
	std::string k = Lower (o.keyword);
	std::vector<double> a, b, w;
	if (k == "runwaylights") return false;
	if (k == "runway" || k == "road") { // (a road: M8)
		if (!Numbers (o, "END1", a) || !Numbers (o, "END2", b) || a.size () < 3 || b.size () < 3) return false;
		double width = Numbers (o, "WIDTH", w) && !w.empty () ? w[0] : k == "road" ? 8.0 : 50.0;
		r = { 0.5 * (a[0] + b[0]), 0.5 * (a[2] + b[2]), 0.5 * std::hypot (b[0] - a[0], b[2] - a[2]), 0.5 * width,
			std::atan2 (b[2] - a[2], b[0] - a[0]) * 180.0 / PI };
		return true;
	}
	double x, z, rot;
	if (!basetext::Place (o, x, z, rot)) return false;
	double sx = 1, sz = 1;
	bool scaled = Numbers (o, "SCALE", w) && !w.empty ();
	if (scaled) sx = std::fabs (w[0]), sz = std::fabs (w.size () >= 3 ? w[2] : w[0]);
	if (k.compare (0, 4, "lpad") == 0) {
		if (basetext::RaisedPad (o)) return false; // [basebuilder] M9 (a launch mount's: inside its mount's)
		r = { x, z, 40.0 * sx, 40.0 * sx, rot };
		return true;
	}
	const Piece *p = nullptr;
	std::vector<std::string> f;
	if (k == "mesh" && Line (o, "FILE", f) && !f.empty ()) {
		std::string fl = Lower (f[0]);
		if (fl.compare (0, 8, "basekit\\") == 0 || fl.compare (0, 8, "basekit/") == 0) p = c.Find (fl.substr (8));
	}
	if (p && p->hasBox) {
		double cx = 0.5 * (p->lo[0] + p->hi[0]) * sx, cz = 0.5 * (p->lo[2] + p->hi[2]) * sz;
		double ar = rot * PI / 180.0;
		r = { x + std::cos (ar) * cx - std::sin (ar) * cz, z + std::sin (ar) * cx + std::cos (ar) * cz,
			0.5 * (p->hi[0] - p->lo[0]) * sx, 0.5 * (p->hi[2] - p->lo[2]) * sz, rot };
		return true;
	}
	if (scaled && (k == "block" || k == "hangar" || k == "hangar2" || k == "hangar3")) { // (SCALE: the whole width and length, as Baseobj.cpp draws them)
		r = { x, z, 0.5 * sx, 0.5 * sz, rot };
		return true;
	}
	if (scaled && k == "tank") { // (SCALE: the radius)
		r = { x, z, sx, sz, rot };
		return true;
	}
	double h = scaled ? std::max (sx, sz) : MESH_REACH;
	r = { x, z, h, h, rot };
	return true;
}
} // namespace

const Piece *PieceOf (const basetext::Object &o, const Catalogue &c)
{
	std::vector<std::string> f;
	if (Lower (o.keyword) != "mesh" || !Line (o, "FILE", f) || f.empty ()) return nullptr;
	std::string fl = Lower (f[0]);
	if (fl.compare (0, 8, "basekit\\") != 0 && fl.compare (0, 8, "basekit/") != 0) return nullptr;
	return c.Find (fl.substr (8));
}

void SyncMounts (basetext::Doc &d, const Catalogue &c)
{
	struct Mount { size_t obj; const Piece *p; double x, z, rot; int pad = -1; };
	std::vector<Mount> mounts;
	std::vector<size_t> raised;
	for (size_t i = 0; i < d.objects.size (); i++) {
		const basetext::Object &o = d.objects[i];
		const Piece *p = PieceOf (o, c);
		double x, z, rot;
		if (p && p->hasPad && basetext::Place (o, x, z, rot)) mounts.push_back ({ i, p, x, z, rot });
		else if (basetext::RaisedPad (o)) raised.push_back (i);
	}
	std::vector<bool> used (raised.size (), false);
	for (Mount &m : mounts) // (a pad already on its mount)
		for (size_t k = 0; k < raised.size () && m.pad < 0; k++) {
			double x, z, rot;
			if (!used[k] && basetext::Place (d.objects[raised[k]], x, z, rot) && std::hypot (x - m.x, z - m.z) <= 0.01) used[k] = true, m.pad = (int)k;
		}
	for (Mount &m : mounts) // (a moved mount: a pad left at no mount)
		for (size_t k = 0; k < raised.size () && m.pad < 0; k++)
			if (!used[k]) used[k] = true, m.pad = (int)k;
	std::vector<basetext::Object> added;
	for (const Mount &m : mounts) {
		basetext::Object want = basetext::MakeMountPad (m.x, m.z, m.rot, m.p->padScale, m.p->padH, m.p->padR);
		if (m.pad < 0) { added.push_back (want); continue; }
		basetext::Object &o = d.objects[raised[m.pad]];
		if (o.keyword != want.keyword || o.lines != want.lines) o.keyword = want.keyword, o.lines = want.lines;
	}
	for (size_t k = raised.size (); k-- > 0;)
		if (!used[k]) d.objects.erase (d.objects.begin () + raised[k]);
	for (basetext::Object &o : added) d.objects.push_back (o);
}

std::vector<Rect> Footprints (const basetext::Doc &d, const Catalogue &c, std::vector<int> *owner)
{
	std::vector<Rect> out;
	if (owner) owner->clear ();
	for (size_t i = 0; i < d.objects.size (); i++) {
		Rect r;
		if (!FootprintOf (d.objects[i], c, r)) continue;
		out.push_back (r);
		if (owner) owner->push_back ((int)i);
	}
	return out;
}

namespace {
// a footprint's corners (x, z), as Footprints turns a piece
void RectCorners (const Rect &r, double cx[4], double cz[4])
{
	const double PI = 3.14159265358979323846;
	double a = r.rotDeg * PI / 180.0, c = std::cos (a), s = std::sin (a);
	const double sx[4] = { -1, 1, 1, -1 }, sz[4] = { -1, -1, 1, 1 };
	for (int i = 0; i < 4; i++) {
		double lx = sx[i] * r.hx, lz = sz[i] * r.hz;
		cx[i] = r.x + c * lx - s * lz;
		cz[i] = r.z + s * lx + c * lz;
	}
}
// the corners of b project apart from a along a's axes, or a's apart from b's
bool Separated (const Rect &a, const Rect &b)
{
	double bx[4], bz[4];
	RectCorners (b, bx, bz);
	const double PI = 3.14159265358979323846;
	double ang = a.rotDeg * PI / 180.0, c = std::cos (ang), s = std::sin (ang);
	const double ax[2][2] = { { c, s }, { -s, c } }; // (a's own x and z axes)
	const double half[2] = { a.hx, a.hz };
	for (int k = 0; k < 2; k++) {
		double lo = 1e30, hi = -1e30;
		for (int i = 0; i < 4; i++) {
			double p = (bx[i] - a.x) * ax[k][0] + (bz[i] - a.z) * ax[k][1];
			lo = std::min (lo, p), hi = std::max (hi, p);
		}
		const double EPS = 1e-6;
		if (lo >= half[k] - EPS || hi <= -half[k] + EPS) return true;
	}
	return false;
}
} // namespace

bool Overlap (const Rect &a, const Rect &b)
{
	return !Separated (a, b) && !Separated (b, a);
}

Poly RectPoly (const Rect &r)
{
	double cx[4], cz[4];
	RectCorners (r, cx, cz);
	return { { cx[0], cz[0] }, { cx[1], cz[1] }, { cx[2], cz[2] }, { cx[3], cz[3] } };
}

namespace {
// p clipped to the side of the line a->b where s * cross > 0 (s +1: left)
Poly ClipHalf (const Poly &p, const Pt &a, const Pt &b, double s)
{
	Poly out;
	auto side = [&](const Pt &q) { return s * ((b.x - a.x) * (q.z - a.z) - (b.z - a.z) * (q.x - a.x)); };
	for (size_t i = 0; i < p.size (); i++) {
		const Pt &c = p[i], &d = p[(i + 1) % p.size ()];
		double sc = side (c), sd = side (d);
		if (sc >= 0.0) out.push_back (c);
		if ((sc >= 0.0) != (sd >= 0.0) && sc != sd) {
			double t = sc / (sc - sd);
			out.push_back ({ c.x + t * (d.x - c.x), c.z + t * (d.z - c.z) });
		}
	}
	return out;
}
double Area2 (const Poly &p)
{
	double a = 0.0;
	for (size_t i = 0; i < p.size (); i++) a += p[i].x * p[(i + 1) % p.size ()].z - p[(i + 1) % p.size ()].x * p[i].z;
	return a;
}
} // namespace

std::vector<Poly> Subtract (const Poly &a, const Poly &b)
{
	// (each of b's edges in turn: the part of a outside it is a piece; the rest goes on)
	const double EPS = 1e-9;
	if (b.size () < 3 || a.size () < 3) return { a };
	{	// (apart: a whole, not split along b's edges' lines)
		double ax0 = 1e300, ax1 = -1e300, az0 = 1e300, az1 = -1e300, bx0 = 1e300, bx1 = -1e300, bz0 = 1e300, bz1 = -1e300;
		for (const Pt &p : a) ax0 = std::min (ax0, p.x), ax1 = std::max (ax1, p.x), az0 = std::min (az0, p.z), az1 = std::max (az1, p.z);
		for (const Pt &p : b) bx0 = std::min (bx0, p.x), bx1 = std::max (bx1, p.x), bz0 = std::min (bz0, p.z), bz1 = std::max (bz1, p.z);
		if (ax1 <= bx0 || bx1 <= ax0 || az1 <= bz0 || bz1 <= az0) return { a };
	}
	double orient = Area2 (b) > 0.0 ? 1.0 : -1.0; // (b's inside: left of its edges if counter-clockwise)
	std::vector<Poly> out;
	Poly rest = a;
	for (size_t i = 0; i < b.size () && rest.size () >= 3; i++) {
		const Pt &p = b[i], &q = b[(i + 1) % b.size ()];
		Poly outside = ClipHalf (rest, p, q, -orient);
		if (outside.size () >= 3 && std::fabs (Area2 (outside)) > EPS) out.push_back (outside);
		rest = ClipHalf (rest, p, q, orient);
	}
	if (rest.size () < 3 || std::fabs (Area2 (rest)) <= EPS) return out; // (the rest: inside b)
	return out;
}

std::vector<Rect> PatchAreas (const basetext::Doc &d, const Catalogue &c, double margin, std::vector<int> *group)
{
	std::vector<Rect> out;
	if (group) group->clear ();
	if (basetext::Floating (d)) return out;
	for (const basetext::Object &o : d.objects) {
		std::vector<std::string> f;
		if (Lower (o.keyword) != "mesh" || basetext::IsAerostat (o) || !Line (o, "FILE", f) || f.empty ()) continue;
		std::string fl = Lower (f[0]);
		if (fl.compare (0, 8, "basekit\\") != 0 && fl.compare (0, 8, "basekit/") != 0) continue;
		const Piece *p = c.Find (fl.substr (8));
		Rect r;
		if (!p || !p->hasBox || !FootprintOf (o, c, r)) continue;
		r.hx += margin, r.hz += margin;
		out.push_back (r);
	}
	if (group) { // (overlapping areas: one cluster, numbered from 1 in order of their first area)
		size_t n = out.size ();
		std::vector<size_t> up (n);
		for (size_t i = 0; i < n; i++) up[i] = i;
		std::function<size_t (size_t)> root = [&](size_t i) { return up[i] == i ? i : up[i] = root (up[i]); };
		for (size_t i = 0; i < n; i++)
			for (size_t j = i + 1; j < n; j++)
				if (Overlap (out[i], out[j])) up[root (j)] = root (i);
		std::map<size_t, int> num;
		for (size_t i = 0; i < n; i++) {
			size_t r = root (i);
			if (!num.count (r)) { int k = (int)num.size () + 1; num[r] = k; }
			group->push_back (num[r]);
		}
	}
	return out;
}

double Distance (const std::vector<Rect> &r, double x, double z)
{
	const double PI = 3.14159265358979323846;
	double best = 1e30;
	for (const Rect &q : r) {
		double a = q.rotDeg * PI / 180.0, dx = x - q.x, dz = z - q.z;
		double lx = std::cos (a) * dx + std::sin (a) * dz, lz = -std::sin (a) * dx + std::cos (a) * dz; // (into its frame)
		double ex = std::max (0.0, std::fabs (lx) - q.hx), ez = std::max (0.0, std::fabs (lz) - q.hz);
		best = std::min (best, std::hypot (ex, ez));
	}
	return best;
}

} // namespace basekit
