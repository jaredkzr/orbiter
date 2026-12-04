// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panes19] Shape mode's four flat panes (ShapePanes.h): the layout, the projections (zoom, pan, fit, the
// shared scale), the drawing (grid, the ship faint behind, the part's lines, the handles) and the mouse.

#include "ShapePanesInt.h"
#include "RefImages.h" // [refimg19]
#include "Orbiter.h" // [refimg19] (the graphics client: an image as a texture)
#include "GraphicsAPI.h"
#include "Build.h"
#include "ShapeGen.h"
#include "Viewport.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

extern Orbiter *g_pOrbiter; // [refimg19]

namespace creator {
namespace panes {

const char *const NAMES[COUNT] = { "side", "top", "front", "section" };

namespace in {
	const char *const TITLES[COUNT] = { "SIDE", "TOP", "FRONT", "SECTION" };
	State &T () { static State s; return s; }

	float Head () { return ui::Px (30); }
	// a pane's drawing area (under its header)
	void Area (Pane p, ImVec2 &p0, ImVec2 &p1)
	{
		const ImVec4 &r = T().rect[p];
		p0 = ImVec2 (r.x + 1, r.y + Head () + 1), p1 = ImVec2 (r.z - 1, r.w - 1);
	}
	ImVec2 Mid (Pane p) { ImVec2 a, b; Area (p, a, b); return ImVec2 ((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f); }
	bool In (const ImVec4 &r, const ImVec2 &m) { return m.x >= r.x && m.x <= r.z && m.y >= r.y && m.y <= r.w; }
	bool Shared (Pane p) { return p != SECTION || T().sectionShared; }
	double Num (const json &j, const char *k, double d) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
	std::string Fmt (const char *f, double v) { char b[64]; snprintf (b, sizeof (b), f, v); return b; }

	const vdef::Part *Shaped () { return H().doc.def.FindPart (shapeedit::S().part); }
	// a point of the shaped part in a pane: Side, Top and Front show the design frame (the part placed),
	// Section the part's own frame
	P2 InPane (Pane p, const vdef::Placement &pl, const Vec3 &q)
	{
		Vec3 w = p == SECTION ? q : pl.Apply (q);
		int ia, ib;
		Axes (p, ia, ib);
		return P2{ w[ia], w[ib] };
	}
	ImVec2 Scr (Pane p, const P2 &q) { return T().o[p].ToScreen (q[0], q[1]); }

	// ---- 2D helpers --------------------------------------------------------------------------

	std::vector<P2> Hull2 (std::vector<P2> p)
	{
		std::sort (p.begin (), p.end ());
		p.erase (std::unique (p.begin (), p.end ()), p.end ());
		if (p.size () < 3) return p;
		std::vector<P2> h (2 * p.size ());
		size_t k = 0;
		auto cr = [](const P2 &o, const P2 &a, const P2 &b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); };
		for (size_t i = 0; i < p.size (); i++) { while (k >= 2 && cr (h[k - 2], h[k - 1], p[i]) <= 0) k--; h[k++] = p[i]; }
		for (size_t i = p.size () - 1, t = k + 1; i > 0; i--) { while (k >= t && cr (h[k - 2], h[k - 1], p[i - 1]) <= 0) k--; h[k++] = p[i - 1]; }
		h.resize (k - 1);
		return h;
	}
	float SegDist (const ImVec2 &m, const ImVec2 &a, const ImVec2 &b)
	{
		float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
		float t = l2 > 0 ? std::clamp (((m.x - a.x) * dx + (m.y - a.y) * dy) / l2, 0.0f, 1.0f) : 0.0f;
		float ex = a.x + t * dx - m.x, ey = a.y + t * dy - m.y;
		return std::sqrt (ex * ex + ey * ey);
	}
	void Poly (ImDrawList *dl, Pane p, const std::vector<P2> &q, ImU32 col, float th, bool closed)
	{
		if (q.size () < 2) return;
		std::vector<ImVec2> s;
		s.reserve (q.size ());
		for (const P2 &a : q) s.push_back (Scr (p, a));
		dl->AddPolyline (s.data (), (int)s.size (), col, closed ? ImDrawFlags_Closed : 0, th);
	}
	void Filled (ImDrawList *dl, Pane p, const std::vector<P2> &hull, ImU32 col)
	{
		if (hull.size () < 3) return;
		std::vector<ImVec2> s;
		for (const P2 &a : hull) s.push_back (Scr (p, a));
		dl->AddConvexPolyFilled (s.data (), (int)s.size (), col);
	}
	void Dashed (ImDrawList *dl, ImVec2 a, ImVec2 b, ImU32 col, float th, float dash)
	{
		float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt (dx * dx + dy * dy);
		if (l < 1) return;
		for (float t = 0; t < l; t += 2 * dash) {
			float e = std::min (l, t + dash);
			dl->AddLine (ImVec2 (a.x + dx * t / l, a.y + dy * t / l), ImVec2 (a.x + dx * e / l, a.y + dy * e / l), col, th);
		}
	}

	// ---- the loft's lines (the live parameters; kept while they stand) ------------------------

	// a superellipse section's point at angle th (as the generator's: the upper and lower exponents)
	P2 Super (const json &s, double th)
	{
		double a = Num (s, "width", 1) / 2, bu = Num (s, "upper", 0.5), bl = Num (s, "lower", 0.5), ra = Num (s, "raise"), n = Num (s, "exponent", 2);
		double nl = s.value ("flatBottom", false) ? 12.0 : n;
		double c = std::cos (th), sn = std::sin (th);
		double nn = sn >= 0 ? n : nl;
		double x = a * (c < 0 ? -1 : 1) * std::pow (std::fabs (c), 2.0 / nn);
		double y = ra + (sn >= 0 ? bu * std::pow (std::fabs (sn), 2.0 / n) : -bl * std::pow (std::fabs (sn), 2.0 / nl));
		return P2{ x, y };
	}
	void SectionLines (const json &s, bool mirror, Sample &out)
	{
		out.z = Num (s, "at");
		out.outline.clear (), out.pts.clear ();
		if (s.contains ("points")) {
			for (const auto &q : shapegen::Outline (s, mirror, 64)) out.outline.push_back (P2{ q[0], q[1] });
			double ra = Num (s, "raise");
			for (const json &q : s["points"]) {
				double x = Num (q, "x"), y = Num (q, "y") + ra;
				out.pts.push_back (P2{ x, y });
				if (mirror && std::fabs (x) > 1e-9) out.pts.push_back (P2{ -x, y });
			}
			return;
		}
		for (int i = 0; i < 64; i++) out.outline.push_back (Super (s, 2 * PI * i / 64));
		for (int i = 0; i < 16; i++) out.pts.push_back (Super (s, 2 * PI * i / 16));
	}
	// a pointed end's nose at s (0 its base .. 1 the tip): the base scaled by the generator's curve
	Sample Nose (const Sample &base, double raBase, double raTip, double s, double blunt, double z)
	{
		double q = 1.0 + blunt;
		double f = std::pow (std::max (0.0, 1.0 - std::pow (std::clamp (s, 0.0, 1.0), q)), 1.0 / q);
		double ra = raBase + (raTip - raBase) * s;
		Sample o;
		o.z = z;
		for (const P2 &p : base.outline) o.outline.push_back (P2{ p[0] * f, ra + (p[1] - raBase) * f });
		for (const P2 &p : base.pts) o.pts.push_back (P2{ p[0] * f, ra + (p[1] - raBase) * f });
		return o;
	}
	const Loft &LoftLines (const json &params)
	{
		static Loft L;
		std::string key = params.dump ();
		if (key == L.key) return L;
		L = Loft ();
		L.key = key;
		json c;
		if (!shapegen::Canonical ("loft", params, c) || !c.contains ("sections") || c["sections"].size () < 2) return L;
		const json &S = c["sections"];
		size_t ns = S.size ();
		bool mirror = c.value ("mirror", true);
		for (const json &s : S) { Sample a; SectionLines (s, mirror, a); L.sec.push_back (a); }
		bool tip[2] = { c["aft"].value ("end", std::string ()) == "point", c["fwd"].value ("end", std::string ()) == "point" };
		const int N = 10;   // (samples per span)
		for (size_t k = 0; k + 1 < ns; k++) {
			double z0 = L.sec[k].z, z1 = L.sec[k + 1].z;
			bool noseAft = k == 0 && tip[0], noseFwd = k + 2 == ns && tip[1];
			for (int i = (k == 0 ? 0 : 1); i <= N; i++) {
				double z = z0 + (z1 - z0) * i / N;
				if (noseAft || noseFwd) {
					const Sample &b = noseAft ? L.sec[1] : L.sec[ns - 2];
					double raB = Num (noseAft ? S[1] : S[ns - 2], "raise"), raT = Num (noseAft ? S[0] : S[ns - 1], "raise");
					double s = noseAft ? (z1 - z) / std::max (1e-9, z1 - z0) : (z - z0) / std::max (1e-9, z1 - z0);
					L.along.push_back (Nose (b, raB, raT, s, Num (noseAft ? c["aft"] : c["fwd"], "blunt", 1.0), z));
					continue;
				}
				json sec;
				if (!shapegen::LoftSectionAt (c, z, sec)) continue;
				Sample a;
				SectionLines (sec, mirror, a);
				a.z = z;
				L.along.push_back (a);
			}
		}
		L.ok = L.along.size () >= 2;
		return L;
	}

	// ---- the rest of the ship (each hull's outline in the pane's plane, kept while the ship stands) ----

	struct Context {
		std::string key;
		std::vector<std::vector<P2>> hulls[3];   // Side, Top, Front (design frame)
		std::vector<std::string> owner;
	};
	// what the parts' placed hulls depend on: each part's id, mesh, placement (position, its linear map: turn,
	// scale, mirror) and its hulls' points (hashed); [fix1] made once a frame
	std::string ShipKey (const vdef::VesselDef &d)
	{
		static std::string key;
		static int frame = -1;
		static const vdef::VesselDef *def = nullptr;
		if (frame == ImGui::GetFrameCount () && def == &d) return key;
		frame = ImGui::GetFrameCount (), def = &d;
		key.clear ();
		for (const vdef::Part &p : d.parts) {
			vdef::Placement pl = vdef::PlacementOf (d, p);
			const vdef::Part &src = vdef::DataOf (d, p);
			uint64_t h = 1469598103934665603ull;
			for (const auto &hl : src.hulls) {
				h = (h ^ hl.size ()) * 1099511628211ull;
				for (const Vec3 &v : hl)
					for (double c : v) { uint64_t u; memcpy (&u, &c, sizeof (u)); h = (h ^ u) * 1099511628211ull; }
			}
			char b[400];
			snprintf (b, sizeof (b), "|%.9g,%.9g,%.9g;%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g;%d;%zu;%016llx;", pl.pos[0], pl.pos[1], pl.pos[2],
				pl.lin[0], pl.lin[1], pl.lin[2], pl.lin[3], pl.lin[4], pl.lin[5], pl.lin[6], pl.lin[7], pl.lin[8], pl.mirrored ? 1 : 0,
				src.hulls.size (), (unsigned long long)h);
			key += p.id + ":" + src.mesh + b;
		}
		return key;
	}
	const Context &ShipLines (const vdef::VesselDef &d)
	{
		static Context C;
		std::string key = ShipKey (d);
		if (key == C.key) return C;
		C = Context ();
		C.key = key;
		for (const vdef::Part &p : d.parts) {
			const vdef::Part &src = vdef::DataOf (d, p);
			vdef::Placement pl = vdef::PlacementOf (d, p);
			for (const auto &hl : src.hulls) {
				for (int k = 0; k < 3; k++) {
					int ia, ib;
					Axes ((Pane)k, ia, ib);
					std::vector<P2> q;
					for (const Vec3 &v : hl) { Vec3 w = pl.Apply (v); q.push_back (P2{ w[ia], w[ib] }); }
					C.hulls[k].push_back (Hull2 (q));
				}
				C.owner.push_back (p.id);
			}
		}
		return C;
	}
	// the other parts cut at the station (Section): each hull's cut, in the shaped part's frame
	struct Cut { std::string key; std::vector<std::vector<P2>> polys; std::vector<std::string> who; };
	const Cut &CutAt (const vdef::VesselDef &d, const std::string &part, const vdef::Placement &pl, double z)
	{
		static Cut C;
		std::string key = ShipKey (d) + "#" + part + Fmt ("#%.4f", z);
		if (key == C.key) return C;
		C = Cut ();
		C.key = key;
		for (const vdef::Part &p : d.parts) {
			if (p.id == part) continue;
			const vdef::Part &src = vdef::DataOf (d, p);
			vdef::Placement pp = vdef::PlacementOf (d, p);
			for (const auto &hl : src.hulls) {
				std::vector<Vec3> q;
				double lo = 1e30, hi = -1e30;
				for (const Vec3 &v : hl) { Vec3 w = pl.Unapply (pp.Apply (v)); q.push_back (w); lo = std::min (lo, w[2]), hi = std::max (hi, w[2]); }
				if (lo > z || hi < z) continue;
				// (a convex hull's cut: where the segments between its points cross the plane, their hull)
				std::vector<P2> x;
				for (size_t i = 0; i < q.size (); i++)
					for (size_t j = i + 1; j < q.size (); j++) {
						double a = q[i][2] - z, b = q[j][2] - z;
						if ((a < 0) == (b < 0) && a != 0) continue;
						double t = a == b ? 0 : a / (a - b);
						x.push_back (P2{ q[i][0] + (q[j][0] - q[i][0]) * t, q[i][1] + (q[j][1] - q[i][1]) * t });
					}
				std::vector<P2> h = Hull2 (x);
				if (h.size () >= 3) C.polys.push_back (h), C.who.push_back (p.id);
			}
		}
		return C;
	}

	// ---- what a pane fits: the part's box, or the ship's ----------------------------------------

	void Grow (double b[4], const P2 &q) { b[0] = std::min (b[0], q[0]), b[1] = std::min (b[1], q[1]), b[2] = std::max (b[2], q[0]), b[3] = std::max (b[3], q[1]); }
	bool BoxOf (Pane p, bool ship, double b[4])
	{
		b[0] = b[1] = 1e30, b[2] = b[3] = -1e30;
		const vdef::VesselDef &d = H().doc.def;
		const vdef::Part *sp = Shaped ();
		if (!sp) return false;
		vdef::Placement pl = vdef::PlacementOf (d, *sp);
		if (ship) {
			int ia, ib;
			Axes (p, ia, ib);
			for (const vdef::Part &pt : d.parts) {
				const vdef::Part &src = vdef::DataOf (d, pt);
				vdef::Placement pp = vdef::PlacementOf (d, pt);
				for (const auto &hl : src.hulls)
					for (const Vec3 &v : hl) {
						Vec3 w = pp.Apply (v);
						if (p == SECTION) w = pl.Unapply (w);   // (Section: the shaped part's frame)
						Grow (b, P2{ w[ia], w[ib] });
					}
			}
		} else {
			std::string kind = shapeedit::Kind ();
			const json &P = shapeedit::Params ();
			if (kind == "loft") {
				const Loft &L = LoftLines (P);
				for (const Sample &s : L.along) for (const P2 &q : s.outline) Grow (b, InPane (p, pl, Vec3{ q[0], q[1], s.z }));
				for (const auto &hl : sp->hulls) for (const Vec3 &v : hl) Grow (b, InPane (p, pl, v));
			} else if (!KindBox (p, b)) for (const auto &hl : sp->hulls) for (const Vec3 &v : hl) Grow (b, InPane (p, pl, v)); // [4.3]
		}
		return b[0] <= b[2] && b[1] <= b[3];
	}

	// fit one pane alone, or the shared ones to one scale (the smallest that fits each), centred
	void FitPanes (Pane over, bool ship)
	{
		State &t = T();
		auto fitOne = [&](Pane p, double ppm) {
			double b[4];
			if (!BoxOf (p, ship, b)) return;
			ImVec2 p0, p1;
			Area (p, p0, p1);
			Ortho o = Fit (p0, p1, b[0], b[1], b[2], b[3]);
			if (ppm > 0) {
				ImVec2 c ((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
				o.ppm = (float)ppm;
				o.origin = ImVec2 (c.x + (float)(0.5 * (b[0] + b[2]) * ppm), c.y + (float)(0.5 * (b[1] + b[3]) * ppm));
			}
			t.o[p] = o;
		};
		if (over == SECTION && !t.sectionShared) { fitOne (SECTION, 0); return; }
		double ppm = 1e30;
		for (int i = 0; i < COUNT; i++) {
			if (!Shared ((Pane)i)) continue;
			double b[4];
			if (!BoxOf ((Pane)i, ship, b)) continue;
			ImVec2 p0, p1;
			Area ((Pane)i, p0, p1);
			ppm = std::min (ppm, (double)Fit (p0, p1, b[0], b[1], b[2], b[3]).ppm);
		}
		if (ppm >= 1e29) return;
		ppm = std::clamp (ppm, 0.5, 20000.0);
		for (int i = 0; i < COUNT; i++) if (Shared ((Pane)i)) fitOne ((Pane)i, ppm);
		if (over == NONE && !t.sectionShared) fitOne (SECTION, 0);
	}

	void Zoom (Pane p, const ImVec2 &mp, double factor)
	{
		State &t = T();
		float f = (float)(std::clamp (t.o[p].ppm * factor, 0.5, 20000.0) / t.o[p].ppm);
		ZoomAt (t.o[p], mp, f);
		if (!Shared (p)) return;
		for (int i = 0; i < COUNT; i++) {
			Pane q = (Pane)i;
			if (q == p || !Shared (q)) continue;
			ImVec2 at = Mid (q);
			if ((p == SIDE && q == TOP) || (p == TOP && q == SIDE)) at.x = mp.x;   // (the stations kept in line)
			ZoomAt (t.o[q], at, f);
			t.o[q].ppm = t.o[p].ppm;
		}
	}

	// Section joined to the shared scale (zoomed about its middle to it), or its own zoom again
	void SetSectionShared (bool shared)
	{
		State &t = T();
		t.sectionShared = shared;
		if (!shared) return;
		ZoomAt (t.o[SECTION], Mid (SECTION), t.o[SIDE].ppm / t.o[SECTION].ppm);
		t.o[SECTION].ppm = t.o[SIDE].ppm;
	}

	// ---- [refimg19] the reference images, under the grid ------------------------------------------------

	struct RefTex { SURFHANDLE s = nullptr; int w = 0, h = 0; };
	std::map<std::string, RefTex> &RefTexs () { static std::map<std::string, RefTex> m; return m; }
	const RefTex *RefTexture (const std::string &path)
	{
		auto &m = RefTexs ();
		auto it = m.find (path);
		if (it == m.end ()) {
			RefTex r;
			std::string kind, note;
			auto *gc = g_pOrbiter ? g_pOrbiter->GetGraphicsClient () : nullptr;
			if (gc && refimg::Load (path, note) && refimg::Header (path, kind, r.w, r.h, note))
				r.s = gc->clbkLoadSurface (path.c_str (), OAPISURFACE_TEXTURE, true);
			it = m.emplace (path, r).first;
		}
		return it->second.s ? &it->second : nullptr;
	}
	void ReleaseRefs ()
	{
		auto *gc = g_pOrbiter ? g_pOrbiter->GetGraphicsClient () : nullptr;
		for (auto &r : RefTexs ()) if (r.second.s && gc) gc->clbkReleaseSurface (r.second.s);
		RefTexs ().clear ();
	}
	// a view's entry (null: none)
	const json *RefOf (Pane p)
	{
		const json *e = refimg::Entries (H().doc.def.extra);
		return e && p < SECTION && e->contains (NAMES[p]) && (*e)[NAMES[p]].is_object () ? &(*e)[NAMES[p]] : nullptr;
	}
	// an image point [px] to the pane's (a, b) [m] and back: point "a" of the entry is at "at", mpp metres a pixel
	bool RefMap (const json &e, double &mpp, double &au, double &av, double &atA, double &atB)
	{
		mpp = refimg::MetresPerPixel (e);
		if (mpp <= 0 || !e.contains ("at") || !e["at"].is_array () || e["at"].size () != 2) return false;
		au = e["a"][0].get<double> (), av = e["a"][1].get<double> (), atA = e["at"][0].get<double> (), atB = e["at"][1].get<double> ();
		return true;
	}
	void DrawRef (ImDrawList *dl, Pane p)
	{
		const json *e = RefOf (p);
		if (!e || !e->contains ("file") || !(*e)["file"].is_string ()) return;
		const RefTex *t = RefTexture (refimg::Resolve ((*e)["file"].get<std::string> (), H().doc.Dir ()));
		double mpp, au, av, atA, atB;
		if (!t || !RefMap (*e, mpp, au, av, atA, atB)) return;
		auto *gc = g_pOrbiter->GetGraphicsClient ();
		const Ortho &o = T().o[p];
		ImVec2 p0 = o.ToScreen (atA + au * mpp, atB + av * mpp), p1 = o.ToScreen (atA - (t->w - au) * mpp, atB - (t->h - av) * mpp);
		float alpha = (float)std::clamp (e->value ("opacity", 0.5), 0.05, 1.0);
		dl->AddImage ((ImTextureID)gc->clbkImGuiSurfaceTexture (t->s), p0, p1, ImVec2 (0, 0), ImVec2 (1, 1), IM_COL32 (255, 255, 255, (int)(alpha * 255)));
		// the scale's two points, while they are clicked
		shapeedit::State &s = shapeedit::S();
		if (s.refPane == (int)p && s.refCalib >= 2) {
			for (int i = 0; i < (s.refCalib >= 3 ? 2 : 1); i++) {
				ImVec2 q = i ? s.refB : s.refA;
				ImVec2 at = o.ToScreen (atA - (q.x - au) * mpp, atB - (q.y - av) * mpp);
				dl->AddCircle (at, ui::Px (7), ui::Col32 (ui::CAUTION), 16, 2.0f);
				dl->AddLine (ImVec2 (at.x - ui::Px (10), at.y), ImVec2 (at.x + ui::Px (10), at.y), ui::Col32 (ui::CAUTION), 1.5f);
				dl->AddLine (ImVec2 (at.x, at.y - ui::Px (10)), ImVec2 (at.x, at.y + ui::Px (10)), ui::Col32 (ui::CAUTION), 1.5f);
			}
		}
	}
	// a click in a view with an image while its scale is set: the point on the image (true: taken)
	bool RefClick (Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		if (s.refCalib < 1 || s.refCalib > 2 || s.refPane != (int)p) return false;
		const json *e = RefOf (p);
		double mpp, au, av, atA, atB;
		if (!e || !RefMap (*e, mpp, au, av, atA, atB)) { s.refCalib = 0; return false; }
		double A, B;
		T().o[p].ToWorld (mp, A, B);
		ImVec2 q ((float)(au + (atA - A) / mpp), (float)(av + (atB - B) / mpp));
		if (s.refCalib == 1) s.refA = q, s.refCalib = 2, H().status = "Now the second point on the image", H().statusError = false, H().statusT = 0;
		else s.refB = q, s.refCalib = 3, H().status = "Type the metres between the two points (Reference images, on the right)", H().statusError = false, H().statusT = 0;
		return true;
	}

	// ---- the grid and the frame ------------------------------------------------------------------

	void Grid (ImDrawList *dl, Pane p)
	{
		const Ortho &o = T().o[p];
		ImVec2 p0, p1;
		Area (p, p0, p1);
		static const double steps[] = { 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100 };
		double step = steps[10];
		for (double s : steps) if (s * o.ppm >= ui::Px (14)) { step = s; break; }
		double major = step < 0.2 ? 1.0 : step < 1 ? 5.0 : step < 10 ? 10.0 : 100.0;
		double a0, b0, a1, b1;
		o.ToWorld (p1, a0, b0), o.ToWorld (p0, a1, b1);   // (a grows to the left, b up)
		auto line = [&](double v, bool across) {
			bool zero = std::fabs (v) < step * 1e-3;
			bool maj = std::fabs (v / major - std::round (v / major)) < 1e-4;
			ImU32 c = zero ? ui::Col32 (ui::TEXT_FAINT, 0.5f) : ui::Col32 (ui::LINE, maj ? 0.55f : 0.22f);
			if (across) { float x = o.ToScreen (v, 0).x; dl->AddLine (ImVec2 (x, p0.y), ImVec2 (x, p1.y), c, 1.0f); }
			else { float y = o.ToScreen (0, v).y; dl->AddLine (ImVec2 (p0.x, y), ImVec2 (p1.x, y), c, 1.0f); }
		};
		if ((a1 - a0) / step < 400) for (double i = std::ceil (a0 / step); i * step <= a1; i++) line (i * step, true);
		if ((b1 - b0) / step < 400) for (double i = std::ceil (b0 / step); i * step <= b1; i++) line (i * step, false);
	}

	void Frame (ImDrawList *dl, Pane p, const std::string &title, const std::string &right)
	{
		const ImVec4 &r = T().rect[p];
		ImVec2 a (r.x, r.y), b (r.z, r.w);
		float hh = Head ();
		const ui::Fonts &f = ui::GetFonts ();
		dl->AddRectFilled (a, b, ui::Col32 (ui::PANEL, 1.0f), ui::Px (8));
		dl->AddRectFilled (a, ImVec2 (b.x, a.y + hh), ui::Col32 (ui::WINDOW, 1.0f), ui::Px (8), ImDrawFlags_RoundCornersTop);
		dl->AddLine (ImVec2 (a.x, a.y + hh), ImVec2 (b.x, a.y + hh), ui::Col32 (ui::LINE), 1.0f);
		ui::PushFont (f.strong, ui::SIZE_SMALL);
		dl->AddText (ImVec2 (a.x + ui::Px (12), a.y + (hh - ImGui::GetFontSize ()) * 0.5f), ui::Col32 (ui::TEXT_DIM), title.c_str ());
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
		ImVec2 rs = ImGui::CalcTextSize (right.c_str ());
		dl->AddText (ImVec2 (b.x - rs.x - ui::Px (12), a.y + (hh - ImGui::GetFontSize ()) * 0.5f), ui::Col32 (ui::TEXT_FAINT), right.c_str ());
		ui::PopFont ();
		ImVec2 m = Mid (p);
		uianchor::Set ((std::string ("shape.pane.") + NAMES[p]).c_str (), m.x, m.y);
	}
	void Border (ImDrawList *dl, Pane p)
	{
		const ImVec4 &r = T().rect[p];
		dl->AddRect (ImVec2 (r.x, r.y), ImVec2 (r.z, r.w), ui::Col32 (ui::LINE, 0.9f), ui::Px (8));
	}
	// the Section header's link: own zoom / shared scale (its rectangle)
	ImVec4 LinkRect ()
	{
		const ImVec4 &r = T().rect[SECTION];
		return ImVec4 (r.z - ui::Px (150), r.y, r.z, r.y + Head ());
	}

	// ---- the handles in a pane ---------------------------------------------------------------------

	std::vector<Grip> &Grips () { static std::vector<Grip> g; return g; }
	// [shapeops19] a points loft's grips: its points (Section), the silhouettes and stations (Side, Top), the
	// selection's corners (Section, two or more points)
	std::vector<PGrip> &PGrips () { static std::vector<PGrip> g; return g; }
	bool PointsLoft () { return shapeedit::Kind () == "loft" && shapeedit::IsPoints (shapeedit::Params ()); }
	void Grab (ImDrawList *dl, const ImVec2 &at, bool on, bool sharp, float alpha)
	{
		float r = ui::Px (on ? 6.0f : 4.5f);
		ImU32 fill = on ? ui::Col32 (ui::ACCENT) : ui::Col32 (ui::WINDOW, 1.0f), edge = ui::Col32 (ui::ACCENT, alpha);
		if (sharp) {
			dl->AddQuadFilled (ImVec2 (at.x, at.y - r), ImVec2 (at.x + r, at.y), ImVec2 (at.x, at.y + r), ImVec2 (at.x - r, at.y), fill);
			dl->AddQuad (ImVec2 (at.x, at.y - r), ImVec2 (at.x + r, at.y), ImVec2 (at.x, at.y + r), ImVec2 (at.x - r, at.y), edge, 1.6f);
		} else {
			dl->AddCircleFilled (at, r, fill, 16);
			dl->AddCircle (at, r, edge, 16, 1.6f);
		}
		if (on) dl->AddCircle (at, r + ui::Px (4), ui::Col32 (ui::ACCENT, 0.35f), 20, 1.5f);
	}
	// which handles a pane shows (a fuselage: Section its outline's, Side the top and bottom and the
	// station, Top the width; a wing: Top its planform's)
	bool PaneShows (Pane p, const std::string &kind, int h)
	{
		using namespace shapeedit;
		if (kind == "loft" && PointsLoft ()) return p == SECTION && h == H_RAISE; // [shapeops19] (the points, silhouettes and stations: PGrips)
		if (kind == "loft") {
			if (p == SIDE) return h == H_TOP || h == H_BOTTOM || h == H_ALONG || h == H_RAISE;
			if (p == TOP) return h == H_SIDE;
			if (p == SECTION) return h == H_SIDE || h == H_TOP || h == H_BOTTOM || h == H_CORNER || h == H_RAISE;
			return false;
		}
		if (kind == "panel") return p == FacePane () && (h == H_TIP_LE || h == H_TIP_TE || h == H_ROOT_TE); // ([fix1] was Top)
		return false;
	}

	void DrawHandles (ImDrawList *dl, Pane p, const vdef::Placement &pl, const ImVec2 &mp, bool overPane)
	{
		using namespace shapeedit;
		shapeedit::State &s = shapeedit::S();
		std::string kind = shapeedit::Kind ();
		const json &P = shapeedit::Params ();
		bool pts = kind == "loft" && P.contains ("sections") && s.sec < (int)P["sections"].size () && P["sections"][s.sec].contains ("points");
		const Ortho &o = T().o[p];
		int ia, ib;
		Axes (p, ia, ib);
		auto screenDir = [&](const Vec3 &axis, ImVec2 &dir, float &ppm) {
			Vec3 w = p == SECTION ? axis : pl.ApplyDir (axis);
			double da = w[ia], db = w[ib], l = std::hypot (da, db);
			if (l < 0.05) return false;   // (along the view: not draggable here)
			dir = ImVec2 ((float)(-da / l), (float)(-db / l)), ppm = (float)(o.ppm * l);
			return true;
		};
		for (int h = 0; h < H_COUNT; h++) {
			if (!PaneShows (p, kind, h) || !shapeedit::Shown (h)) continue;
			if (pts && h != H_ALONG && h != H_RAISE) continue;   // ([v2] a points section: its points are Task 4.2's)
			if (kind == "loft" && shapeedit::Fitted (P, s.sec) && h != H_ALONG && h != H_RAISE) continue;
			Vec3 pos, A, B;
			if (!shapeedit::HandleAt (kind, P, s.sec, h, pos, A, B)) continue;
			Grip g;
			g.pane = p, g.h = h, g.at = Scr (p, InPane (p, pl, pos));
			if (!screenDir (A, g.dirA, g.ppmA)) continue;
			g.ppmB = 0, g.dirB = ImVec2 (0, 0);
			if (B[0] != 0 || B[1] != 0 || B[2] != 0) { if (!screenDir (B, g.dirB, g.ppmB)) g.ppmB = 0; }
			Grips ().push_back (g);
			bool hot = s.handle == h && s.pane == p;
			float dx = g.at.x - mp.x, dy = g.at.y - mp.y;
			bool near = overPane && s.handle < 0 && dx * dx + dy * dy < ui::Px (12) * ui::Px (12);
			dl->AddCircleFilled (g.at, ui::Px (hot || near ? 7 : 5.5f), ui::Col32 (ui::ACCENT), 16);
			dl->AddCircle (g.at, ui::Px (hot || near ? 9 : 7.5f), ui::Col32 (ui::WINDOW, 0.9f), 16, 1.5f);
			uianchor::Set ((std::string ("shape.handle.") + NAMES[p] + "." + HANDLE_NAMES[h]).c_str (), g.at.x, g.at.y);
			if (kind == "panel") uianchor::Set ((std::string ("shape.handle.face.") + HANDLE_NAMES[h]).c_str (), g.at.x, g.at.y); // ([fix1] tests: wherever it is face-on)
			if (near) {
				static const char *what[H_COUNT] = { "width", "height above", "height below", "round to square", "station along the spine", "raise", "span and sweep (Shift: one)", "tip chord", "root chord" };
				Label (dl, ImVec2 (g.at.x + ui::Px (14), g.at.y - ui::Px (8)), ui::Col32 (ui::TEXT), what[h]);
			}
		}
	}

	// ---- the part in a pane ------------------------------------------------------------------------

	void DrawLoft (ImDrawList *dl, Pane p, const vdef::Placement &pl)
	{
		const json &P = shapeedit::Params ();
		const Loft &L = LoftLines (P);
		int sel = shapeedit::S().sec;
		if (L.sec.empty ()) return;
		ImU32 acc = ui::Col32 (ui::ACCENT);
		if (p == SECTION) {
			// the section's neighbours dashed, the other parts cut at its station, the section filled, the mirror line
			sel = std::clamp (sel, 0, (int)L.sec.size () - 1);
			const Sample &cs = L.sec[sel];
			auto dashed = [&](const Sample &s) {
				std::vector<ImVec2> q;
				for (const P2 &a : s.outline) q.push_back (Scr (p, a));
				for (size_t i = 0; i < q.size (); i += 2) dl->AddLine (q[i], q[(i + 1) % q.size ()], ui::Col32 (ui::TEXT_DIM, 0.55f), 1.0f);
			};
			if (sel > 0) dashed (L.sec[sel - 1]);
			if (sel + 1 < (int)L.sec.size ()) dashed (L.sec[sel + 1]);
			const vdef::Part *sp = Shaped ();
			if (sp) for (const auto &poly : CutAt (H().doc.def, sp->id, pl, cs.z).polys) Poly (dl, p, poly, ui::Col32 (ui::CAUTION, 0.7f), 1.5f, true);
			Filled (dl, p, Hull2 (cs.outline), ui::Col32 (ui::ACCENT, 0.08f));
			Poly (dl, p, cs.outline, acc, 2.0f, true);
			double y0 = 1e30, y1 = -1e30, x1 = -1e30;
			for (const P2 &a : cs.outline) y0 = std::min (y0, a[1]), y1 = std::max (y1, a[1]), x1 = std::max (x1, a[0]);
			Dashed (dl, Scr (p, P2{ 0, y0 - 0.3 }), Scr (p, P2{ 0, y1 + 0.3 }), ui::Col32 (ui::TEXT_FAINT, 0.7f), 1.0f, ui::Px (5));
			if (PointsLoft () && !shapeedit::FittedSection (P, sel)) PointGrips (dl, pl); // [shapeops19] (the points to drag)
			else for (const P2 &a : cs.pts) {
				ImVec2 q = Scr (p, a);
				dl->AddCircleFilled (q, ui::Px (3), ui::Col32 (ui::WINDOW), 12);
				dl->AddCircle (q, ui::Px (3), ui::Col32 (ui::ACCENT, 0.6f), 12, 1.2f);
			}
			// the ruler: width and height
			ImU32 rc = ui::Col32 (ui::TEXT_DIM, 0.9f);
			ImVec2 ra = Scr (p, P2{ x1, y0 - 0.15 }), rb = Scr (p, P2{ -x1, y0 - 0.15 });
			ra.y += ui::Px (10), rb.y += ui::Px (10);
			dl->AddLine (ra, rb, rc, 1.0f);
			ImVec2 re = Scr (p, P2{ -x1, y1 }), rf = Scr (p, P2{ -x1, y0 });
			re.x += ui::Px (14), rf.x += ui::Px (14);
			dl->AddLine (re, rf, rc, 1.0f);
			ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL - 1);
			std::string w = Fmt ("%.2f m", 2 * x1), hgt = Fmt ("%.2f m", y1 - y0);
			dl->AddText (ImVec2 ((ra.x + rb.x) * 0.5f - ImGui::CalcTextSize (w.c_str ()).x * 0.5f, ra.y + ui::Px (3)), ui::Col32 (ui::TEXT), w.c_str ());
			dl->AddText (ImVec2 (re.x + ui::Px (5), (re.y + rf.y) * 0.5f - ui::Px (7)), ui::Col32 (ui::TEXT), hgt.c_str ());
			ui::PopFont ();
			return;
		}
		// the long views and Front: the samples placed in the design frame
		auto inP = [&](const Sample &s, const std::vector<P2> &v) {
			std::vector<P2> q;
			q.reserve (v.size ());
			for (const P2 &a : v) q.push_back (InPane (p, pl, Vec3{ a[0], a[1], s.z }));
			return q;
		};
		// is the spine across the pane (Side, Top) or along the view (Front)?
		int ia, ib;
		Axes (p, ia, ib);
		Vec3 spine = pl.ApplyDir (Vec3{ 0, 0, 1 });
		bool longView = std::hypot (spine[ia], spine[ib]) > 0.5;
		if (longView && L.ok) {
			// filled between each two samples; the silhouette (the extremes up and down the pane)
			std::vector<P2> top, bot;
			std::vector<P2> prev;
			for (size_t i = 0; i < L.along.size (); i++) {
				std::vector<P2> q = inP (L.along[i], L.along[i].outline);
				if (i) {
					std::vector<P2> both = prev;
					both.insert (both.end (), q.begin (), q.end ());
					Filled (dl, p, Hull2 (both), ui::Col32 (ui::ACCENT, 0.07f));
				}
				// (along the pane's up: the extremes at the samples' mean across)
				P2 hi{ 0, -1e30 }, lo{ 0, 1e30 };
				double am = 0;
				for (const P2 &a : q) { am += a[0]; if (a[1] > hi[1]) hi = a; if (a[1] < lo[1]) lo = a; }
				am /= std::max<size_t> (1, q.size ());
				top.push_back (P2{ am, hi[1] }), bot.push_back (P2{ am, lo[1] });
				prev = std::move (q);
			}
			// the points' tracks along the spine
			size_t np = L.along.front ().pts.size ();
			for (size_t k = 0; k < np; k++) {
				std::vector<P2> tr;
				for (const Sample &s : L.along) if (k < s.pts.size ()) tr.push_back (InPane (p, pl, Vec3{ s.pts[k][0], s.pts[k][1], s.z }));
				Poly (dl, p, tr, ui::Col32 (ui::ACCENT, 0.18f), 1.0f, false);
			}
			std::vector<P2> sil = top;
			sil.insert (sil.end (), bot.rbegin (), bot.rend ());
			Poly (dl, p, sil, ui::Col32 (ui::ACCENT, 0.95f), 2.0f, true);
		}
		// the stations: each section's outline (Side, Top: a line across the spine; Front: the outline)
		ImVec2 p0, p1;
		Area (p, p0, p1);
		for (size_t k = 0; k < L.sec.size (); k++) {
			bool on = (int)k == sel;
			Poly (dl, p, inP (L.sec[k], L.sec[k].outline), ui::Col32 (ui::ACCENT, on ? 0.95f : longView ? 0.45f : 0.3f), on ? 2.0f : 1.1f, true);
			if (!longView) continue;
			// its marker on the ruler along the pane's foot (numbered; click to pick it)
			ImVec2 c = Scr (p, InPane (p, pl, Vec3{ 0, 0, L.sec[k].z }));
			ImVec2 r (c.x, p1.y - ui::Px (12));
			if (r.x < p0.x || r.x > p1.x) continue;
			ImU32 mc = ui::Col32 (on ? ui::ACCENT : ui::TEXT_DIM, on ? 1.0f : 0.6f);
			dl->AddTriangleFilled (ImVec2 (r.x - ui::Px (6), r.y + ui::Px (6)), ImVec2 (r.x + ui::Px (6), r.y + ui::Px (6)), ImVec2 (r.x, r.y - ui::Px (4)), mc);
			std::string n = std::to_string (k + 1);
			ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL - 2);
			dl->AddText (ImVec2 (r.x - ImGui::CalcTextSize (n.c_str ()).x * 0.5f, r.y - ui::Px (20)), mc, n.c_str ());
			ui::PopFont ();
			uianchor::Set ((std::string ("shape.") + NAMES[p] + ".station." + n).c_str (), r.x, r.y);
			if (PointsLoft ()) PGrips ().push_back (PGrip{ p, G_STATION, (int)k, 0, false, true, r, pl.Apply (Vec3{ 0, 0, L.sec[k].z }) }); // [shapeops19] (drag it along the spine)
		}
		if (longView && PointsLoft ()) {
			// [shapeops19] soft select's reach while a section is dragged; the silhouettes' grips
			State &t = T();
			double R = shapeedit::SoftRadius ();
			if ((t.drag == D_POINT || t.drag == D_SIL) && R > 0 && t.dragSec < (int)L.sec.size ()) {
				double z = L.sec[t.dragSec].z;
				ImVec2 a = Scr (p, InPane (p, pl, Vec3{ 0, 0, z - R })), b = Scr (p, InPane (p, pl, Vec3{ 0, 0, z + R }));
				dl->AddRectFilled (ImVec2 (std::min (a.x, b.x), p0.y), ImVec2 (std::max (a.x, b.x), p1.y), ui::Col32 (ui::ACCENT, 0.05f));
			}
			SilGrips (dl, p, pl);
		}
		if (longView) dl->AddLine (ImVec2 (p0.x + ui::Px (8), p1.y - ui::Px (6)), ImVec2 (p1.x - ui::Px (8), p1.y - ui::Px (6)), ui::Col32 (ui::LINE), 1.0f);
	}

	// ---- the mouse ---------------------------------------------------------------------------------

	// ---- [shapeops19] a points loft's drags ------------------------------------------------------

	double Snap (double v)
	{
		return shapeedit::S().grid && !ImGui::GetIO ().KeyShift ? std::round (v / shapeedit::GRID) * shapeedit::GRID : v;
	}
	bool Mirrored (const json &P) { return !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ()); }
	void Begin (int kind, Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		State &t = T();
		t.drag = kind, t.dragPane = p, t.mouse0 = mp, t.said.clear (), t.armed = true; // ([4.3] armed: a click moves nothing)
		s.start = shapeedit::Params ();
		s.live = s.start, s.liveValid = true, s.dragging = true;
	}
	bool Moved ()
	{
		State &t = T();
		if (!t.armed) return true;
		ImVec2 mp = ImGui::GetIO ().MousePos;
		if (std::hypot (mp.x - t.mouse0.x, mp.y - t.mouse0.y) < ui::Px (4)) return false;
		t.armed = false;
		return true;
	}
	void Delta (Pane p, double &da, double &db)
	{
		double a0, b0, a1, b1;
		T().o[p].ToWorld (T().mouse0, a0, b0);
		T().o[p].ToWorld (ImGui::GetIO ().MousePos, a1, b1);
		da = a1 - a0, db = b1 - b0;
	}
	void Click (Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		if (s.placing) { // [accfixB] "Place a node" in a flat pane too (not only the 3D preview)
			double a, b;
			T().o[p].ToWorld (mp, a, b);
			shapeedit::PaneClick ((int)p, a, b);
			return;
		}
		// a handle
		const Grip *best = nullptr;
		float bd = ui::Px (12) * ui::Px (12);
		for (const Grip &g : Grips ()) {
			if (g.pane != p) continue;
			float dx = g.at.x - mp.x, dy = g.at.y - mp.y;
			if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, best = &g;
		}
		if (best) {
			if (H().doc.readOnly) { H().status = "An example ship: duplicate it to change it", H().statusError = true, H().statusT = 0; return; }
			s.handle = best->h, s.pane = p, s.mouse0 = mp;
			s.start = shapeedit::Params ();
			s.live = s.start, s.liveValid = true;
			s.dirA = best->dirA, s.ppmA = best->ppmA, s.dirB = best->dirB, s.ppmB = best->ppmB;
			return;
		}
		if (PointsLoft () && PointClick (p, mp)) return; // [shapeops19]
		if (shapeedit::Kind () != "loft" && KindClick (p, mp)) return; // [4.3]
		// a section picked: its station's line or marker (Side, Top), its outline (Front)
		if (p == SECTION || shapeedit::Kind () != "loft") return;
		const vdef::Part *sp = Shaped ();
		if (!sp) return;
		vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
		const Loft &L = LoftLines (shapeedit::Params ());
		ImVec2 p0, p1;
		Area (p, p0, p1);
		int pick = -1;
		float pd = ui::Px (7);
		for (size_t k = 0; k < L.sec.size (); k++) {
			std::vector<ImVec2> q;
			for (const P2 &a : L.sec[k].outline) q.push_back (Scr (p, InPane (p, pl, Vec3{ a[0], a[1], L.sec[k].z })));
			for (size_t i = 0; i < q.size (); i++) { float d = SegDist (mp, q[i], q[(i + 1) % q.size ()]); if (d < pd) pd = d, pick = (int)k; }
			ImVec2 c = Scr (p, InPane (p, pl, Vec3{ 0, 0, L.sec[k].z }));
			if (std::fabs (mp.x - c.x) < ui::Px (8) && mp.y > p1.y - ui::Px (26) && p != FRONT) pick = (int)k, pd = 0;
		}
		if (pick >= 0) s.sec = pick;
	}

	// a handle being dragged: the live parameters follow (every pane draws them); applied on release
	void Drag ()
	{
		shapeedit::State &s = shapeedit::S();
		if (s.handle < 0 || s.pane < 0) return;
		ImGuiIO &io = ImGui::GetIO ();
		if (io.MouseDown[0]) {
			ImVec2 mp = io.MousePos;
			if (std::hypot (mp.x - s.mouse0.x, mp.y - s.mouse0.y) < ui::Px (4) && s.live == s.start) return; // ([4.3] a click moves nothing)
			float px = (mp.x - s.mouse0.x) * s.dirA.x + (mp.y - s.mouse0.y) * s.dirA.y;
			float py = (mp.x - s.mouse0.x) * s.dirB.x + (mp.y - s.mouse0.y) * s.dirB.y;
			double da = px / std::max (1e-3f, s.ppmA), db = s.ppmB > 0 ? py / std::max (1e-3f, s.ppmB) : 0;
			if (io.KeyShift) (std::fabs (da) > std::fabs (db) ? db : da) = 0;   // (Shift: one axis only)
			shapeedit::DragTo (s.handle, s.sec, s.start, da, db, s.live);
			s.liveValid = true;
		} else {
			json params = s.live;
			s.handle = -1, s.pane = -1;
			if (params != s.start) shapeedit::Apply (params); // ([4.3] a click: nothing to apply)
		}
	}

	void Readout (ImDrawList *dl, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		if (s.handle < 0 || s.pane < 0) return;
		char t[128];
		const json &L = s.live;
		std::string kind = shapeedit::Kind ();
		t[0] = 0;
		if (kind == "loft" && L.contains ("sections") && s.sec < (int)L["sections"].size ()) {
			const json &q = L["sections"][s.sec];
			snprintf (t, sizeof (t), "%.2f x %.2f m, at %.2f m, n %.1f", Num (q, "width"), Num (q, "upper") + Num (q, "lower"), Num (q, "at"), Num (q, "exponent", 2));
		} else if (kind == "panel" && L.contains ("panels") && !L["panels"].empty ()) {
			int k = std::clamp (s.sec, 0, (int)L["panels"].size () - 1);
			snprintf (t, sizeof (t), "span %.2f m, sweep %.1f deg, tip %.2f m, root %.2f m", Num (L["panels"][k], "span"), Num (L["panels"][k], "sweep"), Num (L["panels"][k], "tipChord"), Num (L, "rootChord"));
		}
		if (t[0]) Label (dl, ImVec2 (mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::ACCENT), t);
	}
	// [shapeops19] the tool row over the panes: Select | Box | Add point | Smooth/sharp, soft select (its reach), mirror
	// within the section, the grid (room left for Task 4.4's reference images)
	bool Chip (const char *label, bool on, const char *anchor, const char *tip)
	{
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (14));
		ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2 (ui::Px (10), ui::Px (5)));
		ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::Col (ui::ACCENT, 0.20f) : ui::Col (ui::RAISED));
		ImGui::PushStyleColor (ImGuiCol_ButtonHovered, on ? ui::Col (ui::ACCENT, 0.28f) : ui::Col (ui::RAISED_HOVER));
		ImGui::PushStyleColor (ImGuiCol_ButtonActive, ui::Col (ui::ACCENT, 0.34f));
		ImGui::PushStyleColor (ImGuiCol_Text, on ? ui::Col (ui::ACCENT) : ui::Col (ui::TEXT_DIM));
		bool r = ImGui::Button (label);
		ImGui::PopStyleColor (4);
		ImGui::PopStyleVar (2);
		uianchor::SetItem (anchor);
		if (tip && ImGui::IsItemHovered ()) ImGui::SetTooltip ("%s", tip);
		return r;
	}
	void ToolRow ()
	{
		shapeedit::State &s = shapeedit::S();
		const ImVec4 &r = T().tools;
		ImGui::SetNextWindowPos (ImVec2 (r.x, r.y));
		ImGui::SetNextWindowSize (ImVec2 (r.z - r.x, r.w - r.y));
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (8));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2 (ui::Px (8), 0));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowMinSize, ImVec2 (1, 1));
		bool open = ImGui::Begin ("##shtools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollbar);
		ImGui::PopStyleVar (3);
		ImGui::PopStyleColor (2);
		if (open) {
			const bool pts = PointsLoft ();
			ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL + 0.5f);
			float h = r.w - r.y, fh = ImGui::GetFrameHeight ();
			ImGui::SetCursorPos (ImVec2 (ui::Px (8), (h - fh) * 0.5f));
			ImGui::BeginDisabled (!pts);
			static const char *tools[shapeedit::T_COUNT] = { ICON_LC_MOUSE_POINTER_2 " Select", ICON_LC_BOX_SELECT " Box", ICON_LC_PLUS " Add point", ICON_LC_SPLINE " Smooth / sharp (S)" };
			static const char *ids[shapeedit::T_COUNT] = { "shape.tool.select", "shape.tool.box", "shape.tool.add", "shape.tool.sharp" };
			ImGui::BeginChild ("##shtoolseg", ImVec2 (ui::Px (440), fh), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
			ui::Segmented ("##shtool", tools, shapeedit::T_COUNT, &s.tool);
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			ImGui::EndChild ();
			for (int i = 0; i < shapeedit::T_COUNT; i++) uianchor::Set (ids[i], a.x + (b.x - a.x) * (i + 0.5f) / shapeedit::T_COUNT, (a.y + b.y) * 0.5f);
			ImGui::SameLine (0, ui::Px (16));
			float cy = (h - (ImGui::GetFontSize () + ui::Px (10))) * 0.5f;
			ImGui::SetCursorPosY (cy);
			std::string soft = Fmt (ICON_LC_MAGNET " Soft select  %.1f m", s.softRadius);
			if (Chip (soft.c_str (), s.softOn, "shape.tool.soft", "A drag also moves the same point of the sections around, less with distance along the spine. Alt+wheel over a pane: its reach")) s.softOn = !s.softOn;
			ImGui::SameLine (0, ui::Px (6));
			ImGui::SetCursorPosY (cy);
			bool mirror = pts && Mirrored (shapeedit::Params ());
			if (Chip (ICON_LC_FLIP_HORIZONTAL_2 " Mirror within section", mirror, "shape.tool.mirror", "The left half the mirror image of the right (off: odd shapes, an offset canopy)")) {
				json P = shapeedit::Params ();
				if (shapeedit::SetMirror (P, !mirror)) { shapeedit::Apply (P); s.selPoints = json::array (); }
				else H().status = "Mirror stays off: the outline is not the same both sides", H().statusError = true, H().statusT = 0;
			}
			ImGui::SameLine (0, ui::Px (6));
			ImGui::SetCursorPosY (cy);
			if (Chip (ICON_LC_GRID_3X3 " Grid 0.1 m", s.grid, "shape.tool.grid", "Points, silhouettes and stations snap to 0.1 m (Shift: free)")) s.grid = !s.grid;
			ImGui::EndDisabled ();
			// [refimg19] the reference images (a section in the numbers column): any kind
			ImGui::SameLine (0, ui::Px (6));
			ImGui::SetCursorPosY (cy);
			if (Chip (ICON_LC_IMAGE " Reference image...", s.refOpen, "shape.tool.ref", "An image under a view to trace from: load it, scale it by two points, set how faint")) s.refOpen = !s.refOpen;
			ui::PopFont ();
		}
		ImGui::End ();
	}

} // namespace in

using namespace in;

// =======================================================================

double ContextExtent (Pane p)
{
	const vdef::VesselDef &d = H().doc.def;
	const vdef::Part *sp = Shaped ();
	if (!sp || p < 0 || p >= COUNT) return 0;
	double b[4] = { 1e30, 1e30, -1e30, -1e30 };
	if (p == SECTION) {
		const json &P = shapeedit::Params ();
		const Loft &L = LoftLines (P);
		if (shapeedit::Kind () != "loft" || L.sec.empty ()) return 0;
		int sel = std::clamp (shapeedit::S().sec, 0, (int)L.sec.size () - 1);
		for (const auto &poly : CutAt (d, sp->id, vdef::PlacementOf (d, *sp), L.sec[sel].z).polys) for (const P2 &q : poly) Grow (b, q);
	} else {
		const Context &c = ShipLines (d);
		for (size_t k = 0; k < c.hulls[p].size (); k++) if (c.owner[k] != sp->id) for (const P2 &q : c.hulls[p][k]) Grow (b, q);
	}
	return b[0] <= b[2] ? (b[2] - b[0]) + (b[3] - b[1]) : 0;
}

bool SectionShared () { return T().sectionShared; }

const Ortho &Of (Pane p) { static Ortho none; return p >= 0 && p < COUNT ? T().o[p] : none; }
ImVec4 NumbersRect () { return T().numbers; }
ImVec4 PreviewRect () { return T().preview; }
ImVec4 ShapeGuideRect () { return T().guide; } // [r19]
int Drawn () { return T().drawnFrame >= ImGui::GetFrameCount () - 1 ? T().drawn : 0; }

void Layout (const ImVec2 &ds, float top, float m, float guide)
{
	State &t = T();
	float gap = ui::Px (8), nw = ui::Px (340);
	float x0 = m, y0 = top + m, y1 = ds.y - m;
	float y0n = y0;                                              // (the numbers column: from the top)
	float tr = ui::Px (40);                                      // [shapeops19] the tool row over the panes
	t.tools = ImVec4 (x0, y0, ds.x - m - nw - gap, y0 + tr);
	y0 += tr + gap;
	float xr0 = ds.x - m - nw;                                   // the numbers column
	float mw = std::min (ui::Px (500), (xr0 - gap - x0) * 0.36f);
	float xm1 = xr0 - gap, xm0 = xm1 - mw, xl1 = xm0 - gap;      // the middle column; the left one
	float hs = (y1 - y0 - gap) * 0.5f, hc = (y1 - y0 - gap) * 0.56f;
	ImVec4 r[COUNT];
	r[SIDE] = ImVec4 (x0, y0, xl1, y0 + hs);
	r[TOP] = ImVec4 (x0, y0 + hs + gap, xl1, y1);
	r[SECTION] = ImVec4 (xm0, y0, xm1, y0 + hc);
	r[FRONT] = ImVec4 (xm0, y0 + hc + gap, xm1, y1);
	for (int i = 0; i < COUNT; i++) {
		// (a pane moved or resized: what it shows moves with its middle)
		const ImVec4 &o = t.rect[i];
		if (o.z > o.x) {
			float dx = (r[i].x + r[i].z - o.x - o.z) * 0.5f, dy = (r[i].y + r[i].w - o.y - o.w) * 0.5f;
			t.o[i].origin.x += dx, t.o[i].origin.y += dy;
		}
		t.rect[i] = r[i];
	}
	float ph = std::min (ui::Px (250), (y1 - y0) * 0.3f);
	t.preview = ImVec4 (xr0, y1 - ph, ds.x - m, y1);
	t.numbers = ImVec4 (xr0, y0n, ds.x - m, y1 - ph - gap);
	t.guide = ImVec4 (); // [r19] the guide's line: the numbers column's foot, made way for
	if (guide > 0) {
		t.guide = ImVec4 (xr0, y1 - ph - gap - guide, ds.x - m, y1 - ph - gap);
		t.numbers.w -= guide + gap;
	}
}

Pane At (const ImVec2 &mp)
{
	for (int i = 0; i < COUNT; i++) {
		ImVec2 p0, p1;
		Area ((Pane)i, p0, p1);
		if (mp.x >= p0.x && mp.x <= p1.x && mp.y >= p0.y && mp.y <= p1.y) return (Pane)i;
	}
	return NONE;
}

void Draw ()
{
	State &t = T();
	shapeedit::State &s = shapeedit::S();
	const vdef::Part *sp = Shaped ();
	if (!sp || t.rect[SIDE].z <= t.rect[SIDE].x) return;   // (not laid out yet)
	const vdef::VesselDef &d = H().doc.def;
	vdef::Placement pl = vdef::PlacementOf (d, *sp);
	ImGuiIO &io = ImGui::GetIO ();
	ImGuiContext &g = *GImGui;
	ImVec2 mp = io.MousePos, ds = io.DisplaySize;
	if (!t.fitted) { FitPanes (NONE, false); t.fitted = true; }
	if (t.previewFrames > 0) { t.previewFrames--; H().FramePreview (); }
	Drag ();
	PDrag (); // [shapeops19]
	KDrag (); // [4.3]

	// the backdrop: all but the preview corner (the live ship shows through it)
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	{
		const ImVec4 &h = t.preview;
		float top = t.tools.y - ui::Px (14);
		ImU32 bc = ui::Col32 (ui::BACKDROP, 1.0f);
		dl->AddRectFilled (ImVec2 (0, top), ImVec2 (ds.x, h.y), bc);
		dl->AddRectFilled (ImVec2 (0, h.y), ImVec2 (h.x, ds.y), bc);
		dl->AddRectFilled (ImVec2 (h.z, h.y), ImVec2 (ds.x, ds.y), bc);
		dl->AddRectFilled (ImVec2 (h.x, h.w), ImVec2 (h.z, ds.y), bc);
	}
	// the panes
	Grips ().clear ();
	PGrips ().clear (); // [shapeops19]
	std::string kind = shapeedit::Kind ();
	const json &P = shapeedit::Params ();
	bool free = g.HoveredWindow == nullptr && (!g.ActiveId || s.handle >= 0 || t.drag != D_NONE);
	const Context &ctx = ShipLines (d);
	ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
	for (int i = 0; i < COUNT; i++) {
		Pane p = (Pane)i;
		std::string title = TITLES[p], right;
		if (p == SECTION) {
			int n = kind == "loft" && P.contains ("sections") ? (int)P["sections"].size () : 0;
			if (n) title = "SECTION " + std::to_string (std::min (s.sec, n - 1) + 1) + " of " + std::to_string (n) + "   \xc2\xb7   station " + Fmt ("%.2f m", Num (P["sections"][std::min (s.sec, n - 1)], "at"));
			if (!n && !KindTitle ().empty ()) title = KindTitle (); // [4.3]
			right = t.sectionShared ? ICON_LC_LINK "  shared scale" : ICON_LC_UNLINK "  own zoom  " + Fmt ("%.0f px/m", t.o[p].ppm);
		} else right = Fmt ("%.0f px/m", t.o[p].ppm) + "   " ICON_LC_LINK "  wheel zoom   " ICON_LC_FOCUS "  F fit";
		Frame (dl, p, title, right);
		ImVec2 p0, p1;
		Area (p, p0, p1);
		dl->PushClipRect (p0, p1, true);
		if (p != SECTION) DrawRef (dl, p); // [refimg19] (under the grid)
		Grid (dl, p);
		if (p != SECTION)   // the rest of the ship, faint
			for (size_t k = 0; k < ctx.hulls[p].size (); k++) {
				if (ctx.owner[k] == sp->id) continue;
				Filled (dl, p, ctx.hulls[p][k], ui::Col32 (ui::TEXT, 0.035f));
				Poly (dl, p, ctx.hulls[p][k], ui::Col32 (ui::TEXT_DIM, 0.28f), 1.0f, true);
			}
		if (kind == "loft") DrawLoft (dl, p, pl);
		else DrawKind (dl, p, pl, *sp); // [4.3] (ShapePanesKinds.cpp)
		DrawHandles (dl, p, pl, mp, free && At (mp) == p);
		dl->PopClipRect ();
		Border (dl, p);
	}
	{ // the Section header's link (own zoom / shared scale)
		ImVec4 lr = LinkRect ();
		uianchor::Set ("shape.pane.section.shared", (lr.x + lr.z) * 0.5f, (lr.y + lr.w) * 0.5f);
		if (free && In (lr, mp) && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) SetSectionShared (!t.sectionShared);
	}
	Readout (dl, mp);
	PReadout (dl, mp); // [shapeops19]
	ui::PopFont ();
	ToolRow (); // [shapeops19]
	{ // the preview corner's frame and title
		ImDrawList *fg = ImGui::GetForegroundDrawList ();
		const ImVec4 &h = t.preview;
		fg->AddRect (ImVec2 (h.x, h.y), ImVec2 (h.z, h.w), ui::Col32 (ui::LINE, 0.95f), ui::Px (8), 0, 1.5f);
		fg->AddRectFilled (ImVec2 (h.x, h.y), ImVec2 (h.z, h.y + ui::Px (26)), ui::Col32 (ui::WINDOW, 0.85f), ui::Px (8), ImDrawFlags_RoundCornersTop);
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_SMALL);
		fg->AddText (ImVec2 (h.x + ui::Px (12), h.y + ui::Px (6)), ui::Col32 (ui::TEXT_DIM), s.placing ? "3D  \xc2\xb7  click on the shape to place a node" : "3D  \xc2\xb7  rebuilt on release");
		ui::PopFont ();
	}
	t.drawn = COUNT, t.drawnFrame = ImGui::GetFrameCount ();

	// the mouse: pan, zoom, a handle grabbed or a section picked; in the preview, a node placed
	if (t.panning != NONE) {
		if (io.MouseDown[2]) {
			t.o[t.panning].origin.x += io.MouseDelta.x, t.o[t.panning].origin.y += io.MouseDelta.y;
			if (t.panning == SIDE || t.panning == TOP) t.o[t.panning == SIDE ? TOP : SIDE].origin.x += io.MouseDelta.x;   // (the stations kept in line)
		} else t.panning = NONE;
	}
	if (!free || s.handle >= 0 || t.drag != D_NONE) return;
	Pane over = At (mp);
	if (over != NONE) {
		if (ImGui::IsMouseClicked (ImGuiMouseButton_Middle)) t.panning = over;
		if (io.MouseWheel != 0 && io.KeyAlt) { // [shapeops19] Alt+wheel: soft select's reach
			s.softRadius = (float)std::clamp (s.softRadius * std::pow (1.15, io.MouseWheel), 0.1, 100.0), s.softOn = true;
			H().status = Fmt ("Soft select: %.1f m along the spine", s.softRadius), H().statusError = false, H().statusT = 0;
		} else if (io.MouseWheel != 0) Zoom (over, mp, std::pow (1.2, io.MouseWheel));
		if (ImGui::IsMouseClicked (ImGuiMouseButton_Left) && !RefClick (over, mp)) Click (over, mp); // ([refimg19] the scale's points first)
	} else if (In (t.preview, mp) && s.placing && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) shapeedit::ViewClick (mp);
}

bool Keys ()
{
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput || io.KeyCtrl || !ImGui::IsKeyPressed (ImGuiKey_F, false)) return false;
	if (Dragging ()) return true; // [shapeops19] (not while a handle or a point is held: its drag keeps its scale)
	FitPanes (At (io.MousePos), io.KeyShift);
	return true;
}

bool Dragging () { return shapeedit::S().handle >= 0 || shapeedit::S().dragging || T().drag != D_NONE; }

void RefPlace (int view, int w, int h, vdef::json &entry)
{
	// (the image's width the part's length (or width) in that view, its top left at the part's)
	double b[4];
	if (view < 0 || view > 2 || w <= 0 || !BoxOf ((Pane)view, false, b)) b[0] = -5, b[2] = 5, b[1] = -2, b[3] = 2;
	entry["a"] = vdef::json::array ({ 0.0, 0.0 });
	entry["b"] = vdef::json::array ({ (double)w, 0.0 });
	entry["metres"] = std::max (0.1, b[2] - b[0]);
	entry["at"] = vdef::json::array ({ b[2], b[3] });
	(void)h;
}

bool NeighbourOutline (std::vector<std::array<double, 2>> &outline, std::string &who)
{
	outline.clear (), who.clear ();
	const vdef::Part *sp = Shaped ();
	const json &P = shapeedit::Params ();
	int sec = shapeedit::S().sec;
	if (!sp || shapeedit::Kind () != "loft" || !P.contains ("sections") || sec < 0 || sec >= (int)P["sections"].size ()) return false;
	const vdef::VesselDef &d = H().doc.def;
	const Cut &c = CutAt (d, sp->id, vdef::PlacementOf (d, *sp), Num (P["sections"][sec], "at"));
	double best = 0;
	for (size_t k = 0; k < c.polys.size (); k++) {
		double a = 0;
		const auto &q = c.polys[k];
		for (size_t i = 0; i < q.size (); i++) a += q[i][0] * q[(i + 1) % q.size ()][1] - q[(i + 1) % q.size ()][0] * q[i][1];
		if (std::fabs (a) > best) best = std::fabs (a), outline = q, who = c.who[k];
	}
	return !outline.empty ();
}

void Entered ()
{
	State &t = T();
	t.fitted = false, t.panning = NONE, t.previewFrames = 3;
	t.sectionShared = false; // [fix1] (the controller's ruling: Section starts each Shape session with its own zoom)
	H().KeepCamera ();
}

void Left ()
{
	ReleaseRefs (); // [refimg19]
	State &t = T();
	t.drawn = 0, t.panning = NONE, t.previewFrames = 0;
	H().RestoreCamera ();
}

void FramePreviewSoon () { T().previewFrames = 3; }

} // namespace panes
} // namespace creator
