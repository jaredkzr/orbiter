// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [build] Creator mode: the Build workbench's panels (Build.h) - the bin
// with the parts' pictures and its assembly tree (left), the part in
// hand or the selected part's inspector at both levels (right).
// =======================================================================

#include "Build.h"
#include "GuideUI.h" // [guided]
#include "ShapeEdit.h" // [shape-edit]
#include "ShapePanes.h" // [panes19]
#include "ShapeGen.h" // [shape-edit]
#include "KitSession.h"
#include "Calc.h" // [r19]
#include "Orbiter.h"
#include "GraphicsAPI.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <set>

extern Orbiter *g_pOrbiter;

namespace creator {
namespace build {

namespace {
	using json = nlohmann::ordered_json;
	const kit::Catalogue &Cat () { return kit::Installed (); }

	std::string Fmt (const char *f, double v) { char b[96]; snprintf (b, sizeof(b), f, v); return b; }
	std::string Mass (double kg) { return kg >= 1000 ? Fmt ("%.2f t", kg / 1000) : Fmt ("%.0f kg", kg); }
	std::string Force (double n) { return n >= 1e6 ? Fmt ("%.2f MN", n / 1e6) : n >= 1e3 ? Fmt ("%.0f kN", n / 1e3) : Fmt ("%.0f N", n); }
	std::string Lower (std::string s) { for (char &c : s) c = (char)std::tolower ((unsigned char)c); return s; }

	// [impl15] the panels' json reads: a key missing, or of another type, gives the default (json's
	// value () throws on a non-object or a mistyped value, and a const [] on a missing key is undefined)
	const json &JObj (const json &j, const char *k)
	{
		static const json none = json::object ();
		if (!j.is_object ()) return none;
		auto it = j.find (k);
		return it != j.end () && it->is_object () ? *it : none;
	}
	const json &JArr (const json &j, const char *k)
	{
		static const json none = json::array ();
		if (!j.is_object ()) return none;
		auto it = j.find (k);
		return it != j.end () && it->is_array () ? *it : none;
	}
	std::string JStr (const json &j, const char *k, const std::string &def = std::string ())
	{
		if (!j.is_object ()) return def;
		auto it = j.find (k);
		return it != j.end () && it->is_string () ? it->get<std::string> () : def;
	}
	double JNum (const json &j, const char *k, double def)
	{
		if (!j.is_object ()) return def;
		auto it = j.find (k);
		return it != j.end () && it->is_number () ? it->get<double> () : def;
	}
	bool JBool (const json &j, const char *k, bool def)
	{
		if (!j.is_object ()) return def;
		auto it = j.find (k);
		return it != j.end () && it->is_boolean () ? it->get<bool> () : def;
	}
	const json &Kit (const vdef::Part &p) { return JObj (p.extra, "kit"); }

	// ---- the pictures (Parts/<Kit>/pictures/*.jpg), through the graphics client ----
	struct Pic { SURFHANDLE s = nullptr; DWORD w = 0, h = 0; };
	std::map<std::string, Pic> &Pics () { static std::map<std::string, Pic> p; return p; }
	ImTextureID Picture (const std::string &path)
	{
		auto *gc = g_pOrbiter ? g_pOrbiter->GetGraphicsClient () : nullptr;
		if (!gc || path.empty ()) return ImTextureID ();
		auto &m = Pics ();
		auto it = m.find (path);
		if (it == m.end ()) {
			Pic p;
			std::error_code ec;
			if (std::filesystem::exists (path, ec)) {
				p.s = gc->clbkLoadSurface (path.c_str(), OAPISURFACE_TEXTURE, true);
				if (p.s) gc->clbkGetSurfaceSize (p.s, &p.w, &p.h);
			}
			it = m.emplace (path, p).first;
		}
		return it->second.s ? (ImTextureID)gc->clbkImGuiSurfaceTexture (it->second.s) : ImTextureID ();
	}
	std::string PicturePath (const kit::Type &t, const json &e)
	{
		std::string p = JStr (e, "picture");
		return p.empty () ? std::string () : "Parts/" + t.kit + "/pictures/" + p;
	}

	bool BeginArea (const char *id, ImVec2 pos, ImVec2 size, float alpha = 0.96f)
	{
		ImGui::SetNextWindowPos (pos);
		ImGui::SetNextWindowSize (size);
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, alpha));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor (2);
		return r;
	}
	void FieldLabel (const char *text, const char *right = nullptr, ui::Colour rc = ui::TEXT_FAINT)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		if (right) {
			ImGui::SameLine (ImGui::GetContentRegionMax().x - ImGui::CalcTextSize (right).x);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (rc));
			ImGui::TextUnformatted (right);
			ImGui::PopStyleColor ();
		}
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Header (const char *icon, const char *text)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", icon, text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Mono (const std::string &t, ui::Colour c = ui::TEXT, float size = ui::SIZE_SMALL)
	{
		ui::PushFont (ui::GetFonts().mono, size);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
		ImGui::TextUnformatted (t.c_str());
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Note (const std::string &t)
	{
		ImGui::PushTextWrapPos (0);
		ui::PushFont (ui::GetFonts().body, ui::SIZE_SMALL);
		ui::TextDim ("%s", t.c_str());
		ui::PopFont ();
		ImGui::PopTextWrapPos ();
	}
	// a chip (a category): rounded, filled when on
	bool Chip (const char *label, bool on)
	{
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (14));
		ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (10), ui::Px (4)));
		ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::Col (ui::ACCENT, 0.20f) : ui::Col (ui::RAISED, 0.6f));
		ImGui::PushStyleColor (ImGuiCol_ButtonHovered, on ? ui::Col (ui::ACCENT, 0.28f) : ui::Col (ui::RAISED_HOVER));
		ImGui::PushStyleColor (ImGuiCol_ButtonActive, ui::Col (ui::ACCENT, 0.34f));
		ImGui::PushStyleColor (ImGuiCol_Text, on ? ui::Col (ui::ACCENT) : ui::Col (ui::TEXT_DIM));
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		bool r = ImGui::Button (label);
		ui::PopFont ();
		ImGui::PopStyleColor (4);
		ImGui::PopStyleVar (2);
		return r;
	}
	const char *IconOf (const std::string &category)
	{
		std::string c = Lower (category);
		if (c == "command") return ICON_LC_USER;
		if (c == "tanks") return ICON_LC_CYLINDER;
		if (c == "engines") return ICON_LC_FLAME;
		if (c == "thrusters") return ICON_LC_WIND;
		if (c == "structure") return ICON_LC_LINK;
		if (c == "aero") return ICON_LC_PLANE;
		if (c == "ground") return ICON_LC_FOOTPRINTS;
		if (c == "utility") return ICON_LC_WRENCH; // [layout19] (the strip tells the categories by their icons)
		if (c == "shapes") return ICON_LC_SHAPES;
		if (c == "airframe") return ICON_LC_PLANE_TAKEOFF; // [r19] (task 5.1: the airframe templates)
		return ICON_LC_BOX;
	}
	// [m2a] an engine's throttle range and a solid's burn, in words ("" not an engine)
	std::string EngineNote (const kit::Type &t, const std::string &size)
	{
		const kit::Size *z = t.FindSize (size);
		if (z && z->burn > 0) return Fmt ("Burns %.0f s once lit: a solid cannot be throttled or shut down.", z->burn);
		if (t.family.empty ()) return std::string ();
		std::string s = Fmt ("Throttles from %.0f to ", t.throttleMin * 100) + Fmt ("%.0f %%", t.throttleMax * 100);
		if (t.throttleMin > 0) s += Fmt (": lit, it runs at %.0f %% at least.", t.throttleMin * 100); else s += ".";
		if (t.fictional) s += " Fictional: no such engine exists.";
		return s;
	}

	// a part type's short spec for its tile (its first size)
	std::string Spec (const kit::Type &t)
	{
		json e = Cat ().Entry (t, t.sizes.front ().id);
		std::string s;
		if (e.contains ("thrust") && e["thrust"].is_number ()) {
			s = Force (e["thrust"].get<double> ());
			if (t.sizes.front ().burn > 0) s += Fmt (", %.0f s", t.sizes.front ().burn); // [m2a] (a solid's burn)
		} else if (e.contains ("mass") && e["mass"].is_number ()) s = Mass (e["mass"].get<double> ());
		if (t.sizes.size () > 1) s += (s.empty () ? "" : "   ") + std::to_string (t.sizes.size ()) + " sizes";
		else if (t.sizes.front ().diameter > 0) s += (s.empty () ? "" : "   ") + Fmt ("%.1f m", t.sizes.front ().diameter);
		return s;
	}

	// ---- the bin -------------------------------------------------------------------

	// the bin's order of categories (others after them, by name)
	int CatRank (const std::string &c)
	{
		static const char *order[] = { "command", "tanks", "engines", "thrusters", "structure", "aero", "ground", "utility" };
		std::string l = Lower (c);
		if (l == "airframe" && guide::Spaceplane (H().doc.def)) return -1; // [r19] a spaceplane's bin: the Airframe group first (design 19, 7.6)
		for (int i = 0; i < 8; i++) if (l == order[i]) return i;
		return 8;
	}
	std::vector<const kit::Type *> Sorted ()
	{
		std::vector<const kit::Type *> v;
		for (const kit::Type &t : Cat ().Types ()) v.push_back (&t);
		std::stable_sort (v.begin (), v.end (), [](const kit::Type *a, const kit::Type *b) {
			int ra = CatRank (a->category), rb = CatRank (b->category);
			if (ra != rb) return ra < rb;
			if (a->category != b->category) return a->category < b->category;
			return a->title < b->title;
		});
		return v;
	}
	// Guided: the category the guide is at (a crew place, then tanks, then engines, then all)
	std::string GuideCategory ()
	{
		const vdef::VesselDef &d = H().doc.def;
		if (guide::Spaceplane (d)) { // [r19] a spaceplane's: the step to do now's group (the airframe, then engines, then gear)
			std::vector<guide::Step> st = guideui::Steps ();
			int c = guide::Current (st);
			const std::string id = c >= 0 ? st[c].id : std::string ();
			const char *want = id == "plane.fuselage" || id == "plane.wings" || id == "plane.tail" ? "airframe"
				: id == "plane.engines" ? "engines" : id == "plane.gear" ? "ground" : nullptr;
			if (want) for (const kit::Type &t : Cat ().Types ()) if (Lower (t.category) == want) return t.category;
			return std::string ();
		}
		bool has[3] = { false, false, false };
		for (const vdef::Part &p : d.parts)
			if (const kit::Type *t = Cat ().Find (kit::KitType (d, p.id))) {
				int r = CatRank (t->category);
				if (r >= 0 && r < 3) has[r] = true;
			}
		static const char *names[3] = { "command", "tanks", "engines" };
		for (int i = 0; i < 3; i++)
			if (!has[i])
				for (const kit::Type &t : Cat ().Types ()) if (Lower (t.category) == names[i]) return t.category;
		return std::string ();
	}

	void DrawTiles ()
	{
		State &s = S();
		const ui::Fonts &f = ui::GetFonts ();
		if (!stages::Full () && s.catAuto && !s.inHand) s.category = GuideCategory ();
		// [impl18] a tile is picked by a press and release on it, when it was already under the mouse the frame
		// before the press (a press alone took whatever tile had just moved under the mouse - the bin
		// changes as the guide moves on, an undo moves it back: a lander cabin for a tank)
		static std::string prevHover, curHover, pressedOn;
		// the categories, in the bin's order
		std::vector<std::string> cats;
		for (const kit::Type *t : Sorted ()) if (std::find (cats.begin (), cats.end (), t->category) == cats.end ()) cats.push_back (t->category);
		{ // [accfixD] fix 1 (the field's middle: the item last drawn is its clear button once it holds text - a click "on the field"
			// cleared it, and what was typed next went nowhere)
			const ImVec2 p0 = ImGui::GetCursorScreenPos ();
			uianchor::Set ("build.search", p0.x + 0.5f * ImGui::GetContentRegionAvail ().x, p0.y + 0.5f * ImGui::GetFrameHeight ());
		}
		ui::SearchField ("##bsearch", "Search parts", s.search, sizeof(s.search));
		(void)cats; // [layout19] (the categories are the strip's icons now: build.cat.<category>)
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		Note ("Drag a part into the view, or click it to hold it, then click a node, a hull or where its ghost shows."); // [impl16] (not only in a tooltip); [r19]
		std::string flt = Lower (s.search);
		// [accfixD] (a scroll of its own per group, and for a search: the tester's wrong card after a group was looked at)
		ImGui::BeginChild ((std::string ("##btiles.") + (flt.empty () ? s.category : std::string ("?search"))).c_str (), ImVec2(0, 0), ImGuiChildFlags_None);
		float sp = ImGui::GetStyle().ItemSpacing.x;
		float tw = (ImGui::GetContentRegionAvail().x - sp) * 0.5f, th = tw + ui::Px (46);
		int col = 0;
		std::string lastCat;
		bool any = false;
		for (const kit::Type *tp : Sorted ()) {
			const kit::Type &t = *tp;
			if (!s.category.empty () && t.category != s.category) continue;
			if (!flt.empty () && Lower (t.title).find (flt) == std::string::npos && Lower (t.category).find (flt) == std::string::npos
				&& Lower (t.id).find (flt) == std::string::npos) continue;
			any = true;
			if (t.category != lastCat) { // (a header per category)
				if (col) ImGui::NewLine ();
				col = 0;
				lastCat = t.category;
				ui::SectionHeader (t.category.c_str());
			}
			if (col) ImGui::SameLine ();
			ImGui::PushID (t.Key ().c_str());
			ImVec2 p0 = ImGui::GetCursorScreenPos ();
			bool clicked = ImGui::InvisibleButton ("##tile", ImVec2(tw, th));
			bool hov = ImGui::IsItemHovered ();
			bool held = s.inHand && s.hand.type == t.Key ();
			if (hov) curHover = t.Key ();
			if (ImGui::IsItemActivated ()) pressedOn = prevHover == t.Key () ? t.Key () : std::string (); // [impl18]
			// [r19] a click holds it (placed by a click in the view); a drag from the tile into the view places it on
			// release (Build.cpp: over a panel, put back)
			bool dragged = ImGui::GetIO ().MouseDragMaxDistanceSqr[0] > ui::Px (6) * ui::Px (6);
			if (clicked && pressedOn == t.Key () && !dragged) Pick (t.Key (), true);
			if (ImGui::IsItemActive () && ImGui::IsMouseDragging (ImGuiMouseButton_Left, ui::Px (6)) && !s.dragging && !s.dragCancelled && pressedOn == t.Key ()) {
				Pick (t.Key (), true);
				s.dragging = s.inHand;
			}
			uianchor::SetItem (("build.tile." + t.Key ()).c_str());
			if (hov) {
				std::string tip = t.title + " (" + t.kit + " kit, version " + std::to_string (t.version) + ")\nSizes:";
				for (const kit::Size &z : t.sizes) tip += "  " + z.title;
				tip += kit::SurfaceMounted (t, Cat ().Entry (t, t.sizes.front ().id)) ? "\nDrag it onto a hull, or click: in hand, then click on a hull" : "\nDrag it onto a node, or click: in hand, then click a node or where its ghost shows";
				if (kit::IsHollow (t)) tip += "\nAn interstage adapter goes on the engine: on the node the engine hangs from, the engine inside it"; // [impl18]
				ImGui::SetTooltip ("%s", tip.c_str());
			}
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			ImVec2 p1 (p0.x + tw, p0.y + th);
			dl->AddRectFilled (p0, p1, ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, 0.8f), ui::Px (8));
			if (held) dl->AddRect (p0, p1, ui::Col32 (ui::ACCENT), ui::Px (8), 0, 1.5f);
			// the picture (square, at the top)
			json e = Cat ().Entry (t, t.sizes.front ().id);
			ImTextureID img = Picture (PicturePath (t, e));
			float pad = ui::Px (6), ps = tw - 2 * pad;
			ImVec2 q0 (p0.x + pad, p0.y + pad), q1 (q0.x + ps, q0.y + ps);
			if (img) dl->AddImageRounded (ImTextureRef(img), q0, q1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, ui::Px (6));
			else {
				ui::PushFont (f.medium, ui::SIZE_DISPLAY);
				const char *ic = IconOf (t.category);
				ImVec2 is = ImGui::CalcTextSize (ic);
				dl->AddText (ImVec2((q0.x + q1.x - is.x) * 0.5f, (q0.y + q1.y - is.y) * 0.5f), ui::Col32 (ui::TEXT_FAINT), ic);
				ui::PopFont ();
			}
			bool fictional = false;
			{
				json fam = Cat ().Family (t, e);
				fictional = JBool (fam, "fictional", false);
			}
			if (fictional) {
				ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
				dl->AddText (ImVec2(q0.x + ui::Px (6), q0.y + ui::Px (4)), ui::Col32 (ui::CAUTION), "Fictional");
				ui::PopFont ();
			}
			ui::PushFont (f.strong, ui::SIZE_SMALL);
			ImGui::PushClipRect (p0, p1, true);
			dl->AddText (ImVec2(p0.x + ui::Px (10), q1.y + ui::Px (6)), ui::Col32 (ui::TEXT), t.title.c_str());
			ImGui::PopClipRect ();
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL - 2);
			dl->AddText (ImVec2(p0.x + ui::Px (10), q1.y + ui::Px (26)), ui::Col32 (ui::TEXT_DIM), Spec (t).c_str());
			ui::PopFont ();
			ImGui::PopID ();
			col = (col + 1) % 2;
		}
		if (!any) ui::TextDim (Cat ().Empty () ? "No parts kit is installed (Parts/)." : "No part matches.");
		ui::ScrollFade ();
		prevHover = curHover, curHover.clear (); // [impl18]
		ImGui::EndChild ();
	}

	// ---- the assembly tree -----------------------------------------------------------

	void DrawTree ()
	{
		State &s = S();
		const vdef::VesselDef &d = H().doc.def;
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::Text ("%s: %zu PARTS", H().cls.c_str(), d.parts.size ());
		ImGui::PopStyleColor ();
		ui::PopFont ();
		ImGui::BeginChild ("##btree", ImVec2(0, -ui::Px (70)), ImGuiChildFlags_None);
		std::map<std::string, std::vector<const vdef::Part *>> kids;
		std::vector<const vdef::Part *> roots;
		for (const vdef::Part &p : d.parts) (p.parent.empty () || !d.FindPart (p.parent) ? roots : kids[p.parent]).push_back (&p);
		std::set<std::string> shown;
		std::function<void (const vdef::Part *, int)> row = [&](const vdef::Part *p, int depth) {
			if (shown.count (p->id)) return;
			std::vector<std::string> group = kit::SymGroup (d, p->id);
			for (const std::string &g : group) shown.insert (g);
			std::string type, size;
			type = kit::KitType (d, p->id, &size);
			const kit::Type *t = Cat ().Find (type);
			const vdef::Part &src = vdef::DataOf (d, *p);
			std::string label = std::string (depth * 2, ' ') + p->id + (group.size () > 1 ? "  x" + std::to_string (group.size ()) : std::string ());
			std::string detail = Mass (src.mass);
			ImGui::PushID (p->id.c_str());
			if (ui::ListRow ("##r", t ? IconOf (t->category) : ICON_LC_BOX, label.c_str(), detail.c_str(), s.sel == p->id)) s.sel = p->id, s.inHand = false;
			uianchor::SetItem (("build.tree." + p->id).c_str());
			if (ImGui::IsItemHovered ()) {
				std::string tip = (t ? t->title + ", " + (t->FindSize (size) ? t->FindSize (size)->title : size)
					: kit::IsShapePart (d, p->id) ? "A generated shape (" + JStr (Kit (src), "shape") + "): Edit shape in its inspector" // [shape-edit]
					: std::string ("Not a kit part"));
				if (!p->parent.empty ()) tip += "\nHangs from " + p->parent + (p->attachNode.empty () ? std::string (" (on its surface)") : ": " + p->attachNode);
				ImGui::SetTooltip ("%s", tip.c_str());
			}
			ImGui::PopID ();
			for (const std::string &g : group) {
				auto it = kids.find (g);
				if (it != kids.end ()) for (const vdef::Part *c : it->second) row (c, depth + 1);
			}
		};
		for (const vdef::Part *p : roots) row (p, 0);
		if (d.parts.empty ()) ui::TextDim ("No parts yet: pick one in Parts.");
		ui::ScrollFade ();
		ImGui::EndChild ();
		Note ("A part's children are under it; parts in symmetry are one row (x4). Select one to change it.");
	}

	// [layout19] a square icon button of a strip (a label under it when given); a dot: something to see
	bool StripButton (const char *anchor, const char *icon, const char *tip, bool on, bool dot = false)
	{
		const ui::Fonts &f = ui::GetFonts ();
		float bs = ui::Px (38);
		float pad = (ImGui::GetWindowWidth () - bs) * 0.5f;
		ImGui::SetCursorPosX (pad);
		ImVec2 p0 = ImGui::GetCursorScreenPos ();
		ImGui::PushID (anchor);
		bool r = ImGui::InvisibleButton ("##sb", ImVec2(bs, bs));
		ImGui::PopID ();
		uianchor::SetItem (anchor);
		bool hov = ImGui::IsItemHovered ();
		if (hov && tip) ImGui::SetTooltip ("%s", tip);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		ImVec2 p1 (p0.x + bs, p0.y + bs);
		if (on) dl->AddRectFilled (p0, p1, ui::Col32 (ui::ACCENT, 0.20f), ui::Px (8));
		else if (hov) dl->AddRectFilled (p0, p1, ui::Col32 (ui::RAISED_HOVER), ui::Px (8));
		if (on) dl->AddRectFilled (ImVec2(p0.x - ui::Px (6), p0.y + ui::Px (8)), ImVec2(p0.x - ui::Px (3), p1.y - ui::Px (8)), ui::Col32 (ui::ACCENT), ui::Px (2));
		ui::PushFont (f.medium, ui::SIZE_LARGE + 2);
		ImVec2 is = ImGui::CalcTextSize (icon);
		dl->AddText (ImVec2((p0.x + p1.x - is.x) * 0.5f, (p0.y + p1.y - is.y) * 0.5f), ui::Col32 (on ? ui::ACCENT : hov ? ui::TEXT : ui::TEXT_DIM), icon);
		ui::PopFont ();
		if (dot) dl->AddCircleFilled (ImVec2(p1.x - ui::Px (7), p0.y + ui::Px (7)), ui::Px (3.5f), ui::Col32 (ui::ACCENT), 12);
		return r;
	}
	bool BeginStrip (const char *id, float x, float y, float w, float h)
	{
		ImGui::SetNextWindowPos (ImVec2(x, y));
		ImGui::SetNextWindowSize (ImVec2(w, h));
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 0.94f));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(0, ui::Px (10)));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
		ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(0, ui::Px (4)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::PopStyleVar (4);
		ImGui::PopStyleColor (2);
		return r;
	}
	// the cards' places: the bin right of its strip, the inspector left of its strip; from under the
	// second bar to above the checks
	float CardsTop (const stages::Layout &l) { return l.top + l.slim + l.m; }
	float CardsBottom (const stages::Layout &l) { return l.ds.y - l.m - l.chkH - l.m; }
	constexpr float BIN_W = 318, INSP_W = 400;

	void DrawLeft (const stages::Layout &l)
	{
		State &s = S();
		// the strip: all the parts, the assembly tree, a category each; its foot folds or opens the cards.
		// ([layout19] the ids of the bin's old tabs and chips are the strip's: build.tab.parts,
		// build.tab.assembly, build.cat.<category>; a click opens the card there)
		float sx = l.m + stages::RailWidth (), sy = l.top + l.m, sw = l.lw - stages::RailWidth ();
		std::vector<std::string> cats;
		for (const kit::Type *t : Sorted ()) if (std::find (cats.begin (), cats.end (), t->category) == cats.end ()) cats.push_back (t->category);
		if (BeginStrip ("##bstrip", sx, sy, sw, l.ds.y - sy - l.m)) {
			// (Parts: the bin at its tiles, as its tab was; a second click shows all the categories)
			if (StripButton ("build.tab.parts", ICON_LC_BOX, "The parts (again: all of them)", s.binOpen && s.tab == 0 && s.category.empty ())) {
				if (s.binOpen && s.tab == 0) s.category.clear (), s.catAuto = false;
				s.binOpen = true, s.tab = 0;
			}
			if (StripButton ("build.tab.assembly", ICON_LC_LIST_TREE, "Assembly: the ship's parts", s.binOpen && s.tab == 1)) s.binOpen = true, s.tab = 1;
			ImGui::Dummy (ImVec2(0, ui::Px (2)));
			{
				ImVec2 c = ImGui::GetCursorScreenPos ();
				ImGui::GetWindowDrawList ()->AddLine (ImVec2(sx + ui::Px (12), c.y), ImVec2(sx + sw - ui::Px (12), c.y), ui::Col32 (ui::DIVIDER), 1.0f);
			}
			ImGui::Dummy (ImVec2(0, ui::Px (2)));
			for (const std::string &c : cats) {
				bool on = s.binOpen && s.tab == 0 && s.category == c;
				if (StripButton (("build.cat." + c).c_str (), IconOf (c), c.c_str (), on)) s.binOpen = true, s.tab = 0, s.category = c, s.catAuto = false;
			}
			ImGui::SetCursorPosY (ImGui::GetWindowHeight () - ui::Px (38) - ui::Px (10));
			if (StripButton ("build.fold", Folded () ? ICON_LC_PANEL_LEFT_OPEN : ICON_LC_PANEL_LEFT_CLOSE, Folded () ? "Open the panels (Tab)" : "Fold the panels (Tab)", false)) SetFolded (!Folded ());
		}
		ImGui::End ();
		if (!s.binOpen) return;
		// the card, floating over the view: its title, a search, the tiles (or the assembly tree)
		float x = sx + sw + ui::Px (8), y = CardsTop (l), w = ui::Px (BIN_W);
		if (!BeginArea ("##bbin", ImVec2(x, y), ImVec2(w, CardsBottom (l) - y), 0.92f)) { ImGui::End (); return; }
		if (s.tab == 0 && !stages::Full () && s.catAuto && !s.inHand) s.category = GuideCategory (); // (Guided: the guide's category)
		std::string title = s.tab == 1 ? std::string ("ASSEMBLY") : s.category.empty () ? std::string ("ALL PARTS") : Lower (s.category);
		if (s.tab == 0 && !s.category.empty ()) for (char &c : title) c = (char)std::toupper ((unsigned char)c);
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", s.tab == 1 ? ICON_LC_LIST_TREE : s.category.empty () ? ICON_LC_BOX : IconOf (s.category), title.c_str ());
		ImGui::PopStyleColor ();
		ui::PopFont ();
		uianchor::SetItem ("build.bin.title");
		ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (22));
		if (ui::IconButton (ICON_LC_X, "Fold the bin (Tab folds both)")) s.binOpen = false;
		uianchor::SetItem ("build.bin.close");
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		if (s.tab == 0) DrawTiles ();
		else DrawTree ();
		ImGui::End ();
	}

	void SizeRow (const kit::Type &t, const std::string &cur, const char *anchor, const std::function<void (const std::string &)> &set)
	{
		std::vector<const char *> labels;
		int sel = -1; // [accfixD] (none: a shape edited away from its template is none of them, and each can be picked)
		for (size_t i = 0; i < t.sizes.size (); i++) { labels.push_back (t.sizes[i].title.c_str()); if (t.sizes[i].id == cur) sel = (int)i; }
		if (labels.size () > 1 || sel < 0) {
			int was = sel;
			ui::Segmented ("##bsize", labels.data (), (int)labels.size (), &sel);
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			for (size_t i = 0; i < t.sizes.size (); i++)
				uianchor::Set ((std::string (anchor) + "." + t.sizes[i].id).c_str(), a.x + (b.x - a.x) * (i + 0.5f) / t.sizes.size (), (a.y + b.y) * 0.5f);
			if (sel != was && sel >= 0) set (t.sizes[sel].id);
		} else Mono (t.sizes.front ().title);
	}

	void DrawHand ()
	{
		State &s = S();
		const kit::Type *t = Cat ().Find (s.hand.type);
		if (!t) { s.inHand = false; return; }
		Header (ICON_LC_HAND, "PART IN HAND");
		ui::PushFont (ui::GetFonts().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted (t->title.c_str());
		ui::PopFont ();
		Note (t->category + ". From the " + t->kit + " kit.");
		if (std::string en = EngineNote (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size); !en.empty ()) Note (en); // [m2a]
		ui::SectionHeader ("Size");
		SizeRow (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, "build.hand.size", [&](const std::string &z) { s.hand.size = z; });
		if (t->looks.size () > 1) {
			ui::SectionHeader ("Look");
			std::vector<const char *> labels;
			int sel = 0;
			for (size_t i = 0; i < t->looks.size (); i++) { labels.push_back (t->looks[i].second.c_str()); if (t->looks[i].first == s.hand.look) sel = (int)i; }
			if (ui::Segmented ("##blook", labels.data (), (int)labels.size (), &sel)) s.hand.look = t->looks[sel].first;
		}
		ui::SectionHeader ("Placing it");
		FieldLabel ("Symmetry");
		if (ui::Segmented ("##bsym", SYM_LABELS, 6, &s.sym)) s.symAuto = false; // [r19] (chosen: as chosen)
		{ // (the segments' anchors: before the note below, which would be the last item)
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			for (int i = 0; i < 6; i++) uianchor::Set ((std::string ("build.sym.") + SYM_LABELS[i]).c_str(), a.x + (b.x - a.x) * (i + 0.5f) / 6, (a.y + b.y) * 0.5f);
		}
		if (s.symAuto && s.sym == 1 && kit::MirrorType (*t)) // [r19] (task 5.2: worded by the kinds MirrorType takes)
			Note (kit::ShapeKind (*t) == "panel" ? "A wing or tail: Mirror by itself off the centre plane (Single on it)."
				: "A canopy or nacelle: Mirror by itself off the centre plane (Single on it).");
		const nlohmann::ordered_json he = Cat ().Entry (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, s.hand.look); // [r19] (task 5.2)
		Note (kit::SurfaceMounted (*t, he) ? "It mounts on a surface: point at a hull (radial copies go round that part's axis), or at a free mount node."
			: "Every free node it fits is ringed; it snaps to the nearest within reach of the mouse. Elsewhere its ghost shows where it would go, with a dashed line to the node: a click places it. On a node of a symmetric set (x4 side decouplers) it goes on each of them."); // [impl16]; [r19]
		if (!s.candText.empty ()) {
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (s.candValid ? ui::ACCENT : ui::CAUTION));
			ImGui::PushTextWrapPos (0);
			ImGui::TextUnformatted (s.candText.c_str());
			ImGui::PopTextWrapPos ();
			ImGui::PopStyleColor ();
		}
		ImGui::Dummy (ImVec2(0, ui::Px (8)));
		Note (ICON_LC_MOUSE_POINTER_CLICK "  Click to place it.   [ ] its size,  R turns it 15 deg,  X cycles the symmetry,  Esc puts it back.");
		if (ui::SecondaryButton ("Put it back", ImVec2(-FLT_MIN, 0))) s.inHand = false;
		uianchor::SetItem ("build.hand.back");
	}

	// a value of a kit part: where it comes from
	const char *Source (const std::vector<std::string> &edited, const char *field) { return std::find (edited.begin (), edited.end (), field) != edited.end () ? "edited" : "kit"; }

	void DrawPart ()
	{
		State &s = S();
		Hangar &h = H();
		vdef::VesselDef &d = h.doc.def;
		if (MultiPanel ()) return; // [gizmo19] (several parts selected: how many, no part's fields)
		const vdef::Part *pp = d.FindPart (s.sel);
		if (!pp) { s.sel.clear (); return; }
		const vdef::Part &src = vdef::DataOf (d, *pp);
		// [impl15] an edit made here (a kit call, ForGroup, BackToKit) builds d's parts anew: pp, src
		// and mp then point at freed parts. Each edit ends this frame's drawing of the part (the
		// next frame draws it from the new parts), as Remove does.
		bool edited = false;
		std::string size, look;
		std::string type = kit::KitType (d, s.sel, &size, &look);
		const kit::Type *t = Cat ().Find (type);
		std::vector<std::string> group = kit::SymGroup (d, s.sel);
		bool full = stages::Full ();
		Header (t ? IconOf (t->category) : ICON_LC_BOX, t ? ("PART: " + t->category).c_str () : "PART");
		ui::PushFont (ui::GetFonts().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted (s.sel.c_str());
		ui::PopFont ();
		{ // remove (with its symmetry and what hangs from it)
			ImGui::SameLine (ImGui::GetContentRegionMax().x - ui::Px (30));
			if (ui::IconButton (ICON_LC_TRASH_2, "Remove it (Delete), with what hangs from it")) { RemoveSelected (); return; }
			uianchor::SetItem ("build.part.remove");
		}
		std::string what = t ? "Kit part \"" + t->title + "\" (" + t->kit + " kit, version " + std::to_string ((int)JNum (Kit (src), "version", 0)) + ")"
			: kit::IsShapePart (d, s.sel) ? "A generated shape (" + JStr (Kit (src), "shape") + ", mesh " + src.mesh + ")" // [shapes]
			: std::string ("Not a kit part: edit it in Systems");
		if (group.size () > 1) what += ". In symmetry: " + std::to_string (group.size ()) + " parts change together";
		if (!pp->parent.empty ()) what += ". Hangs from " + pp->parent + (pp->attachNode.empty () ? std::string (" (on its surface)") : ": " + pp->attachNode);
		Note (what + ".");
		if (PlacementFields ()) return; // [gizmo19] (position and rotation: an edit builds the parts anew)
		if (SymmetryRow ()) return; // [r19] ("Make independent": an edit builds the parts anew)
		if (t && kit::IsHollow (*t)) { // [impl18] where an interstage adapter goes
			std::string inside;
			for (const vdef::Part &q : d.parts) if (q.id != pp->id && q.parent == pp->parent && !q.attachNode.empty () && q.attachNode == pp->attachNode) inside = q.id;
			Note (inside.empty () ? "An interstage adapter goes on the engine: on the node the engine hangs from, with the engine inside it. Nothing is inside this one yet."
				: "An interstage adapter goes on the engine: it shares node " + pp->attachNode + " of " + pp->parent + " with " + inside + ", which sits inside it. The next stage goes on its lower node.");
		}
		if (t) if (std::string en = EngineNote (*t, JStr (Kit (src), "size")); !en.empty ()) Note (en); // [m2a]
		if (kit::IsShapePart (d, s.sel)) { // [shape-edit] into shape editing
			if (ui::PrimaryButton (ICON_LC_PEN_TOOL "  Edit shape (E)", ImVec2(-FLT_MIN, 0))) shapeedit::Enter (vdef::DataOf (d, *pp).id);
			uianchor::SetItem ("build.part.editshape");
			ui::TextDim ("%.0f kg", src.mass);
			// [r19] (task 5.3) a crew cabin's fittings on a Real or Future ship (calc::CrewCabin): the mass split into its
			// structure and the fittings; the fittings typed are pinned, the pin back to calculated
			for (const calc::Value &v : calc::Values (d, Cat ())) {
				if (v.path != "parts/" + src.id || v.field != "fittings") continue;
				ui::TextDim ("structure %.0f kg + cabin fittings (crew, avionics, life support) %.0f kg", src.mass - v.value, v.value);
				FieldLabel ("Cabin fittings [kg]", v.pinned ? "pinned" : "calculated", v.pinned ? ui::ACCENT : ui::TEXT_FAINT);
				double f = v.value, lo = 0, hi = 1e7;
				ImGui::SetNextItemWidth (ImGui::GetContentRegionAvail().x - ui::Px (40));
				ImGui::DragScalar ("##fittings", ImGuiDataType_Double, &f, (float)std::max (1.0, f * 0.005), &lo, &hi, "%.0f");
				uianchor::SetItem ("build.field.fittings");
				if (ImGui::IsItemDeactivatedAfterEdit ()) { if (calc::PinFittings (d, Cat (), src.id, f)) Edited (); return; }
				if (v.pinned) {
					ImGui::SameLine ();
					if (ui::IconButton (ICON_LC_PIN, "Pinned: back to calculated")) { if (kit::BackToKit (d, Cat (), "parts/" + src.id, "fittings")) Edited (); return; }
					uianchor::SetItem ("build.back.fittings");
				}
				break;
			}
			std::string kind = JStr (Kit (src), "shape");
			if (const kit::Type *st = kit::StarterType (Cat (), kind, kit::BeganAs (Kit (src)))) { // [r19] (an airframe template: its part's templates); [accfixD] (edited: the set it began in)
				ui::SectionHeader ("Start again from");
				SizeRow (*st, JStr (Kit (src), "starter"), "build.size", [&](const std::string &z) {
					ForGroup (s.sel, [&](const std::string &id, std::string &err) {
						const vdef::Part *q = d.FindPart (id);
						json np = shapegen::Starter (kind, z);
						if (q && JStr (JObj (Kit (*q), "params"), "hand") == "left") np["hand"] = "left";
						kit::SetInsetByHand (d, id, false); // [r19] (task 5.2 fix2: a template again: the kit buries its root)
						if (!kit::SetShape (d, Cat (), id, np, &err)) return false;
						for (vdef::Part &qq : d.parts) if (qq.id == id && qq.extra.is_object () && qq.extra["kit"].is_object ()) qq.extra["kit"]["starter"] = z, qq.extra["kit"].erase ("began"); // [accfixD] fix 1 (a template again: no stale "began")
						return true;
					});
					edited = true;
				});
			}
			if (edited) return;
		}
		if (!t) return;
		json e = Cat ().Entry (*t, size, look);
		std::vector<std::string> ed = kit::Edited (d, "parts/" + src.id);

		ui::SectionHeader (t->looks.size () > 1 ? "Size and look" : "Size");
		SizeRow (*t, size, "build.size", [&](const std::string &z) {
			if (ForGroup (s.sel, [&](const std::string &id, std::string &err) { return kit::SetSize (d, Cat (), id, z, &err); }))
				printf ("Creator: build: %s %s -> %s\n", s.sel.c_str(), size.c_str(), z.c_str());
			edited = true;
		});
		if (edited) return;
		if (t->looks.size () > 1) {
			std::vector<const char *> labels;
			int sel = 0;
			for (size_t i = 0; i < t->looks.size (); i++) { labels.push_back (t->looks[i].second.c_str()); if (t->looks[i].first == look) sel = (int)i; }
			if (ui::Segmented ("##blookp", labels.data (), (int)labels.size (), &sel) && t->looks[sel].first != look) {
				std::string nl = t->looks[sel].first;
				ForGroup (s.sel, [&](const std::string &id, std::string &err) { return kit::SetLook (d, Cat (), id, nl, &err); });
				return;
			}
		}
		Note ("[ and ] step through the sizes; what hangs from it moves with it.");

		// propellant
		const json &pr = JObj (t->data, "propellant");
		if (!JArr (pr, "choices").empty ()) {
			ui::SectionHeader ("Propellant");
			std::string cur = JStr (Kit (src), "propellant");
			std::string def = JStr (JObj (pr, "byLook"), look.c_str ());
			std::string shown = cur.empty () ? def + "  (the look's)" : cur;
			FieldLabel ("Holds", cur.empty () ? "kit" : "chosen", cur.empty () ? ui::TEXT_FAINT : ui::ACCENT);
			ImGui::SetNextItemWidth (-FLT_MIN);
			bool open = ui::BeginCombo ("##bprop", shown.c_str());
			if (!open) uianchor::SetItem ("build.part.propellant"); // (open: the popup is the current window)
			if (open) {
				for (const json &c : JArr (pr, "choices")) {
					if (!c.is_string ()) continue;
					std::string k = c.get<std::string> ();
					if (ui::ComboItem (k.c_str(), k == (cur.empty () ? def : cur))) {
						ForGroup (s.sel, [&](const std::string &id, std::string &) {
							for (vdef::Part &p : d.parts)
								if (p.id == id && p.extra.is_object () && p.extra["kit"].is_object ()) { p.extra["kit"]["propellant"] = k; if (k == def) p.extra["kit"].erase ("propellant"); }
							kit::Rewire (d, Cat ());
							return true;
						});
						edited = true;
					}
				}
				ui::EndCombo ();
			}
			if (edited) return;
			double vol = JNum (JObj (e, "volumes"), "tank", 0.0);
			double fill = JNum (JObj (JObj (t->data, "makes"), "tank"), "fill", 1.0);
			double m = vol * fill * Cat ().Density (t->kit, cur.empty () ? def : cur);
			Note (Fmt ("%.1f m3 inside, ", vol) + Fmt ("%.0f %% of it filled: ", fill * 100) + Mass (m) + ". Tanks of one kind pool into one store.");
		}

		// what it adds
		ui::SectionHeader ("What it adds");
		auto pair = [&](const char *l1, const char *src1, const std::string &v1, const char *l2, const char *src2, const std::string &v2) {
			float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
			ImGui::BeginGroup (); ImGui::PushItemWidth (w);
			ImGui::BeginChild ("##c1", ImVec2(w, ImGui::GetTextLineHeightWithSpacing () * 2.4f)); FieldLabel (l1, src1); Mono (v1, ui::TEXT, ui::SIZE_BODY - 1); ImGui::EndChild ();
			ImGui::SameLine ();
			ImGui::BeginChild ("##c2", ImVec2(w, ImGui::GetTextLineHeightWithSpacing () * 2.4f)); if (l2) { FieldLabel (l2, src2); Mono (v2, ui::TEXT, ui::SIZE_BODY - 1); } ImGui::EndChild ();
			ImGui::PopItemWidth (); ImGui::EndGroup ();
		};
		std::string thr;
		int nthr = 0;
		for (const vdef::Thruster &x : d.thrusters) {
			std::string from = JStr (x.extra, "from");
			if (from == s.sel) { nthr++; if (thr.empty ()) thr = Force (x.thrust); }
		}
		ImGui::PushID ("adds1");
		pair ("Dry mass", Source (ed, "mass"), Mass (src.mass * group.size ()) + (group.size () > 1 ? " (all)" : ""),
			nthr ? "Thrust" : "Centre of gravity", nthr ? "computed" : Source (ed, "cg"),
			nthr ? thr + (nthr > 1 ? " x" + std::to_string (nthr) : std::string ()) : Fmt ("z %.2f m", src.cg.value_or (Vec3{ 0, 0, 0 })[2]));
		ImGui::PopID ();
		ImGui::PushID ("adds2");
		pair ("Delta-v, ship", "computed", Fmt ("%.2f km/s", h.fig.dv / 1000), "TWR, Earth", "computed", h.fig.hasMain ? Fmt ("%.2f", h.fig.twrMain) : std::string ("-"));
		ImGui::PopID ();
		ImGui::PushID ("adds3"); // [r19] (task 8.2) the speeds read-out (partsaero::AirSpeeds, sea level)
		pair ("Stall / rotate (VR), full", "computed", h.fig.hasSpeeds ? Fmt ("%.0f / ", h.fig.vStall) + (h.fig.vTakeoff < 0 ? std::string ("never (the elevator)") : Fmt ("%.0f m/s", h.fig.vTakeoff)) : std::string ("n/a"), // [r19] (accfix C, M2: never - the elevators cannot raise the nose)
			"Landing speed, empty", "computed", h.fig.hasSpeeds ? Fmt ("%.0f m/s", h.fig.vLanding) : std::string ("n/a"));
		ImGui::PopID ();
		{ // the elements it made
			std::string made;
			auto add = [&](const char *kind, const std::string &id, const json &extra) {
				json f = extra.is_object () ? extra.value ("from", json ()) : json ();
				bool mine = f.is_string () ? f.get<std::string> () == s.sel : f.is_array () && std::find (f.begin (), f.end (), json (s.sel)) != f.end ();
				if (mine) made += (made.empty () ? "" : ", ") + std::string (kind) + " " + id;
			};
			for (auto &x : d.tanks) add ("store", x.id, x.extra);
			for (auto &x : d.thrusters) add ("thruster", x.id, x.extra);
			for (auto &x : d.gear.sets) add ("touchdown set", x.id, x.extra);
			for (auto &x : d.animations) add ("animation", x.id, x.extra);
			for (auto &x : d.actions) add ("action", x.id, x.extra);
			for (auto &x : d.lights) add ("light", x.id, x.extra);
			for (auto &x : d.docks) add ("dock", x.id, x.extra);
			if (JStr (d.cockpit.cameraExtra, "from") == s.sel) made += (made.empty () ? "" : ", ") + std::string ("the cockpit camera");
			if (!made.empty ()) Note (ICON_LC_CORNER_DOWN_RIGHT "  It made: " + made + ". Change them in Systems; what you change is kept.");
		}

		if (!full) return;
		// Full: every value, where it comes from, back to the kit's
		json kv = e;
		auto backBtn = [&](const char *field) {
			if (std::find (ed.begin (), ed.end (), field) == ed.end ()) return;
			ImGui::SameLine ();
			ImGui::PushID (field);
			const bool calcd = calc::IsCalculated (d, Cat (), "parts/" + src.id, field); // [r19] (a pinned calculated number)
			if (ui::IconButton (calcd ? ICON_LC_PIN : ICON_LC_UNDO_2, calcd ? "Pinned: back to calculated" : "Back to the kit's value")) {
				if (kit::BackToKit (d, Cat (), "parts/" + src.id, field)) Edited ();
				edited = true;
			}
			uianchor::SetItem ((std::string ("build.back.") + field).c_str());
			ImGui::PopID ();
		};
		auto num = [&](const char *label, const char *field, double *v, const char *fmt, double speed) {
			FieldLabel (label, Source (ed, field), std::string (Source (ed, field)) == "edited" ? ui::ACCENT : ui::TEXT_FAINT);
			ImGui::SetNextItemWidth (ImGui::GetContentRegionAvail().x - ui::Px (40));
			double lo = 0, hi = 1e12;
			ImGui::PushID (field);
			ImGui::DragScalar ("##v", ImGuiDataType_Double, v, (float)speed, &lo, &hi, fmt);
			bool done = ImGui::IsItemDeactivatedAfterEdit ();
			uianchor::SetItem ((std::string ("build.field.") + field).c_str());
			ImGui::PopID ();
			backBtn (field);
			return done;
		};
		vdef::Part *mp = nullptr;
		for (vdef::Part &p : d.parts) if (p.id == src.id) mp = &p;
		if (!mp) return;
		ui::SectionHeader ("Mass");
		double m = mp->mass;
		if (num ("Dry mass [kg]", "mass", &m, "%.1f", std::max (1.0, m * 0.005))) {
			// ([merge] no rewire here: the commit's TrackEdits tags the typed mass first, then rewires - on a Real or
			// Future ship a rewire before the tag put the calculated mass back and the edit was lost)
			ForGroup (s.sel, [&](const std::string &id, std::string &) { for (vdef::Part &p : d.parts) if (p.id == id) p.mass = m; return true; });
			return;
		}
		if (edited) return;
		Vec3 cg = mp->cg.value_or (Vec3{ 0, 0, 0 });
		FieldLabel ("Centre of gravity, its frame [m]", Source (ed, "cg"));
		Mono (Fmt ("%.2f  ", cg[0]) + Fmt ("%.2f  ", cg[1]) + Fmt ("%.2f", cg[2]));
		backBtn ("cg");
		if (edited) return;
		FieldLabel ("Inertia", mp->inertiaAuto ? "computed" : Source (ed, "inertia"));
		Mono (mp->inertiaAuto ? "from the hulls (as solids)" : "given");
		ui::SectionHeader ("Structure");
		double lf = mp->structure.loadFactor.value_or (0);
		if (num ("Design load [g]", "structure", &lf, "%.1f", 0.1)) {
			ForGroup (s.sel, [&](const std::string &id, std::string &) { for (vdef::Part &p : d.parts) if (p.id == id) p.structure.loadFactor = lf; return true; });
			return;
		}
		if (edited) return;
		if (mp->structure.maxTemp) { FieldLabel ("Fails above [K]", Source (ed, "structure")); Mono (Fmt ("%.0f", *mp->structure.maxTemp)); }
		if (mp->drag) {
			ui::SectionHeader ("Air");
			double cw = mp->drag->cw;
			if (num ("Drag coefficient", "drag", &cw, "%.2f", 0.01)) {
				ForGroup (s.sel, [&](const std::string &id, std::string &) { for (vdef::Part &p : d.parts) if (p.id == id && p.drag) p.drag->cw = cw; return true; });
				return;
			}
			if (edited) return;
			FieldLabel ("Reference area [m2]", Source (ed, "drag"));
			Mono (Fmt ("%.2f", mp->drag->area));
		}
		ui::SectionHeader ("Nodes");
		for (const vdef::Node &n : mp->nodes) {
			std::string taken;
			for (const vdef::Part &c : d.parts) if (c.parent == mp->id && c.attachNode == n.id) taken = c.id;
			if (mp->attachAt == n.id) taken = mp->parent + " (its parent)";
			Mono (n.id + Fmt ("   z %.2f", n.pos[2]) + Fmt ("   %.1f m", n.size.value_or (0)) + "   " + (taken.empty () ? "free" : "-> " + taken), taken.empty () ? ui::TEXT_DIM : ui::TEXT);
		}
		(void)kv;
	}

	void DrawGuide ()
	{
		const vdef::VesselDef &d = H().doc.def;
		Header (ICON_LC_COMPASS, "BUILDING FROM PARTS");
		{ // [merge] the ship's tech level (the controller's ruling: in the ship card, nothing selected; disabled on an example)
			Hangar &h = H();
			ImGui::BeginDisabled (h.doc.readOnly);
			bool recalc = TechLevelRow (h.doc.def, "build.tech");
			ImGui::EndDisabled ();
			if (recalc) return;
		}
		guideui::DrawSteps (guideui::Steps ()); // [guided] (the guide's steps: GuideModel.h)
		ImGui::Dummy (ImVec2(0, ui::Px (8)));
		Note (d.parts.empty () ? "Pick a part in the bin: the first one is the root of the ship."
			: "Pick a part in the bin: it goes where it fits (under the free node that points down). A part that mounts on a surface stays in hand: point at a hull and click. Click a part in the view, or in Assembly, to change it.");
		if (!S().hint.empty ()) { ImGui::Dummy (ImVec2(0, ui::Px (6))); Mono (S().hint, ui::TEXT_DIM); }
	}

	void DrawRight (const stages::Layout &l)
	{
		State &s = S();
		float sw = l.rw, sx = l.ds.x - l.m - sw, sy = l.top + l.m;
		bool something = s.inHand || !s.sel.empty () || shapeedit::Active ();
		// (the controller's ruling: it opens when a part is selected or in hand, folds when none is - unless pinned)
		if (something && !s.inspWanted) s.inspOpen = true;
		if (!something && s.inspWanted && !s.inspPinned) s.inspOpen = false;
		s.inspWanted = something;
		if (BeginStrip ("##bistrip", sx, sy, sw, l.ds.y - sy - l.m)) {
			const char *icon = shapeedit::Active () ? ICON_LC_PENCIL_RULER : s.inHand ? ICON_LC_HAND : ICON_LC_SLIDERS_HORIZONTAL;
			const char *tip = shapeedit::Active () ? "Shaping" : s.inHand ? "The part in hand" : !s.sel.empty () ? "The selected part" : "The guide's steps";
			if (StripButton ("build.strip.inspector", icon, tip, s.inspOpen, something && !s.inspOpen)) s.inspOpen = !s.inspOpen;
			ImGui::SetCursorPosY (ImGui::GetWindowHeight () - ui::Px (38) - ui::Px (10));
			if (StripButton ("build.fold.right", Folded () ? ICON_LC_PANEL_RIGHT_OPEN : ICON_LC_PANEL_RIGHT_CLOSE, Folded () ? "Open the panels (Tab)" : "Fold the panels (Tab)", false)) SetFolded (!Folded ());
		}
		ImGui::End ();
		if (!s.inspOpen) return;
		float w = ui::Px (INSP_W), x = sx - ui::Px (8) - w, y = CardsTop (l);
		if (!BeginArea ("##binsp", ImVec2(x, y), ImVec2(w, CardsBottom (l) - y), 0.92f)) { ImGui::End (); return; }
		{ // the pin: kept open with nothing selected
			ImVec2 cp = ImGui::GetCursorPos ();
			ImGui::SetCursorPos (ImVec2(ImGui::GetContentRegionMax ().x - ui::Px (22), cp.y - ui::Px (2)));
			if (ui::IconButton (s.inspPinned ? ICON_LC_PIN : ICON_LC_PIN_OFF, s.inspPinned ? "Pinned open: click to let it fold when nothing is selected" : "Pin it open", s.inspPinned)) s.inspPinned = !s.inspPinned;
			uianchor::SetItem ("build.insp.pin");
			ImGui::SetCursorPos (cp);
		}
		if (s.inHand) DrawHand (); // ([panes19] Shape mode's numbers column: DrawPanels)
		else if (!s.sel.empty ()) DrawPart ();
		else DrawGuide ();
		ImGui::End ();
	}
}

// ---- [layout19] folding ---------------------------------------------------------------------

bool Folded () { return !S().binOpen && !S().inspOpen; }
void SetFolded (bool folded) { S().binOpen = S().inspOpen = !folded; }
float StripWidth () { return ui::Px (52); }
void ViewSpan (const stages::Layout &l, float &x0, float &x1)
{
	const State &s = S();
	x0 = l.m + l.lw + l.m, x1 = l.ds.x - l.m - l.rw - l.m;
	float a = x0, b = x1;
	if (s.binOpen) a += ui::Px (BIN_W) + ui::Px (8);
	if (s.inspOpen) b -= ui::Px (INSP_W) + ui::Px (8);
	// (on a small screen the open cards would leave less than 40 % of it: they float over the view
	// then, and the view keeps the width between the strips)
	if (b - a >= 0.4f * l.ds.x) x0 = a, x1 = b;
}

void ReleasePictures ()
{
	auto *gc = g_pOrbiter ? g_pOrbiter->GetGraphicsClient () : nullptr;
	for (auto &p : Pics ()) if (p.second.s && gc) gc->clbkReleaseSurface (p.second.s);
	Pics ().clear ();
}

void DrawPanels (const stages::Layout &l)
{
	if (shapeedit::Active ()) { // [panes19] Shape mode: the four flat panes and the numbers column (design 19, 7.1)
		panes::Draw ();
		ImVec4 r = panes::NumbersRect ();
		if (!shapeedit::Active ()) return;
		if (BeginArea ("##bshape", ImVec2(r.x, r.y), ImVec2(r.z - r.x, r.w - r.y), 0.97f)) shapeedit::DrawPanel ();
		ImGui::End ();
		return;
	}
	DrawLeft (l);
	DrawRight (l);
}

} // namespace build
} // namespace creator
