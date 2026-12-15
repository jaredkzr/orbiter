// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] Shape editing's panel (ShapeEdit.h): the breadcrumb, the numbers, the helpers, the ends,
// the skin, the inside, the nodes. [panes19] Shape mode's numbers column (design 19, 7.5): the part's
// checks kept in view (mass, volume, tank, the ship's balance); the sections and the planform are drawn,
// with their handles, in the flat panes (ShapePanes.cpp) - no longer in the panel.

#include "ShapeEdit.h"
#include "ShapePanes.h" // [shapeops19] (a neighbour's outline)
#include "RefImages.h" // [refimg19]
#include <filesystem>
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
	// [shapeops19] a points section's width and height (from its points) / scaled to new ones about its centre
	void Extent (const json &sec, bool mirror, double &w, double &h)
	{
		double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
		for (const json &q : sec["points"]) x0 = std::min (x0, Num (q, "x")), x1 = std::max (x1, Num (q, "x")), y0 = std::min (y0, Num (q, "y")), y1 = std::max (y1, Num (q, "y"));
		w = x1 < x0 ? 0 : mirror ? 2 * x1 : x1 - x0, h = y1 < y0 ? 0 : y1 - y0;
	}
	void ScaleSection (json &sec, double sx, double sy)
	{
		for (json &q : sec["points"]) q["x"] = std::round (Num (q, "x") * sx * 1e6) / 1e6, q["y"] = std::round (Num (q, "y") * sy * 1e6) / 1e6;
	}
	bool Mirrored (const json &P) { return !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ()); }

	const std::vector<std::string> &Tints () { static std::vector<std::string> v; if (v.empty ()) for (const auto &t : shapegen::PALETTE) v.push_back (t.name); return v; }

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
		apply |= Pick ("Propellant", edit, "propellant", { "kerosene", "hydrogen", "fusion", "krypton" }, "kerosene");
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
				if (n.value ("kind", std::string ()) == "engine") // [accfixB] (an engine node: its ring)
					ImGui::Text ("%s  (engine, %.1f m)  at %.2f, %.2f, %.2f", id.c_str (), n.value ("size", 2.0), n["pos"][0].get<double> (), n["pos"][1].get<double> (), n["pos"][2].get<double> ());
				else ImGui::Text ("%s  at %.2f, %.2f, %.2f", id.c_str (), n["pos"][0].get<double> (), n["pos"][1].get<double> (), n["pos"][2].get<double> ());
				ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (28));
				if (ui::IconButton (ICON_LC_TRASH_2, "Remove the node (and what hangs from it)")) gone = id;
				ImGui::PopID ();
			}
		if (!gone.empty ()) {
			vdef::VesselDef before = d;
			std::string err;
			if (kit::RemoveShapeNode (d, Cat (), s.part, gone, &err)) Edited (); else { ReplaceDef (d, std::move (before)); H().status = err, H().statusError = true; }
		}
		{ // [accfixB] (B2) the kind of node placed: a mount node (fittings, gear) or an engine node (an engine's top hangs from it)
			static const char *kinds[2] = { "Mount", "Engine" };
			int k = s.nodeKind == "engine" ? 1 : 0;
			Label ("Kind");
			if (ui::Segmented ("##nodekind", kinds, 2, &k)) s.nodeKind = k ? "engine" : "mount";
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			uianchor::Set ("shape.node.kind.mount", a.x + (b.x - a.x) * 0.25f, (a.y + b.y) * 0.5f);
			uianchor::Set ("shape.node.kind.engine", a.x + (b.x - a.x) * 0.75f, (a.y + b.y) * 0.5f);
			if (s.nodeKind == "engine") {
				Label ("Engine size");
				ImGui::SetNextItemWidth (-FLT_MIN);
				if (ImGui::BeginCombo ("##nodesize", (std::to_string (s.nodeSize).substr (0, 3) + " m").c_str ())) {
					for (double dd : shapegen::LADDER) if (ui::ComboItem ((std::to_string (dd).substr (0, 3) + " m").c_str (), std::fabs (dd - s.nodeSize) < 1e-6)) s.nodeSize = dd;
					ImGui::EndCombo ();
				}
				uianchor::SetItem ("shape.node.size");
			}
		}
		if (ui::SecondaryButton (s.placing ? "Click on the shape ... (Esc: no)" : (s.nodeKind == "engine" ? ICON_LC_PLUS "  Place an engine node" : ICON_LC_PLUS "  Place a node"), ImVec2(-FLT_MIN, 0))) s.placing = !s.placing;
		uianchor::SetItem ("shape.node.place");
		if (s.nodeKind == "engine")
			Note ("An engine node on the surface: an engine of its size hangs from it by its top, pushing along the surface's normal into the hull. "
				"Click in the 3D corner or a flat view (Section: on the end nearer the picked section - the aft section for an aft bulkhead).");
		else Note ("A mount node anywhere on the surface: gear and fittings snap to it as to any node. Click in the 3D corner or a flat view "
			"(Section: on the end nearer the picked section). Engines need an engine node.");
	}

	// the ends (point, flat, open, a kit ring)
	bool Ends (json &P)
	{
		bool apply = false;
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
		return apply;
	}

	// [shapeops19] a points section: its station, raise, size, the picked point, sharp or smooth; the helpers
	void PointsSection (json &P)
	{
		State &s = S();
		int n = (int)P["sections"].size ();
		json &sec = P["sections"][s.sec];
		const bool mirror = Mirrored (P), fitted = FittedSection (P, s.sec);
		bool apply = false;
		apply |= Two ("Station [m]", sec, "at", "Raise [m]", sec, "raise", 0.01, -1e3, 1e3, "%.2f m");
		double w0, h0;
		Extent (sec, mirror, w0, h0);
		if (!fitted) {
			json g{ { "width", w0 }, { "height", h0 } };
			bool d = Two ("Width [m]", g, "width", "Height [m]", g, "height", 0.005, 0.01, 50, "%.3f m");
			double sx = Num (g, "width") / std::max (w0, 1e-6), sy = Num (g, "height") / std::max (h0, 1e-6);
			if (sx != 1 || sy != 1) { ScaleSection (sec, sx, sy); s.liveValid = true; }
			apply |= d;
		} else Note ("Fitted to a kit ring: its points sit on the ring's circle.");
		// the picked point
		if (s.selPoints.size () == 1 && s.selPoints[0].is_number_integer () && !fitted) {
			int k = s.selPoints[0].get<int> ();
			if (k >= 0 && k < (int)sec["points"].size ()) {
				ui::SectionHeader (("Point " + std::to_string (k + 1)).c_str ());
				json &pt = sec["points"][k];
				apply |= Two ("Across [m]", pt, "x", "Up [m]", pt, "y", 0.005, -50, 50, "%.3f m");
				if (mirror && (k == 0 || k + 1 == (int)sec["points"].size ())) pt["x"] = 0.0;
				static const char *sm[] = { "Smooth", "Sharp (chine)" };
				bool sharp = pt.contains ("sharp") && ((pt["sharp"].is_boolean () && pt["sharp"].get<bool> ()) || (pt["sharp"].is_number () && pt["sharp"].get<double> () >= 0.5));
				int v = sharp ? 1 : 0;
				ImGui::Dummy (ImVec2(0, ui::Px (2)));
				if (ui::Segmented ("##shsharp", sm, 2, &v) && (v == 1) != sharp) { json p = P; if (ToggleSharp (p, k)) Apply (p); return; }
				uianchor::SetItem ("shape.point.sharp");
			}
		} else if (!fitted) Note ("Pick a point in the Section pane (Box: several) to move it; S makes it sharp, Delete removes it from every section.");
		ui::SectionHeader ("Sections");
		ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(ui::Px (4), ui::Px (4)));
		float b3 = (ImGui::GetContentRegionAvail ().x - 2 * ui::Px (4)) / 3;
		if (ui::SecondaryButton (ICON_LC_COPY " Copy", ImVec2(b3, 0)) && CopyOutline (P, s.sec, s.clip)) H().status = "Outline copied: Paste on another section", H().statusError = false, H().statusT = 0;
		uianchor::SetItem ("shape.sec.copy");
		ImGui::SameLine ();
		ImGui::BeginDisabled (s.clip.is_null ());
		if (ui::SecondaryButton (ICON_LC_CLIPBOARD_PASTE " Paste", ImVec2(b3, 0))) { json p = P; if (PasteOutline (p, s.sec, s.clip)) Apply (p); else H().status = "Not pasted: another number of points, or the outline would cross itself", H().statusError = true, H().statusT = 0; }
		ImGui::EndDisabled ();
		uianchor::SetItem ("shape.sec.paste");
		ImGui::SameLine ();
		bool between = s.sec > 0 && s.sec + 1 < n;
		ImGui::BeginDisabled (!between);
		std::string blend = between ? ICON_LC_BLEND " Blend " + std::to_string (s.sec) + "-" + std::to_string (s.sec + 2) : std::string (ICON_LC_BLEND " Blend");
		if (ui::SecondaryButton (blend.c_str (), ImVec2(b3, 0))) { json p = P; if (BlendSections (p, s.sec - 1, s.sec + 1)) Apply (p); }
		ImGui::EndDisabled ();
		uianchor::SetItem ("shape.sec.blend");
		if (s.sec > 0 && ui::SecondaryButton ("Same as the one before", ImVec2(-FLT_MIN, 0))) {
			json p = P, clip;
			if (CopyOutline (p, s.sec - 1, clip) && PasteOutline (p, s.sec, clip)) Apply (p);
		}
		// an end section: the outline of the part it meets there
		if ((s.sec == 0 || s.sec == n - 1) && !fitted) {
			std::vector<std::array<double, 2>> nb;
			std::string who;
			bool have = panes::NeighbourOutline (nb, who);
			ImGui::BeginDisabled (!have);
			if (ui::SecondaryButton ((std::string (ICON_LC_LINK " Match to neighbour") + (have ? " (" + who + ")" : "")).c_str (), ImVec2(-FLT_MIN, 0))) {
				json p = P;
				if (MatchNeighbour (p, s.sec, nb)) Apply (p);
				else H().status = "Not matched: its outline is not round its centre", H().statusError = true, H().statusT = 0;
			}
			ImGui::EndDisabled ();
			uianchor::SetItem ("shape.sec.match");
		}
		ImGui::PopStyleVar ();
		apply |= Ends (P);
		if (apply) Apply (P);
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
			const bool pts = IsPoints (P); // [shapeops19]
			double w0 = Num (mid, "width"), h0 = Num (mid, "upper") + Num (mid, "lower"), l0 = Num (P["sections"].back (), "at") - Num (P["sections"].front (), "at");
			if (pts) Extent (mid, Mirrored (P), w0, h0);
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
					if (pts) { ScaleSection (q, sw, sh); continue; }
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
			double qw = Num (q, "width"), qh = Num (q, "upper") + Num (q, "lower");
			if (IsPoints (P)) Extent (q, Mirrored (P), qw, qh); // [shapeops19]
			snprintf (det, sizeof (det), "at %.2f  %.2f x %.2f", Num (q, "at"), qw, qh);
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
		if (IsPoints (P)) { PointsSection (P); return; } // [shapeops19]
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
		apply |= Ends (P);
		if (apply) Apply (P);
	}

	void PlanformTab (json &P)
	{
		State &s = S();
		int np = (int)P["panels"].size ();
		s.sec = std::max (0, std::min (s.sec, np - 1));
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
		const bool insetTyped = Field ("Sunk into the hull [m]", P, "inset", 0.005, 0, 2, "%.2f m", 0.15); // [r19] (task 5.2 fix2: the author's)
		apply |= insetTyped;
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
		if (apply) Apply (P, insetTyped);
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

namespace {
	// [refimg19] the reference images: a view's image picked (a path, or from the list of its folder), loaded, scaled by
	// two points clicked on it and the metres between them, made fainter or not, removed
	void RefSection ()
	{
		State &s = S();
		static const char *views[3] = { "Side", "Top", "Front" }, *keys[3] = { "side", "top", "front" };
		ui::SectionHeader ("Reference images");
		ui::Segmented ("##refview", views, 3, &s.refPane);
		{
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			for (int i = 0; i < 3; i++) uianchor::Set ((std::string ("shape.ref.view.") + keys[i]).c_str (), a.x + (b.x - a.x) * (i + 0.5f) / 3, (a.y + b.y) * 0.5f);
		}
		const std::string view = keys[std::clamp (s.refPane, 0, 2)];
		const json *refs = refimg::Entries (H().doc.def.extra);
		const json *e = refs && refs->contains (view) ? &(*refs)[view] : nullptr;
		// the path: typed, or picked from its folder's images
		char buf[512];
		snprintf (buf, sizeof (buf), "%s", s.refPath.c_str ());
		Label ("Image (PNG or JPG)");
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::InputText ("##refpath", buf, sizeof (buf))) s.refPath = buf;
		uianchor::SetItem ("shape.ref.path");
		{
			namespace fs = std::filesystem;
			std::error_code ec;
			fs::path dir = s.refPath.empty () ? fs::path (H().doc.Dir ()) : fs::path (s.refPath);
			if (!fs::is_directory (dir, ec)) dir = dir.parent_path ();
			if (dir.empty ()) dir = ".";
			std::vector<std::pair<std::string, bool>> list;   // (name, a folder)
			if (fs::is_directory (dir, ec))
				for (const auto &de : fs::directory_iterator (dir, ec)) {
					std::string n = de.path ().filename ().string (), x = de.path ().extension ().string ();
					for (char &c : x) c = (char)std::tolower ((unsigned char)c);
					bool folder = de.is_directory (ec);
					if (n.empty () || n[0] == '.') continue;
					if (folder || x == ".png" || x == ".jpg" || x == ".jpeg") list.push_back ({ n, folder });
					if (list.size () > 200) break;
				}
			std::sort (list.begin (), list.end (), [](const auto &a, const auto &b) { return a.second != b.second ? a.second : a.first < b.first; });
			ImGui::BeginChild ("##reflist", ImVec2 (0, ui::Px (110)), ImGuiChildFlags_Borders);
			if (ImGui::Selectable (ICON_LC_FOLDER_UP "  ..")) s.refPath = (dir.parent_path ()).string () + "/";
			for (const auto &it : list) {
				std::string label = std::string (it.second ? ICON_LC_FOLDER "  " : ICON_LC_IMAGE "  ") + it.first;
				if (ImGui::Selectable (label.c_str ())) s.refPath = (dir / it.first).string () + (it.second ? "/" : "");
			}
			ImGui::EndChild ();
		}
		float bw = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) / 2;
		if (ui::SecondaryButton ((std::string (ICON_LC_IMAGE_UP "  Load under ") + views[std::clamp (s.refPane, 0, 2)]).c_str (), ImVec2 (bw, 0))) {
			std::string note, kind;
			int w = 0, h = 0;
			std::string path = std::filesystem::absolute (std::filesystem::path (s.refPath)).lexically_normal ().string ();
			if (refimg::Load (path, note) && refimg::Header (path, kind, w, h, note)) {
				EditRef (view, [&](json &x) {
					x = json{ { "file", path }, { "opacity", x.is_object () ? x.value ("opacity", 0.5) : 0.5 } };
					panes::RefPlace (s.refPane, w, h, x);
				});
				s.refCalib = 0;
				H().status = "Reference image under " + std::string (views[s.refPane]) + ": " + std::filesystem::path (path).filename ().string () + " (scale it by two points)", H().statusError = false, H().statusT = 0;
			} else H().status = note, H().statusError = true, H().statusT = 0;
		}
		uianchor::SetItem ("shape.ref.load");
		ImGui::SameLine ();
		ImGui::BeginDisabled (!e);
		if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove", ImVec2 (bw, 0))) { EditRef (view, [](json &x) { x = json (); }); s.refCalib = 0; e = nullptr; }
		uianchor::SetItem ("shape.ref.remove");
		ImGui::EndDisabled ();
		if (!e) return;
		// how faint; the scale
		std::string file = e->value ("file", std::string ());
		ui::TextDim ("%s   %.4f m a pixel", std::filesystem::path (file).filename ().string ().c_str (), refimg::MetresPerPixel (*e));
		static float op = 0.5f;
		if (!ImGui::IsAnyItemActive ()) op = (float)e->value ("opacity", 0.5);
		Label ("Opacity");
		ImGui::SetNextItemWidth (-FLT_MIN);
		ImGui::SliderFloat ("##refop", &op, 0.05f, 1.0f, "%.2f");
		uianchor::SetItem ("shape.ref.opacity");
		if (ImGui::IsItemDeactivatedAfterEdit ()) { float v = op; EditRef (view, [v](json &x) { x["opacity"] = std::round (v * 100) / 100.0; }); }
		if (s.refCalib == 0 || s.refCalib > 3) {
			if (ui::SecondaryButton (ICON_LC_RULER "  Scale: click two points on it", ImVec2 (-FLT_MIN, 0))) {
				s.refCalib = 1;
				H().status = "Click the first point on the image (in " + std::string (views[s.refPane]) + ")", H().statusError = false, H().statusT = 0;
			}
			uianchor::SetItem ("shape.ref.scale");
		} else if (s.refCalib < 3) {
			ui::TextDim ("Click the %s point on the image in %s (Esc: no)", s.refCalib == 1 ? "first" : "second", views[s.refPane]);
			if (ImGui::IsKeyPressed (ImGuiKey_Escape, false)) s.refCalib = 0;
		} else {
			Label ("Metres between the two points");
			ImGui::SetNextItemWidth (bw);
			ImGui::InputDouble ("##refm", &s.refMetres, 0.1, 1.0, "%.2f");
			uianchor::SetItem ("shape.ref.metres");
			ImGui::SameLine ();
			if (ui::PrimaryButton ("Set the scale", ImVec2 (bw, 0))) {
				double m = s.refMetres;
				ImVec2 A = s.refA, B = s.refB;
				bool ok = false;
				EditRef (view, [&](json &x) {
					// (point A stays where it was clicked: the image scales about it)
					double mpp = refimg::MetresPerPixel (x);
					if (mpp <= 0 || !x.contains ("at")) return;
					double au = x["a"][0].get<double> (), av = x["a"][1].get<double> ();
					double atA = x["at"][0].get<double> () - (A.x - au) * mpp, atB = x["at"][1].get<double> () - (A.y - av) * mpp;
					if ((ok = refimg::Calibrate (x, A, B, m))) x["at"] = json::array ({ atA, atB });
				});
				s.refCalib = 0;
				H().status = ok ? "Scaled: " + std::to_string (m).substr (0, 5) + " m between the two points" : "Not scaled: the points too close, or no distance", H().statusError = !ok, H().statusT = 0;
			}
			uianchor::SetItem ("shape.ref.set");
		}
	}
}

void DrawPanel ()
{
	State &s = S();
	vdef::VesselDef &d = H().doc.def;
	const vdef::Part *p = d.FindPart (s.part);
	if (!p) { Leave (); return; }
	std::string kind = Kind ();
	if (!ImGui::IsAnyItemActive () && s.handle < 0 && !s.dragging) s.liveValid = false;   // (the parameters as they stand)
	json &P = Params ();
	// the breadcrumb and the way back
	ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
	ImGui::Text ("%s  SHAPING  %s", ICON_LC_PENCIL_RULER, s.part.c_str ()); // ([shapeops19] the breadcrumb is in the top bar now)
	ImGui::PopStyleColor ();
	ui::PopFont ();
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
	static const std::map<std::string, const char *> titles = { { "loft", "Fuselage" }, { "panel", "Wing or tail" }, { "revolution", "Body of revolution" }, { "fairing", "Fairing" }, { "plate", "Plate or beam" } };
	ImGui::TextUnformatted (titles.count (kind) ? titles.at (kind) : "Shape");
	ui::PopFont ();
	{ // what it is made of
		std::string what = kind == "loft" && P.contains ("sections") ? std::to_string (P["sections"].size ()) + " sections"
			: kind == "panel" && P.contains ("panels") ? std::to_string (P["panels"].size ()) + (P["panels"].size () == 1 ? " panel" : " panels") : std::string ();
		if (kind == "panel" && P.value ("hand", std::string ()) == "left") what += ", left hand";
		ui::TextDim ("%s%s%zu hulls", what.c_str (), what.empty () ? "" : "  \xc2\xb7  ", p->hulls.size ());
	}
	partsaero::Balance b = partsaero::Check (d);
	{ // [panes19] the checks kept in view (design 19, 7.5): the part's mass, volume and tank, the ship's balance
		auto t = [](double kg) { char x[32]; if (kg >= 1000) snprintf (x, sizeof (x), "%.2f t", kg / 1000); else snprintf (x, sizeof (x), "%.0f kg", kg); return std::string (x); };
		json applied = vdef::DataOf (d, *p).extra.value ("kit", json::object ()).value ("params", json::object ());
		double vol = kit::ShapeVolumeBetween (kind, applied, -1e6, 1e6), tank = kit::ShapeTankMass (d, Cat (), s.part);
		char v[32];
		if (vol > 0) snprintf (v, sizeof (v), "%.1f m\xc2\xb3", vol); else snprintf (v, sizeof (v), "-");
		// (the balance margin, as a share of the mean chord, coloured by its state; in words below)
		std::string bal = !b.valid ? std::string ("-") : (b.share < 0 ? "-" : "") + std::to_string ((int)std::lround (std::fabs (b.share) * 100)) + " %";
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		if (ImGui::BeginTable ("##shchecks", 4, ImGuiTableFlags_SizingStretchSame)) {
			const char *lab[4] = { "Mass", "Volume", "Tank", "Balance" };
			std::string val[4] = { t (p->mass), v, tank > 0 ? t (tank) : std::string ("none"), bal };
			ImGui::TableNextRow ();
			for (int i = 0; i < 4; i++) {
				ImGui::TableNextColumn ();
				ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL - 1.5f);
				ui::TextDim ("%s", lab[i]);
				ui::PopFont ();
			}
			ImGui::TableNextRow ();
			for (int i = 0; i < 4; i++) {
				ImGui::TableNextColumn ();
				ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
				ui::Colour c = i < 3 || !b.valid ? ui::TEXT : b.state == "balanced" ? ui::SUCCESS : b.state == "marginal" ? ui::CAUTION : ui::WARNING;
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
				ImGui::TextUnformatted (val[i].c_str ());
				ImGui::PopStyleColor ();
				ui::PopFont ();
			}
			ImGui::EndTable ();
		}
		uianchor::SetItem ("shape.checks");
	}
	if (ui::PrimaryButton (ICON_LC_CHECK "  Done shaping", ImVec2(-FLT_MIN, 0))) { Done (); return; } // ([shapeops19] the soft radius kept)
	uianchor::SetItem ("shape.done");
	if (s.refOpen) RefSection (); // [refimg19]
	// the ship's balance ("From the parts") in words, with its button
	{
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
