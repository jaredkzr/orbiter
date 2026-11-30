// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] Shape editing's panel (ShapeEdit.h): the breadcrumb, the sections or planform drawn
// to scale with their handles, the numbers, the helpers, the ends, the skin, the inside, the nodes.

#include "ShapeEdit.h"
#include "Hangar.h"
#include "Build.h"
#include "KitSession.h"
#include "ShapeGen.h"
#include "PartsAero.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <functional>
#include <map>

namespace creator {
namespace shapeedit {

namespace {
	constexpr double PI = 3.14159265358979323846;
	const kit::Catalogue &Cat () { return kit::Installed (); }
	double Num (const json &j, const char *k, double d = 0) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
	double R4 (double x) { double r = std::round (x * 1e4) / 1e4; return r == 0 ? 0.0 : r; }

	void Label (const char *t) { ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL); ImGui::TextUnformatted (t); ui::PopFont (); }
	void Note (const std::string &t) { ImGui::PushTextWrapPos (0); ui::TextDim ("%s", t.c_str ()); ImGui::PopTextWrapPos (); }

	/// A number of the live parameters: dragged, typed; applied when let go
	bool Field (const char *label, json &obj, const char *key, double speed, double lo, double hi, const char *fmt, double def = 0)
	{
		double v = Num (obj, key, def);
		ImGui::PushID (key);
		Label (label);
		ImGui::SetNextItemWidth (-FLT_MIN);
		bool changed = ImGui::DragScalar ("##v", ImGuiDataType_Double, &v, (float)speed, &lo, &hi, fmt, ImGuiSliderFlags_AlwaysClamp);
		if (changed) { obj[key] = R4 (v); S().liveValid = true; }
		bool done = ImGui::IsItemDeactivatedAfterEdit ();
		uianchor::SetItem ((std::string ("shape.field.") + key).c_str ());
		ImGui::PopID ();
		return done;
	}
	bool Two (const char *l1, json &o1, const char *k1, const char *l2, json &o2, const char *k2, double speed, double lo, double hi, const char *fmt)
	{
		bool d = false;
		float w = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) * 0.5f;
		ImGui::BeginGroup (); ImGui::PushItemWidth (w);
		ImGui::BeginChild ((std::string ("##l") + k1).c_str (), ImVec2(w, ImGui::GetFrameHeightWithSpacing () * 2), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		d |= Field (l1, o1, k1, speed, lo, hi, fmt);
		ImGui::EndChild ();
		ImGui::SameLine ();
		ImGui::BeginChild ((std::string ("##r") + k2).c_str (), ImVec2(w, ImGui::GetFrameHeightWithSpacing () * 2), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		d |= Field (l2, o2, k2, speed, lo, hi, fmt);
		ImGui::EndChild ();
		ImGui::PopItemWidth (); ImGui::EndGroup ();
		return d;
	}
	bool Check (const char *label, json &obj, const char *key)
	{
		bool v = obj.value (key, false);
		if (ImGui::Checkbox (label, &v)) {
			if (v) obj[key] = true; else obj.erase (key);
			return true;
		}
		return false;
	}
	bool Pick (const char *label, json &obj, const char *key, const std::vector<std::string> &opts, const std::string &def)
	{
		std::string cur = obj.value (key, def);
		bool done = false;
		Label (label);
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::BeginCombo ((std::string ("##") + label + key).c_str (), cur.c_str ())) {
			for (const std::string &o : opts) if (ui::ComboItem (o.c_str (), o == cur)) { obj[key] = o; done = true; }
			ImGui::EndCombo ();
		}
		return done;
	}
	const std::vector<std::string> &Finishes () { static std::vector<std::string> v (std::begin (shapegen::FINISHES), std::end (shapegen::FINISHES)); return v; }
	const std::vector<std::string> &Tints () { static std::vector<std::string> v; if (v.empty ()) for (const auto &t : shapegen::PALETTE) v.push_back (t.name); return v; }

	// ---- a canvas: the selected section, or the planform, to scale, with handles ----------------

	struct Canvas { ImVec2 o; float s; ImVec2 p0, p1; };   // screen = o + (x, -y) * s
	ImVec2 At (const Canvas &c, double x, double y) { return ImVec2(c.o.x + (float)x * c.s, c.o.y - (float)y * c.s); }

	void CanvasDrag (const Canvas &c, const char *id, const std::vector<std::pair<int, ImVec2>> &handles, const std::vector<std::pair<ImVec2, ImVec2>> &axes)
	{
		State &s = S();
		ImGui::SetCursorScreenPos (c.p0);
		ImGui::InvisibleButton (id, ImVec2(c.p1.x - c.p0.x, c.p1.y - c.p0.y));
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		ImVec2 mp = ImGui::GetIO ().MousePos;
		if (ImGui::IsItemActivated ()) {
			int best = -1;
			float bd = ui::Px (14) * ui::Px (14);
			for (size_t i = 0; i < handles.size (); i++) {
				float dx = handles[i].second.x - mp.x, dy = handles[i].second.y - mp.y;
				if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, best = (int)i;
			}
			if (best >= 0 && !H().doc.readOnly) {
				s.handle = handles[best].first, s.inPanel = true, s.mouse0 = mp;
				s.start = Params (), s.live = s.start, s.liveValid = true;
				s.dirA = axes[best].first, s.dirB = axes[best].second;
			}
		}
		if (s.handle >= 0 && s.inPanel) {
			if (ImGui::IsItemActive ()) {
				float dx = mp.x - s.mouse0.x, dy = mp.y - s.mouse0.y;
				double da = (dx * s.dirA.x + dy * s.dirA.y) / c.s, db = (dx * s.dirB.x + dy * s.dirB.y) / c.s;
				if (ImGui::GetIO ().KeyShift) (std::fabs (da) > std::fabs (db) ? db : da) = 0;
				DragTo (s.handle, s.sec, s.start, da, db, s.live);
				s.liveValid = true;
			} else {
				json p = s.live;
				s.handle = -1, s.inPanel = false;
				Apply (p);
			}
		}
		for (size_t i = 0; i < handles.size (); i++) {
			bool hot = s.handle == handles[i].first && s.inPanel;
			dl->AddCircleFilled (handles[i].second, ui::Px (hot ? 7 : 5.5f), ui::Col32 (ui::ACCENT), 16);
			dl->AddCircle (handles[i].second, ui::Px (hot ? 9 : 7.5f), ui::Col32 (ui::WINDOW, 0.9f), 16, 1.5f);
			uianchor::Set ((std::string ("shape.canvas.") + HANDLE_NAMES[handles[i].first]).c_str (), handles[i].second.x, handles[i].second.y);
		}
	}

	void SectionCanvas (json &P)
	{
		State &s = S();
		json &sec = P["sections"][s.sec];
		float w = ImGui::GetContentRegionAvail ().x, h = w * 0.62f;
		ImVec2 p0 = ImGui::GetCursorScreenPos (), p1 (p0.x + w, p0.y + h);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddRectFilled (p0, p1, ui::Col32 (ui::RAISED, 0.7f), ui::Px (8));
		// (the scale: the largest section fits)
		double ext = 0.5;
		for (const json &q : P["sections"]) ext = std::max ({ ext, Num (q, "width") / 2, Num (q, "upper") + std::fabs (Num (q, "raise")), Num (q, "lower") + std::fabs (Num (q, "raise")) });
		Canvas c;
		c.s = (float)(0.42 * std::min (w, h) / ext), c.o = ImVec2((p0.x + p1.x) / 2, (p0.y + p1.y) / 2), c.p0 = p0, c.p1 = p1;
		// the axes, the neighbours faint, this one bright; a kit diameter's circle for "Fit a tank inside"
		dl->AddLine (ImVec2(p0.x + 8, c.o.y), ImVec2(p1.x - 8, c.o.y), ui::Col32 (ui::LINE), 1);
		dl->AddLine (ImVec2(c.o.x, p0.y + 8), ImVec2(c.o.x, p1.y - 8), ui::Col32 (ui::LINE), 1);
		auto outline = [&](const json &q, ImU32 col, float th) {
			ImVec2 prev;
			for (int i = 0; i <= 64; i++) {
				double t = 2 * PI * i / 64, cth = std::cos (t), sth = std::sin (t);
				double a = Num (q, "width") / 2, bu = Num (q, "upper"), bl = Num (q, "lower"), ra = Num (q, "raise"), n = Num (q, "exponent", 2), nl = q.value ("flatBottom", false) ? 12.0 : n;
				double nn = sth >= 0 ? n : nl;
				double x = a * (cth < 0 ? -1 : 1) * std::pow (std::fabs (cth), 2.0 / nn);
				double y = ra + (sth >= 0 ? bu * std::pow (std::fabs (sth), 2.0 / n) : -bl * std::pow (std::fabs (sth), 2.0 / nl));
				ImVec2 pt = At (c, x, y);
				if (i) dl->AddLine (prev, pt, col, th);
				prev = pt;
			}
		};
		int n = (int)P["sections"].size ();
		if (s.sec > 0) outline (P["sections"][s.sec - 1], ui::Col32 (ui::TEXT, 0.25f), 1);
		if (s.sec + 1 < n) outline (P["sections"][s.sec + 1], ui::Col32 (ui::TEXT, 0.25f), 1);
		outline (sec, ui::Col32 (ui::ACCENT), 2.5f);
		char t[64];
		snprintf (t, sizeof (t), "%.2f x %.2f m", Num (sec, "width"), Num (sec, "upper") + Num (sec, "lower"));
		dl->AddText (ImVec2(p0.x + ui::Px (8), p0.y + ui::Px (6)), ui::Col32 (ui::TEXT_DIM), t);
		bool fit = (s.sec == 0 && P["aft"].value ("end", std::string ()) == "ring") || (s.sec == n - 1 && P["fwd"].value ("end", std::string ()) == "ring");
		std::vector<std::pair<int, ImVec2>> hs;
		std::vector<std::pair<ImVec2, ImVec2>> ax;
		if (!fit) {
			for (int hh : { (int)H_SIDE, (int)H_TOP, (int)H_BOTTOM, (int)H_CORNER }) {
				if (hh == H_CORNER && !stages::Full () && !s.more) continue;
				Vec3 pos, A, B;
				if (!HandleAt ("loft", P, s.sec, hh, pos, A, B)) continue;
				hs.push_back ({ hh, At (c, pos[0], pos[1]) });
				float l = (float)std::hypot (A[0], A[1]);
				ax.push_back ({ ImVec2((float)(A[0] / l), (float)(-A[1] / l)), ImVec2(0, 0) });
			}
		} else dl->AddText (ImVec2(p0.x + ui::Px (8), p1.y - ui::Px (22)), ui::Col32 (ui::TEXT_DIM), "Fitted to a kit diameter: round");
		CanvasDrag (c, "##seccanvas", hs, ax);
		ImGui::SetCursorScreenPos (ImVec2(p0.x, p1.y + ui::Px (6)));
	}

	void PlanformCanvas (json &P)
	{
		State &s = S();
		float w = ImGui::GetContentRegionAvail ().x, h = w * 0.7f;
		ImVec2 p0 = ImGui::GetCursorScreenPos (), p1 (p0.x + w, p0.y + h);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddRectFilled (p0, p1, ui::Col32 (ui::RAISED, 0.7f), ui::Px (8));
		// stations (x span, z chord: forward up on the canvas)
		struct St { double x, zle, c; };
		std::vector<St> st{ { 0, Num (P, "rootChord") / 2, Num (P, "rootChord") } };
		for (const json &q : P["panels"]) {
			const St &a = st.back ();
			double b = Num (q, "span");
			st.push_back ({ a.x + b, a.zle - b * std::tan (Num (q, "sweep") * PI / 180), Num (q, "tipChord") });
		}
		double xmax = st.back ().x, zmin = 1e30, zmax = -1e30;
		for (const St &q : st) zmin = std::min (zmin, q.zle - q.c), zmax = std::max (zmax, q.zle);
		Canvas c;
		c.s = (float)std::min ((w - ui::Px (40)) / std::max (xmax, 0.1), (h - ui::Px (40)) / std::max (zmax - zmin, 0.1));
		c.o = ImVec2(p0.x + ui::Px (20), p0.y + ui::Px (20) + (float)(zmax * c.s)), c.p0 = p0, c.p1 = p1;
		for (size_t k = 0; k + 1 < st.size (); k++) {
			const St &a = st[k], &b = st[k + 1];
			ImVec2 pts[4] = { At (c, a.x, a.zle), At (c, b.x, b.zle), At (c, b.x, b.zle - b.c), At (c, a.x, a.zle - a.c) };
			bool sel = (int)k == s.sec;
			dl->AddConvexPolyFilled (pts, 4, ui::Col32 (ui::ACCENT, sel ? 0.25f : 0.08f));
			dl->AddPolyline (pts, 4, ui::Col32 (sel ? ui::ACCENT : ui::TEXT_DIM), ImDrawFlags_Closed, sel ? 2.5f : 1.2f);
		}
		// the control surfaces
		double span = xmax;
		for (const json &q : P["controls"]) {
			double f = Num (q, "from") * span, t = Num (q, "to") * span, ch = Num (q, "chord");
			auto te = [&](double x, double frac) {
				size_t k = 1;
				while (k + 1 < st.size () && x > st[k].x) k++;
				const St &a = st[k - 1], &b = st[k];
				double u = (x - a.x) / std::max (1e-9, b.x - a.x);
				double zle = a.zle + (b.zle - a.zle) * u, cc = a.c + (b.c - a.c) * u;
				return At (c, x, zle - cc * frac);
			};
			ImVec2 pts[4] = { te (f, 1 - ch), te (t, 1 - ch), te (t, 1), te (f, 1) };
			dl->AddConvexPolyFilled (pts, 4, ui::Col32 (ui::CAUTION, 0.3f));
		}
		std::vector<std::pair<int, ImVec2>> hs;
		std::vector<std::pair<ImVec2, ImVec2>> ax;
		int k = std::max (0, std::min (s.sec, (int)st.size () - 2));
		hs.push_back ({ H_TIP_LE, At (c, st[k + 1].x, st[k + 1].zle) }); ax.push_back ({ ImVec2(1, 0), ImVec2(0, -1) });
		hs.push_back ({ H_TIP_TE, At (c, st[k + 1].x, st[k + 1].zle - st[k + 1].c) }); ax.push_back ({ ImVec2(0, 1), ImVec2(0, 0) });
		hs.push_back ({ H_ROOT_TE, At (c, 0, st[0].zle - st[0].c) }); ax.push_back ({ ImVec2(0, 1), ImVec2(0, 0) });
		char t[96];
		snprintf (t, sizeof (t), "span %.2f m", xmax);
		dl->AddText (ImVec2(p0.x + ui::Px (8), p1.y - ui::Px (22)), ui::Col32 (ui::TEXT_DIM), t);
		CanvasDrag (c, "##plancanvas", hs, ax);
		ImGui::SetCursorScreenPos (ImVec2(p0.x, p1.y + ui::Px (6)));
	}

	// ---- the tabs ------------------------------------------------------------------------------

	void SkinTab (json &P, const std::string &kind)
	{
		bool apply = false;
		if (!P.contains ("skin")) P["skin"] = json::object ();
		json &sk = P["skin"];
		ui::SectionHeader ("Whole skin");
		apply |= Pick ("Finish", sk, "finish", Finishes (), "skin");
		apply |= Pick ("Tint", sk, "tint", Tints (), "white");
		auto zone = [&](const char *title, const char *key, const char *finish, const char *tint, const std::function<bool (json &)> &more) {
			bool on = sk.contains (key);
			ImGui::PushID (key);
			if (ImGui::Checkbox (title, &on)) {
				if (on) sk[key] = json{ { "finish", finish }, { "tint", tint } }; else sk.erase (key);
				apply = true;
			}
			if (sk.contains (key)) {
				ImGui::Indent ();
				apply |= Pick ("Finish", sk[key], "finish", Finishes (), finish);
				apply |= Pick ("Tint", sk[key], "tint", Tints (), tint);
				apply |= more (sk[key]);
				ImGui::Unindent ();
			}
			ImGui::PopID ();
		};
		if (kind == "loft") {
			ui::SectionHeader ("Zones");
			zone ("Belly (heat tiles)", "belly", "tiles", "natural", [](json &z) { return Field ("Up to (0 the keel, 1 the chine)", z, "up", 0.01, 0.0, 2.0, "%.2f", 1.0); });
			double zmax = Num (P["sections"].back (), "at");
			zone ("Nose cap", "nose", "composite", "natural", [zmax](json &z) { return Field ("From station [m]", z, "from", 0.01, -1e3, 1e3, "%.2f m", zmax - 1); });
		}
		if (kind == "panel") {
			ui::SectionHeader ("Zones");
			zone ("Lower side", "lower", "tiles", "natural", [](json &) { return false; });
			zone ("Leading edge", "edge", "composite", "natural", [](json &z) { return Field ("Chord share", z, "chord", 0.005, 0.01, 0.3, "%.2f", 0.06); });
		}
		if (apply) Apply (P);
	}

	void InsideTab (json &P)
	{
		State &s = S();
		vdef::VesselDef &d = H().doc.def;
		const vdef::Part *p = d.FindPart (s.part);
		if (!p) return;
		json k = p->extra.value ("kit", json::object ());
		json tank = k.contains ("inside") ? k["inside"].value ("tank", json ()) : json ();
		ui::SectionHeader ("A tank in the hull");
		bool on = !tank.is_null ();
		if (ImGui::Checkbox ("Propellant between two stations", &on)) {
			double z0 = Num (P["sections"].front (), "at"), z1 = Num (P["sections"].back (), "at");
			json t = on ? json{ { "from", R4 (z0 + 0.2 * (z1 - z0)) }, { "to", R4 (z0 + 0.7 * (z1 - z0)) }, { "propellant", "kerosene" }, { "fill", 0.85 } } : json ();
			vdef::VesselDef before = d;
			std::string err;
			if (kit::SetShapeTank (d, Cat (), s.part, t, &err)) Edited (); else { ReplaceDef (d, std::move (before)); H().status = err, H().statusError = true; }
			return;
		}
		uianchor::SetItem ("shape.inside.tank");
		if (!on) { Note ("The fuselage's own volume can hold propellant: it joins the ship's store of that kind, as stacked kit tanks pool."); return; }
		static json edit;
		if (!ImGui::IsAnyItemActive ()) edit = tank;
		bool apply = false;
		apply |= Field ("From station [m]", edit, "from", 0.02, -1e3, 1e3, "%.2f m");
		apply |= Field ("To station [m]", edit, "to", 0.02, -1e3, 1e3, "%.2f m");
		apply |= Field ("Fill (of the volume)", edit, "fill", 0.005, 0.05, 1.0, "%.2f");
		apply |= Pick ("Propellant", edit, "propellant", { "kerosene", "hydrogen", "fusion" }, "kerosene");
		double vol = kit::ShapeVolumeBetween ("loft", P, Num (edit, "from"), Num (edit, "to"));
		ui::TextDim ("Volume %.1f m3, propellant %.0f kg", vol, kit::ShapeTankMass (d, Cat (), s.part));
		if (apply) {
			vdef::VesselDef before = d;
			std::string err;
			if (kit::SetShapeTank (d, Cat (), s.part, edit, &err)) Edited (); else { ReplaceDef (d, std::move (before)); H().status = err, H().statusError = true; }
		}
	}

	void NodesTab ()
	{
		State &s = S();
		vdef::VesselDef &d = H().doc.def;
		const vdef::Part *p = d.FindPart (s.part);
		if (!p) return;
		ui::SectionHeader ("Nodes on the surface");
		json k = p->extra.value ("kit", json::object ());
		std::string gone;
		if (k.contains ("nodes"))
			for (const json &n : k["nodes"]) {
				std::string id = n.value ("id", std::string ());
				ImGui::PushID (id.c_str ());
				ImGui::Text ("%s  at %.2f, %.2f, %.2f", id.c_str (), n["pos"][0].get<double> (), n["pos"][1].get<double> (), n["pos"][2].get<double> ());
				ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (28));
				if (ui::IconButton (ICON_LC_TRASH_2, "Remove the node (and what hangs from it)")) gone = id;
				ImGui::PopID ();
			}
		if (!gone.empty ()) {
			vdef::VesselDef before = d;
			std::string err;
			if (kit::RemoveShapeNode (d, Cat (), s.part, gone, &err)) Edited (); else { ReplaceDef (d, std::move (before)); H().status = err, H().statusError = true; }
		}
		if (ui::SecondaryButton (s.placing ? "Click on the shape ... (Esc: no)" : ICON_LC_PLUS "  Place a node", ImVec2(-FLT_MIN, 0))) s.placing = !s.placing;
		uianchor::SetItem ("shape.node.place");
		Note ("A mount node anywhere on the surface: engines, gear and fittings snap to it as to any node.");
	}

	void SectionsTab (json &P)
	{
		State &s = S();
		bool full = stages::Full () || s.more;
		int n = (int)P["sections"].size ();
		s.sec = std::max (0, std::min (s.sec, n - 1));
		if (!full) {
			// Guided: width, height and length only
			ui::SectionHeader ("Size");
			json &mid = P["sections"][n / 2];
			bool apply = false;
			double w0 = Num (mid, "width"), h0 = Num (mid, "upper") + Num (mid, "lower"), l0 = Num (P["sections"].back (), "at") - Num (P["sections"].front (), "at");
			json g{ { "width", w0 }, { "height", h0 }, { "length", l0 } };
			apply |= Field ("Width [m]", g, "width", 0.01, 0.2, 50, "%.2f m");
			apply |= Field ("Height [m]", g, "height", 0.01, 0.2, 50, "%.2f m");
			apply |= Field ("Length [m]", g, "length", 0.02, 0.5, 200, "%.2f m");
			double sw = Num (g, "width") / std::max (w0, 1e-6), sh = Num (g, "height") / std::max (h0, 1e-6), sl = Num (g, "length") / std::max (l0, 1e-6);
			if (sw != 1 || sh != 1 || sl != 1) {
				double z0 = Num (P["sections"].front (), "at");
				for (int k = 0; k < n; k++) {
					json &q = P["sections"][k];
					q["at"] = R4 (z0 + (Num (q, "at") - z0) * sl);
					bool fit = (k == 0 && P["aft"].value ("end", std::string ()) == "ring") || (k == n - 1 && P["fwd"].value ("end", std::string ()) == "ring");
					if (fit) continue;
					q["width"] = R4 (Num (q, "width") * sw), q["upper"] = R4 (Num (q, "upper") * sh), q["lower"] = R4 (Num (q, "lower") * sh);
				}
				s.liveValid = true;
			}
			if (apply) Apply (P);
			if (ImGui::Checkbox ("More handles", &s.more)) {}
			uianchor::SetItem ("shape.more");
			return;
		}
		ui::SectionHeader ("Sections");
		for (int k = 0; k < n; k++) {
			const json &q = P["sections"][k];
			char lab[32], det[64];
			snprintf (lab, sizeof (lab), "%d%s", k + 1, k == 0 ? "  aft" : k == n - 1 ? "  forward" : "");
			snprintf (det, sizeof (det), "at %.2f  %.2f x %.2f", Num (q, "at"), Num (q, "width"), Num (q, "upper") + Num (q, "lower"));
			ImGui::PushID (k);
			if (ui::ListRow ("##sec", ICON_LC_CIRCLE, lab, det, s.sec == k)) s.sec = k;
			uianchor::SetItem (("shape.sec." + std::to_string (k + 1)).c_str ());
			ImGui::PopID ();
		}
		float bw = (ImGui::GetContentRegionAvail ().x - 2 * ImGui::GetStyle ().ItemSpacing.x) / 3;
		if (ui::SecondaryButton (ICON_LC_PLUS " Section", ImVec2(bw, 0))) { json p = P; if (AddSection (p, s.sec, false)) { Apply (p); s.sec++; } }
		uianchor::SetItem ("shape.sec.add");
		ImGui::SameLine ();
		if (ui::SecondaryButton ("Split here", ImVec2(bw, 0))) { json p = P; if (AddSection (p, s.sec, true)) { Apply (p); s.sec++; } }
		uianchor::SetItem ("shape.sec.split");
		ImGui::SameLine ();
		if (ui::SecondaryButton ("Delete", ImVec2(bw, 0))) { json p = P; if (DeleteSection (p, s.sec)) { Apply (p); s.sec = std::max (0, s.sec - 1); } else { H().status = "An end section stays: change the end instead", H().statusError = true; } }
		uianchor::SetItem ("shape.sec.delete");
		ImGui::Dummy (ImVec2(0, ui::Px (4)));
		SectionCanvas (P);
		json &sec = P["sections"][s.sec];
		bool apply = false;
		apply |= Field ("Station along the spine [m]", sec, "at", 0.01, -1e3, 1e3, "%.2f m");
		apply |= Field ("Width [m]", sec, "width", 0.005, 0.01, 50, "%.3f m");
		apply |= Two ("Above the centre [m]", sec, "upper", "Below [m]", sec, "lower", 0.005, 0.005, 25, "%.3f m");
		apply |= Two ("Round 2 .. square 8", sec, "exponent", "Raise [m]", sec, "raise", 0.01, -25, 25, "%.2f");
		apply |= Check ("Flat underside (tiles, belly landings)", sec, "flatBottom");
		apply |= Check ("Sharp edge here (the skin does not round through)", sec, "sharp");
		ui::SectionHeader ("Helpers");
		float hw = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) / 2;
		if (s.sec > 0 && ui::SecondaryButton ("Same as the one before", ImVec2(hw, 0))) {
			json at = sec["at"];
			sec = P["sections"][s.sec - 1];
			sec["at"] = at;
			sec.erase ("sharp");
			apply = true;
		}
		ImGui::SameLine ();
		if (ui::SecondaryButton ("Make it symmetric", ImVec2(hw, 0))) { double m = std::max (Num (sec, "upper"), Num (sec, "lower")); sec["upper"] = sec["lower"] = m; sec.erase ("flatBottom"); apply = true; }
		if (s.sec > 0 && s.sec + 1 < n && ui::SecondaryButton ("Smooth (between its neighbours)", ImVec2(hw, 0))) {
			const json &a = P["sections"][s.sec - 1], &b = P["sections"][s.sec + 1];
			double t = (Num (sec, "at") - Num (a, "at")) / std::max (1e-6, Num (b, "at") - Num (a, "at"));
			for (const char *key : { "width", "upper", "lower", "raise", "exponent" }) sec[key] = R4 (Num (a, key) + (Num (b, key) - Num (a, key)) * t);
			apply = true;
		}
		ImGui::SameLine ();
		{
			ImGui::SetNextItemWidth (hw);
			if (ImGui::BeginCombo ("##fittank", "Fit a tank inside")) {
				for (double dd : shapegen::LADDER)
					if (ui::ComboItem ((std::to_string (dd).substr (0, 3) + " m").c_str (), false)) {
						double need = dd / 2 + 0.06;   // (a kit diameter and a wall round it)
						sec["width"] = R4 (std::max (Num (sec, "width"), 2 * need));
						sec["upper"] = R4 (std::max (Num (sec, "upper"), need)), sec["lower"] = R4 (std::max (Num (sec, "lower"), need));
						apply = true;
					}
				ImGui::EndCombo ();
			}
		}
		// the ends
		ui::SectionHeader ("Ends");
		for (const char *e : { "aft", "fwd" }) {
			ImGui::PushID (e);
			json &E = P[e];
			std::string end = E.value ("end", std::string ());
			apply |= Pick (std::string (e) == "aft" ? "Aft end" : "Forward end", E, "end", { "point", "flat", "open", "ring" }, end);
			if (E.value ("end", std::string ()) == "ring") {
				double fit = Num (E, "fit", 3.0);
				Label ("Fit a kit diameter");
				ImGui::SetNextItemWidth (-FLT_MIN);
				if (ImGui::BeginCombo ("##fit", (std::to_string (fit).substr (0, 3) + " m").c_str ())) {
					for (double dd : shapegen::LADDER) if (ui::ComboItem ((std::to_string (dd).substr (0, 3) + " m").c_str (), std::fabs (dd - fit) < 1e-6)) { E["fit"] = dd; apply = true; }
					ImGui::EndCombo ();
				}
				uianchor::SetItem ((std::string ("shape.fit.") + e).c_str ());
				if (!E.contains ("fit")) E["fit"] = 3.0;
			}
			if (E.value ("end", std::string ()) == "point") apply |= Field ("Blunt (0 a cone, 1 round)", E, "blunt", 0.01, 0, 1, "%.2f", 1.0);
			ImGui::PopID ();
		}
		if (apply) Apply (P);
	}

	void PlanformTab (json &P)
	{
		State &s = S();
		int np = (int)P["panels"].size ();
		s.sec = std::max (0, std::min (s.sec, np - 1));
		PlanformCanvas (P);
		bool apply = false;
		apply |= Field ("Root chord [m]", P, "rootChord", 0.01, 0.05, 100, "%.2f m");
		if (np > 1) {
			std::vector<const char *> labels;
			static const char *names[8] = { "Panel 1", "Panel 2", "Panel 3", "Panel 4", "Panel 5", "Panel 6", "Panel 7", "Panel 8" };
			for (int k = 0; k < np && k < 8; k++) labels.push_back (names[k]);
			ui::Segmented ("##panels", labels.data (), (int)labels.size (), &s.sec);
		}
		json &q = P["panels"][s.sec];
		apply |= Two ("Span [m]", q, "span", "Tip chord [m]", q, "tipChord", 0.01, 0.02, 100, "%.2f m");
		apply |= Two ("Sweep [deg]", q, "sweep", "Dihedral [deg]", q, "dihedral", 0.1, -60, 80, "%.1f");
		apply |= Field ("Twist at the tip [deg]", q, "twist", 0.05, -15, 15, "%.1f");
		float bw = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) / 2;
		if (ui::SecondaryButton (ICON_LC_PLUS " Panel", ImVec2(bw, 0))) {
			json nq = q;
			nq["span"] = R4 (0.5 * Num (q, "span")), nq["tipChord"] = R4 (0.6 * Num (q, "tipChord"));
			P["panels"].insert (P["panels"].begin () + s.sec + 1, nq);
			apply = true;
			s.sec++;
		}
		ImGui::SameLine ();
		if (np > 1 && ui::SecondaryButton ("Remove panel", ImVec2(bw, 0))) { P["panels"].erase (P["panels"].begin () + s.sec); s.sec = std::max (0, s.sec - 1); apply = true; }
		ui::SectionHeader ("Section");
		apply |= Field ("Thickness (of the chord)", P, "thickness", 0.001, 0.01, 0.4, "%.3f", 0.1);
		apply |= Pick ("Family", P, "family", { "symmetric", "cambered", "wedge", "flat" }, "symmetric");
		apply |= Pick ("Leading edge", P, "edge", { "blunt", "sharp" }, "blunt");
		apply |= Field ("Sunk into the hull [m]", P, "inset", 0.005, 0, 2, "%.2f m", 0.15);
		ui::SectionHeader ("Control surfaces");
		if (!P.contains ("controls")) P["controls"] = json::array ();
		int gone = -1;
		for (int k = 0; k < (int)P["controls"].size (); k++) {
			json &c = P["controls"][k];
			ImGui::PushID (k);
			apply |= Two ("From (span share)", c, "from", "To", c, "to", 0.005, 0, 1, "%.2f");
			apply |= Field ("Chord share", c, "chord", 0.005, 0.05, 0.6, "%.2f", 0.25);
			if (ui::SecondaryButton ("Remove", ImVec2(-FLT_MIN, 0))) gone = k;
			ImGui::PopID ();
		}
		if (gone >= 0) { P["controls"].erase (P["controls"].begin () + gone); apply = true; }
		if (ui::SecondaryButton (ICON_LC_PLUS " Control surface (aft edge)", ImVec2(-FLT_MIN, 0))) { P["controls"].push_back (json{ { "from", 0.5 }, { "to", 0.9 }, { "chord", 0.25 } }); apply = true; }
		if (apply) Apply (P);
	}

	void NumbersTab (json &P, const std::string &kind)
	{
		bool apply = false;
		if (kind == "revolution") {
			apply |= Pick ("Profile", P, "profile", { "cone", "ogive", "parabola", "spherecap", "twocone" }, "cone");
			apply |= Field ("Base diameter [m]", P, "diameter", 0.01, 0.02, 100, "%.2f m");
			apply |= Field ("Top diameter (0: pointed) [m]", P, "top", 0.01, 0, 100, "%.2f m");
			apply |= Field ("Length [m]", P, "length", 0.01, 0.05, 200, "%.2f m");
			if (Num (P, "top") <= 0) apply |= Field ("Tip radius [m]", P, "tip", 0.005, 0, 5, "%.3f m");
			apply |= Check ("Hollow", P, "hollow");
			apply |= Check ("Base fitted to its kit ring", P, "fitBase");
			apply |= Check ("Top fitted to its kit ring", P, "fitTop");
		} else if (kind == "fairing") {
			apply |= Field ("Cylinder [m]", P, "cylinder", 0.01, 0.1, 100, "%.2f m");
			apply |= Field ("Nose [m]", P, "nose", 0.01, 0.2, 100, "%.2f m");
			apply |= Pick ("Nose profile", P, "profile", { "ogive", "cone", "parabola" }, "ogive");
			apply |= Field ("Tip radius [m]", P, "tip", 0.005, 0, 5, "%.3f m");
			json pet{ { "petals", Num (P, "petals", 2) } };
			if (Field ("Petals (2 or 3)", pet, "petals", 0.05, 2, 3, "%.0f")) { P["petals"] = (int)std::lround (Num (pet, "petals")); apply = true; }
		} else if (kind == "plate") {
			if (P.contains ("size") && P["size"].is_array ()) {
				json f{ { "width", P["size"][0] }, { "thickness", P["size"][1] }, { "length", P["size"][2] } };
				bool d = Field ("Width [m]", f, "width", 0.005, 0.005, 100, "%.3f m") | Field ("Thickness [m]", f, "thickness", 0.002, 0.005, 100, "%.3f m") | Field ("Length [m]", f, "length", 0.005, 0.005, 100, "%.3f m");
				P["size"] = json::array ({ f["width"], f["thickness"], f["length"] });
				apply |= d;
			}
			apply |= Field ("Edge bevel [m]", P, "bevel", 0.001, 0, 1, "%.3f m");
		}
		apply |= Pick ("Build", P, "build", { "light", "tiles", "heavy" }, "light");
		if (apply) Apply (P);
	}
}

void DrawPanel ()
{
	State &s = S();
	vdef::VesselDef &d = H().doc.def;
	const vdef::Part *p = d.FindPart (s.part);
	if (!p) { Leave (); return; }
	std::string kind = Kind ();
	if (!ImGui::IsAnyItemActive () && s.handle < 0) s.liveValid = false;   // (the parameters as they stand)
	json &P = Params ();
	// the breadcrumb and the way back
	ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
	ui::TextDim ("Build  %s  %s  %s  Shape", ICON_LC_CHEVRON_RIGHT, s.part.c_str (), ICON_LC_CHEVRON_RIGHT);
	ui::PopFont ();
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
	static const std::map<std::string, const char *> titles = { { "loft", "Fuselage" }, { "panel", "Wing or tail" }, { "revolution", "Body of revolution" }, { "fairing", "Fairing" }, { "plate", "Plate or beam" } };
	ImGui::TextUnformatted (titles.count (kind) ? titles.at (kind) : "Shape");
	ui::PopFont ();
	if (ui::PrimaryButton (ICON_LC_CHECK "  Done shaping", ImVec2(-FLT_MIN, 0))) {
		std::string id = s.part;
		Leave ();
		build::S ().sel = id;
		return;
	}
	uianchor::SetItem ("shape.done");
	ui::TextDim ("%.0f kg, %zu hulls, %s%s", p->mass, p->hulls.size (), p->mesh.c_str (),
		kind == "panel" && P.value ("hand", std::string ()) == "left" ? ", left hand" : "");
	// the ship's balance ("From the parts"), with its button
	{
		partsaero::Balance b = partsaero::Check (d);
		if (b.valid) {
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (b.state == "balanced" ? ui::ACCENT : b.state == "marginal" ? ui::CAUTION : ui::WARNING));
			ImGui::PushTextWrapPos (0);
			ImGui::TextUnformatted (b.text.c_str ());
			ImGui::PopTextWrapPos ();
			ImGui::PopStyleColor ();
			if (b.state != "balanced") {
				if (ui::SecondaryButton (ICON_LC_SCALE "  Balance it for me", ImVec2(-FLT_MIN, 0))) {
					vdef::VesselDef before = d;
					std::string said;
					bool ok = partsaero::BalanceForMe (d, Cat (), said);
					H().status = said, H().statusError = !ok, H().statusT = 0;
					printf ("Creator: balance: %s\n", said.c_str ());
					s.liveValid = false;
					if (vdef::Write (before) != vdef::Write (d)) Edited ();
				}
				uianchor::SetItem ("shape.balance");
			}
		}
	}
	// the tabs
	std::vector<const char *> tabs;
	if (kind == "loft") tabs = { "Sections", "Skin", "Inside", "Nodes" };
	else if (kind == "panel") tabs = { "Planform", "Skin" };
	else tabs = { "Shape", "Skin", "Nodes" };
	s.tab = std::min (s.tab, (int)tabs.size () - 1);
	if (!stages::Full () && !s.more) s.tab = 0;
	else {
		ui::Segmented ("##shtabs", tabs.data (), (int)tabs.size (), &s.tab);
		ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		for (size_t i = 0; i < tabs.size (); i++) uianchor::Set ((std::string ("shape.tab.") + tabs[i]).c_str (), a.x + (b.x - a.x) * (i + 0.5f) / tabs.size (), (a.y + b.y) * 0.5f);
	}
	ImGui::BeginChild ("##shbody", ImVec2(0, 0));
	std::string tab = tabs[s.tab];
	if (tab == "Sections") SectionsTab (P);
	else if (tab == "Planform") PlanformTab (P);
	else if (tab == "Skin") SkinTab (P, kind);
	else if (tab == "Inside") InsideTab (P);
	else if (tab == "Nodes") NodesTab ();
	else NumbersTab (P, kind);
	ui::ScrollFade ();
	ImGui::EndChild ();
}

} // namespace shapeedit
} // namespace creator
