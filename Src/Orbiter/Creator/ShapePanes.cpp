// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panes19] Shape mode's four flat panes (ShapePanes.h): the layout, the projections (zoom, pan, fit, the
// shared scale), the drawing (grid, the ship faint behind, the part's lines, the handles) and the mouse.

#include "ShapePanes.h"
#include "ShapeEdit.h"
#include "Hangar.h"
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

namespace creator {
namespace panes {

const char *const NAMES[COUNT] = { "side", "top", "front", "section" };

namespace {
	using json = vdef::json;
	using Vec3 = vdef::Vec3;
	using P2 = std::array<double, 2>;
	constexpr double PI = 3.14159265358979323846;
	const char *const TITLES[COUNT] = { "SIDE", "TOP", "FRONT", "SECTION" };

	struct State {
		ImVec4 rect[COUNT]{};          // the panes' frames (x0, y0, x1, y1), headers included
		ImVec4 numbers{}, preview{};
		Ortho o[COUNT];
		bool sectionShared = false;    // Section joined to the shared scale
		bool fitted = false;           // fitted since Shape mode was entered
		int drawn = 0, drawnFrame = -10;
		Pane panning = NONE;
		int previewFrames = 0;         // frames left of framing the ship in the preview corner
		ImVec4 tools{};                // [shapeops19] the tool row over the panes
		// [shapeops19] a drag in a pane: a point (or the selected points), a silhouette, a station, a box, a corner
		int drag = 0;                  // Drag
		Pane dragPane = NONE;
		int dragSec = 0, dragIdx = 0, dragView = 0;
		bool dragMirror = false;       // (a point's mirrored copy, on the left)
		bool dragUp = true;            // (a silhouette: the top or the widest; else the bottom)
		Vec3 grip{};                   // the grip's point when the drag began (design frame; Section: the part's)
		ImVec2 mouse0{};
		std::vector<int> moved;        // the points a point drag moves
		ImVec2 box0{}, box1{};         // a box being drawn (screen)
		double scx = 0, scy = 0, shx = 1, shy = 1; // a scale: the selection's box centre and half sizes (the part's frame)
		std::string said;              // the ruler: what the drag reads
	};
	enum Drag { D_NONE, D_POINT, D_SIL, D_STATION, D_BOX, D_SCALE };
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
	double Num (const json &j, const char *k, double d = 0) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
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

	struct Sample {
		double z = 0;
		std::vector<P2> outline;   // closed, the raise added
		std::vector<P2> pts;       // the points whose tracks run along the spine
	};
	struct Loft {
		std::string key;
		bool ok = false;
		std::vector<Sample> sec;    // each section (canonical)
		std::vector<Sample> along;  // aft to forward, the ends' noses included
	};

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
			} else if (kind == "panel") {
				for (const auto &loop : shapeedit::PanelLoops (P)) for (const Vec3 &q : loop) Grow (b, InPane (p, pl, q));
			}
			for (const auto &hl : sp->hulls) for (const Vec3 &v : hl) Grow (b, InPane (p, pl, v));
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

	struct Grip {
		Pane pane;
		int h;
		ImVec2 at, dirA, dirB;
		float ppmA, ppmB;
	};
	std::vector<Grip> &Grips () { static std::vector<Grip> g; return g; }
	// [shapeops19] a points loft's grips: its points (Section), the silhouettes and stations (Side, Top), the
	// selection's corners (Section, two or more points)
	enum GripKind { G_POINT, G_SIL, G_STATION, G_CORNER };
	struct PGrip {
		Pane pane;
		int kind, sec, idx;
		bool mirror, up;
		ImVec2 at;
		Vec3 pt;     // its point (design frame; Section: the part's)
	};
	std::vector<PGrip> &PGrips () { static std::vector<PGrip> g; return g; }
	bool PointsLoft () { return shapeedit::Kind () == "loft" && shapeedit::IsPoints (shapeedit::Params ()); }
	std::vector<int> Selection ()
	{
		std::vector<int> v;
		for (const json &k : shapeedit::S().selPoints) if (k.is_number_integer ()) v.push_back (k.get<int> ());
		return v;
	}
	bool Selected (int k) { for (int j : Selection ()) if (j == k) return true; return false; }
	void Grab (ImDrawList *dl, const ImVec2 &at, bool on, bool sharp, float alpha = 1.0f)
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
	double SharpOf (const json &a)
	{
		if (!a.is_object () || !a.contains ("sharp")) return 0;
		return a["sharp"].is_boolean () ? (a["sharp"].get<bool> () ? 1 : 0) : a["sharp"].is_number () ? a["sharp"].get<double> () : 0;
	}

	// [shapeops19] Section: the selected section's points (and their mirror images) as grips; the selection's box
	void PointGrips (ImDrawList *dl, const vdef::Placement &)
	{
		shapeedit::State &s = shapeedit::S();
		const json &P = shapeedit::Params ();
		if (s.sec < 0 || s.sec >= (int)P["sections"].size () || shapeedit::FittedSection (P, s.sec)) return;
		const json &sec = P["sections"][s.sec];
		bool mirror = !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ());
		double ra = Num (sec, "raise");
		int n = (int)sec["points"].size ();
		double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
		for (int k = 0; k < n; k++) {
			const json &a = sec["points"][k];
			double x = Num (a, "x"), y = Num (a, "y") + ra;
			bool on = Selected (k), sharp = SharpOf (a) >= 0.5;
			for (int m = 0; m < (mirror && x > 1e-9 ? 2 : 1); m++) {
				PGrip g{ SECTION, G_POINT, s.sec, k, m == 1, true, Scr (SECTION, P2{ m ? -x : x, y }), Vec3{ m ? -x : x, y, Num (sec, "at") } };
				PGrips ().push_back (g);
				Grab (dl, g.at, on, sharp, m ? 0.55f : 1.0f);
				std::string id = "shape.point." + std::to_string (k + 1) + (m ? "m" : "");
				uianchor::Set (id.c_str (), g.at.x, g.at.y);
			}
			if (on) x0 = std::min (x0, x), x1 = std::max (x1, x), y0 = std::min (y0, y), y1 = std::max (y1, y);
		}
		// two points or more: their box, with corner grips to scale them
		if (Selection ().size () >= 2 && x1 > x0 - 1e-9 && y1 > y0 - 1e-9) {
			ImVec2 a = Scr (SECTION, P2{ x1, y1 }), b = Scr (SECTION, P2{ x0, y0 });
			float px = ui::Px (8);
			ImVec2 lo (std::min (a.x, b.x) - px, std::min (a.y, b.y) - px), hi (std::max (a.x, b.x) + px, std::max (a.y, b.y) + px);
			Dashed (dl, lo, ImVec2 (hi.x, lo.y), ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, ImVec2 (hi.x, lo.y), hi, ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, hi, ImVec2 (lo.x, hi.y), ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, ImVec2 (lo.x, hi.y), lo, ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			ImVec2 cs[4] = { lo, ImVec2 (hi.x, lo.y), hi, ImVec2 (lo.x, hi.y) };
			for (int i = 0; i < 4; i++) {
				dl->AddRectFilled (ImVec2 (cs[i].x - ui::Px (4), cs[i].y - ui::Px (4)), ImVec2 (cs[i].x + ui::Px (4), cs[i].y + ui::Px (4)), ui::Col32 (ui::ACCENT));
				PGrips ().push_back (PGrip{ SECTION, G_CORNER, s.sec, i, false, true, cs[i], Vec3{} });
				uianchor::Set (("shape.corner." + std::to_string (i + 1)).c_str (), cs[i].x, cs[i].y);
			}
			State &t = T();
			if (t.drag != D_SCALE) t.scx = 0.5 * (x0 + x1), t.scy = 0.5 * (y0 + y1), t.shx = std::max (0.005, 0.5 * (x1 - x0)), t.shy = std::max (0.005, 0.5 * (y1 - y0));
		}
	}

	// [shapeops19] Side and Top: each section's silhouette points (Side: its top and bottom; Top: its widest)
	void SilGrips (ImDrawList *dl, Pane p, const vdef::Placement &pl)
	{
		shapeedit::State &s = shapeedit::S();
		const json &P = shapeedit::Params ();
		bool mirror = !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ());
		for (int k = 0; k < (int)P["sections"].size (); k++) {
			if (shapeedit::FittedSection (P, k)) continue;
			const json &sec = P["sections"][k];
			double ra = Num (sec, "raise"), z = Num (sec, "at");
			const json *hi = nullptr, *lo = nullptr;
			for (const json &a : sec["points"]) {
				double v = Num (a, p == SIDE ? "y" : "x");
				if (!hi || v > Num (*hi, p == SIDE ? "y" : "x")) hi = &a;
				if (!lo || v < Num (*lo, p == SIDE ? "y" : "x")) lo = &a;
			}
			if (!hi) continue;
			for (int u = 0; u < 2; u++) {
				const json &a = u == 0 ? *hi : *lo;
				Vec3 q{ Num (a, "x"), Num (a, "y") + ra, z };
				if (p == TOP && u == 1 && mirror) q = Vec3{ -Num (*hi, "x"), Num (*hi, "y") + ra, z }; // (the mirror image of the widest)
				if (p == SIDE) q[0] = 0;
				Vec3 w = pl.Apply (q);
				PGrip g{ p, G_SIL, k, 0, false, u == 0, Scr (p, InPane (p, pl, q)), w };
				PGrips ().push_back (g);
				bool on = k == s.sec;
				Grab (dl, g.at, on && T().drag == D_SIL && T().dragSec == k && T().dragUp == (u == 0), false, on ? 1.0f : 0.6f);
				uianchor::Set (("shape.sil." + std::string (NAMES[p]) + "." + (p == SIDE ? (u == 0 ? "top" : "bottom") : (u == 0 ? "wide" : "wide2")) + "." + std::to_string (k + 1)).c_str (), g.at.x, g.at.y);
			}
		}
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
		if (kind == "panel") return p == TOP && (h == H_TIP_LE || h == H_TIP_TE || h == H_ROOT_TE);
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

	void DrawOther (ImDrawList *dl, Pane p, const vdef::Placement &pl, const vdef::Part &sp)
	{
		// the part's own hulls (made on the last release) and, a wing, its live planform
		for (const auto &hl : sp.hulls) {
			std::vector<P2> q;
			for (const Vec3 &v : hl) q.push_back (InPane (p, pl, v));
			std::vector<P2> h = Hull2 (q);
			Filled (dl, p, h, ui::Col32 (ui::ACCENT, 0.06f));
			Poly (dl, p, h, ui::Col32 (ui::ACCENT, 0.35f), 1.0f, true);
		}
		if (shapeedit::Kind () == "panel" && p != SECTION) {
			const auto loops = shapeedit::PanelLoops (shapeedit::Params ());
			for (size_t k = 0; k < loops.size (); k++) {
				std::vector<P2> q;
				for (const Vec3 &v : loops[k]) q.push_back (InPane (p, pl, v));
				bool on = (int)k == shapeedit::S().sec;
				if (p == TOP) Filled (dl, p, Hull2 (q), ui::Col32 (ui::ACCENT, on ? 0.14f : 0.06f));
				Poly (dl, p, q, ui::Col32 (ui::ACCENT, on ? 0.95f : 0.5f), on ? 2.0f : 1.2f, true);
			}
		}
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
		t.drag = kind, t.dragPane = p, t.mouse0 = mp, t.said.clear ();
		s.start = shapeedit::Params ();
		s.live = s.start, s.liveValid = true, s.dragging = true;
	}
	// a point put on the section's outline where it was clicked (Add point); false: not near it
	bool AddPointAt (const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		json P = shapeedit::Params ();
		const json &sec = P["sections"][s.sec];
		int n = (int)sec["points"].size ();
		bool mirror = Mirrored (P);
		int spans = mirror ? n - 1 : n, per = 16;
		auto o = shapegen::Outline (sec, mirror, spans * per);
		double a, b;
		T().o[SECTION].ToWorld (mp, a, b);
		if (mirror) a = std::fabs (a);
		int best = -1;
		double bd = 1e30;
		for (int i = 0; i < std::min ((int)o.size (), spans * per); i++) {
			double d = std::hypot (o[(size_t)i][0] - a, o[(size_t)i][1] - b);
			if (d < bd) bd = d, best = i;
		}
		if (best < 0 || bd * T().o[SECTION].ppm > ui::Px (10)) return false;
		int span = best / per, q = best % per;
		if (!shapeedit::InsertPoint (P, span, std::max (q, 1) / (double)per)) { H().status = "No point put there", H().statusError = true, H().statusT = 0; return true; }
		s.selPoints = json::array ({ span + 1 });
		shapeedit::Apply (P);
		return true;
	}
	// a click on a points loft's grip (or, with the tools, on the section): a drag begun, a point added or made sharp,
	// a box begun. False: not taken (the section picks as before)
	bool PointClick (Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		State &t = T();
		const PGrip *hit = nullptr;
		float bd = ui::Px (10) * ui::Px (10);
		for (const PGrip &g : PGrips ()) {
			if (g.pane != p) continue;
			float dx = g.at.x - mp.x, dy = g.at.y - mp.y;
			if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, hit = &g;
		}
		bool shift = ImGui::GetIO ().KeyShift;
		if (H().doc.readOnly && (hit || (p == SECTION && s.tool != shapeedit::T_SELECT))) { H().status = "An example ship: duplicate it to change it", H().statusError = true, H().statusT = 0; return true; }
		if (p == SECTION) {
			if (hit && hit->kind == G_CORNER) { Begin (D_SCALE, p, mp); t.dragSec = s.sec, t.dragIdx = hit->idx; return true; }
			if (hit && hit->kind == G_POINT) {
				if (s.tool == shapeedit::T_SHARP) {
					json P = shapeedit::Params ();
					if (shapeedit::ToggleSharp (P, hit->idx)) shapeedit::Apply (P);
					else H().status = "Not done: the outline would cross itself", H().statusError = true, H().statusT = 0;
					return true;
				}
				if (shift) { // (Shift: in or out of the selection)
					json sel = json::array ();
					bool was = Selected (hit->idx);
					for (int k : Selection ()) if (k != hit->idx) sel.push_back (k);
					if (!was) sel.push_back (hit->idx);
					s.selPoints = sel;
					return true;
				}
				if (!Selected (hit->idx)) s.selPoints = json::array ({ hit->idx });
				Begin (D_POINT, p, mp);
				t.dragSec = s.sec, t.dragIdx = hit->idx, t.dragMirror = hit->mirror, t.grip = hit->pt, t.moved = Selection ();
				return true;
			}
			if (s.tool == shapeedit::T_ADD) return AddPointAt (mp) || true;
			if (s.tool == shapeedit::T_BOX) { t.drag = D_BOX, t.dragPane = p, t.box0 = t.box1 = mp; s.dragging = true; return true; }
			if (!shift) s.selPoints = json::array ();
			return false;
		}
		if (!hit) return false;
		if (hit->kind == G_SIL) {
			if (s.sec != hit->sec) s.selPoints = json::array ();
			s.sec = hit->sec;
			Begin (D_SIL, p, mp);
			t.dragSec = hit->sec, t.dragUp = hit->up, t.grip = hit->pt, t.dragView = p == SIDE ? shapeedit::SIL_SIDE : shapeedit::SIL_TOP;
			return true;
		}
		if (hit->kind == G_STATION) {
			if (s.sec != hit->sec) s.selPoints = json::array ();
			s.sec = hit->sec;
			Begin (D_STATION, p, mp);
			t.dragSec = hit->sec, t.grip = hit->pt;
			return true;
		}
		return false;
	}

	// a points loft's drag: the live parameters follow (every pane draws them); one edit on release
	void PDrag ()
	{
		shapeedit::State &s = shapeedit::S();
		State &t = T();
		if (t.drag == D_NONE) return;
		ImGuiIO &io = ImGui::GetIO ();
		ImVec2 mp = io.MousePos;
		const vdef::Part *sp = Shaped ();
		if (!sp || !s.start.contains ("sections") || t.dragSec >= (int)s.start["sections"].size ()) { t.drag = D_NONE, s.dragging = false; return; }
		vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
		if (!io.MouseDown[0]) {
			// let go: one edit (the box: its points selected)
			if (t.drag == D_BOX) {
				ImVec2 lo (std::min (t.box0.x, t.box1.x), std::min (t.box0.y, t.box1.y)), hi (std::max (t.box0.x, t.box1.x), std::max (t.box0.y, t.box1.y));
				json sel = io.KeyShift ? s.selPoints : json::array ();
				for (const PGrip &g : PGrips ())
					if (g.kind == G_POINT && g.at.x >= lo.x && g.at.x <= hi.x && g.at.y >= lo.y && g.at.y <= hi.y) { // ([fix1] the picked ones too)
						bool have = false;
						for (const json &k : sel) have |= k == g.idx;
						if (!have) sel.push_back (g.idx);
					}
				s.selPoints = sel;
			} else if (s.live != s.start) shapeedit::Apply (s.live);
			t.drag = D_NONE, s.dragging = false, t.said.clear ();
			return;
		}
		const json &S0 = s.start["sections"][t.dragSec];
		double ra = Num (S0, "raise");
		char b[160];
		b[0] = 0;
		switch (t.drag) {
		case D_POINT: {
			double a, y;
			t.o[SECTION].ToWorld (mp, a, y);
			if (t.dragMirror) a = -a;
			const json &g0 = S0["points"][t.dragIdx];
			double dx = Snap (a) - Num (g0, "x"), dy = Snap (y) - ra - Num (g0, "y");   // (the grabbed point on the grid)
			json q = s.start;
			bool ok = true;
			for (int k : t.moved) {
				if (k < 0 || k >= (int)S0["points"].size ()) continue;
				const json &a0 = S0["points"][k];
				ok = ok && shapeedit::MovePoint (q, t.dragSec, k, Num (a0, "x") + dx, Num (a0, "y") + dy, shapeedit::SoftRadius ());
			}
			if (ok) s.live = q, s.liveValid = true;
			const json &g1 = s.live["sections"][t.dragSec]["points"][t.dragIdx];
			snprintf (b, sizeof (b), "across %.2f  up %.2f m   (%+.2f, %+.2f)%s%s", Num (g1, "x"), Num (g1, "y") + ra, dx, dy,
				t.moved.size () > 1 ? "   all picked" : "", ok ? "" : "   the outline would cross: kept");
			break;
		}
		case D_SIL: {
			double a, v;
			t.o[t.dragPane].ToWorld (mp, a, v);
			int ia, ib;
			Axes (t.dragPane, ia, ib);
			Vec3 w = t.grip;
			w[ib] = v;
			Vec3 q3 = pl.Unapply (w);
			double value = Snap (t.dragView == shapeedit::SIL_SIDE ? q3[1] : q3[0]);
			bool mirror = Mirrored (s.start);
			if (t.dragView == shapeedit::SIL_SIDE) value = t.dragUp ? std::max (value, ra + 0.01) : std::min (value, ra - 0.01);
			else if (!mirror) value = t.dragUp ? std::max (value, 0.01) : std::min (value, -0.01);
			json q = s.start;
			if (shapeedit::MoveSilhouette (q, t.dragView, t.dragSec, value, shapeedit::SoftRadius ())) s.live = q, s.liveValid = true;
			double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
			for (const json &pt : s.live["sections"][t.dragSec]["points"]) x0 = std::min (x0, Num (pt, "x")), x1 = std::max (x1, Num (pt, "x")), y0 = std::min (y0, Num (pt, "y")), y1 = std::max (y1, Num (pt, "y"));
			if (t.dragView == shapeedit::SIL_SIDE) snprintf (b, sizeof (b), "%s %.2f m   height %.2f m", t.dragUp ? "top" : "bottom", value, y1 - y0);
			else snprintf (b, sizeof (b), "half-width %.2f m   width %.2f m", std::fabs (value), mirror ? 2 * x1 : x1 - x0);
			break;
		}
		case D_STATION: {
			double a, v;
			t.o[t.dragPane].ToWorld (mp, a, v);
			int ia, ib;
			Axes (t.dragPane, ia, ib);
			Vec3 w = t.grip;
			w[ia] = a;
			double z = Snap (pl.Unapply (w)[2]);
			json q = s.start;
			if (shapeedit::MoveStation (q, t.dragSec, z)) s.live = q, s.liveValid = true;
			snprintf (b, sizeof (b), "station %.2f m", Num (s.live["sections"][t.dragSec], "at"));
			break;
		}
		case D_BOX: t.box1 = mp; break;
		case D_SCALE: {
			double a, y;
			t.o[SECTION].ToWorld (mp, a, y);
			double sx = std::max (0.05, std::fabs (a - t.scx) / t.shx), sy = std::max (0.05, std::fabs (y - t.scy) / t.shy);
			if (io.KeyShift) sx = sy = std::max (sx, sy);   // (Shift: in proportion)
			json q = s.start;
			if (shapeedit::ScalePoints (q, t.dragSec, Selection (), sx, sy)) s.live = q, s.liveValid = true;
			snprintf (b, sizeof (b), "scale %.2f x %.2f", sx, sy);
			break;
		}
		}
		t.said = b;
	}

	void Click (Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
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
			float px = (mp.x - s.mouse0.x) * s.dirA.x + (mp.y - s.mouse0.y) * s.dirA.y;
			float py = (mp.x - s.mouse0.x) * s.dirB.x + (mp.y - s.mouse0.y) * s.dirB.y;
			double da = px / std::max (1e-3f, s.ppmA), db = s.ppmB > 0 ? py / std::max (1e-3f, s.ppmB) : 0;
			if (io.KeyShift) (std::fabs (da) > std::fabs (db) ? db : da) = 0;   // (Shift: one axis only)
			shapeedit::DragTo (s.handle, s.sec, s.start, da, db, s.live);
			s.liveValid = true;
		} else {
			json params = s.live;
			s.handle = -1, s.pane = -1;
			shapeedit::Apply (params);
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
			ui::PopFont ();
		}
		ImGui::End ();
	}

	// [shapeops19] the ruler of a points loft's drag (what it reads; soft select's reach), and the box being drawn
	void PReadout (ImDrawList *dl, const ImVec2 &mp)
	{
		State &t = T();
		if (t.drag == D_BOX) {
			dl->AddRectFilled (t.box0, t.box1, ui::Col32 (ui::ACCENT, 0.08f));
			dl->AddRect (t.box0, t.box1, ui::Col32 (ui::ACCENT, 0.8f), 0, 0, 1.2f);
			return;
		}
		if (t.drag == D_NONE || t.said.empty ()) return;
		std::string w = t.said;
		double R = shapeedit::SoftRadius ();
		if ((t.drag == D_POINT || t.drag == D_SIL) && R > 0) { char b[48]; snprintf (b, sizeof (b), "   soft %.1f m", R); w += b; }
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
		Label (dl, ImVec2 (mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::ACCENT), w.c_str ());
		ui::PopFont ();
	}
}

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
int Drawn () { return T().drawnFrame >= ImGui::GetFrameCount () - 1 ? T().drawn : 0; }

void Layout (const ImVec2 &ds, float top, float m)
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
			right = t.sectionShared ? ICON_LC_LINK "  shared scale" : ICON_LC_UNLINK "  own zoom  " + Fmt ("%.0f px/m", t.o[p].ppm);
		} else right = Fmt ("%.0f px/m", t.o[p].ppm) + "   " ICON_LC_LINK "  wheel zoom   " ICON_LC_FOCUS "  F fit";
		Frame (dl, p, title, right);
		ImVec2 p0, p1;
		Area (p, p0, p1);
		dl->PushClipRect (p0, p1, true);
		Grid (dl, p);
		if (p != SECTION)   // the rest of the ship, faint
			for (size_t k = 0; k < ctx.hulls[p].size (); k++) {
				if (ctx.owner[k] == sp->id) continue;
				Filled (dl, p, ctx.hulls[p][k], ui::Col32 (ui::TEXT, 0.035f));
				Poly (dl, p, ctx.hulls[p][k], ui::Col32 (ui::TEXT_DIM, 0.28f), 1.0f, true);
			}
		if (kind == "loft") DrawLoft (dl, p, pl);
		else DrawOther (dl, p, pl, *sp);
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
		if (ImGui::IsMouseClicked (ImGuiMouseButton_Left)) Click (over, mp);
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
	State &t = T();
	t.drawn = 0, t.panning = NONE, t.previewFrames = 0;
	H().RestoreCamera ();
}

void FramePreviewSoon () { T().previewFrames = 3; }

} // namespace panes
} // namespace creator
