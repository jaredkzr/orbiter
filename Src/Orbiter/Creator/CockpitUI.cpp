// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [cockpit] Creator mode: the Cockpit workbench (design 5, 6.4; milestone
// M10; CockpitModel.h is its model; the panels themselves GenericPanel.h).
// - Left: Panels (the glass cockpit, the ship's panels, + Panel) with the
//   widget palette (drag a widget onto the bench, or click it), Views (the
//   seat cameras: the first is the cockpit camera) and Keys (the actions'
//   key sheet).
// - Middle: the panel on its bench at the scale it has in flight (fitted
//   to the screen's width), the view out of the window above it. Select:
//   click, Shift+click, drag to move (snapped to the grid), the corner to
//   size, Delete, Ctrl+D; Align and Space evenly for several. Try it: the
//   panel live against the held ship (switches run its actions, dials read
//   its tanks). Night: the backlit look. Under it, every binding.
// - Right: the selected widget (what it shows or does, its face, its place)
//   or, with none, the panel.
// The bench is the runtime's own drawing (generic_vessel::PanelCanvas).
// =======================================================================

#include "CockpitUI.h"
#include "CockpitModel.h"
#include "GenericPanel.h"
#include "GenericVessel.h"
#include "Hangar.h"
#include "Stages.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "VesselDefExpr.h"
#include "imgui_extras.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>
#include <memory>

namespace creator {
namespace cockpitui {

using vdef::json;
using vdef::cockpit::Widget;
namespace ck = vdef::cockpit;
namespace cm = creator::cockpit;

namespace {
	struct State {
		int tab = 0;                     // Panels, Views, Keys
		int panel = 0;                   // the panel on the bench
		std::vector<std::string> sel;    // its selected widgets
		int view = 0;                    // Views: the one shown
		bool tryIt = false, grid = true, night = false;
		double gridStep = 10;
		enum Drag { NONE, MOVE, RESIZE, PALETTE, LEVER } drag = NONE;
		std::string dragType;            // PALETTE: the widget type; LEVER: its id
		ImVec2 dragFrom;
		std::map<std::string, std::array<double, 4>> startBox; // MOVE, RESIZE: the boxes as they were
		bool moved = false;
		// the bench's picture
		SURFHANDLE surf = nullptr;
		int sw = 0, sh = 0;
		std::unique_ptr<generic_vessel::PanelCanvas> canvas;
		ImVec2 img0, img1;               // where it is on the screen
		double s = 1;                    // screen pixels a panel unit
		std::map<std::string, generic_vessel::Reading> held; // Try it: covers open, buttons held
		std::map<std::string, vdef::Expr> exprs;
		// text fields being typed in (key: field id)
		std::map<std::string, std::string> text;
		std::string textOf;              // (the selection they were filled for)
	};
	State &S () { static State s; return s; }

	std::string Fmt (const char *f, double v) { char b[96]; snprintf (b, sizeof (b), f, v); return b; }
	std::string Upper (std::string s) { std::transform (s.begin (), s.end (), s.begin (), ::toupper); return s; }
	// words as a widget's label that fits its width (the whole, else its last word, else cut)
	std::string FitLabel (const std::string &words, const Widget &w)
	{
		std::string u = Upper (words);
		double th = std::clamp (0.24 * std::min (w.w, 50.0), 9.0, 15.0);
		size_t n = (size_t)std::max (3.0, std::floor ((w.type == "switch" || w.type == "guarded" ? w.w : w.w * 0.9) / (0.62 * th)));
		if (w.type == "dial" || w.type == "tape" || w.type == "bar" || w.type == "lamp" || w.type == "number") n = std::max (n, (size_t)10);
		if (u.size () <= n) return u;
		size_t sp = u.find_last_of (' ');
		if (sp != std::string::npos && u.size () - sp - 1 <= n) return u.substr (sp + 1);
		size_t f = u.find (' ');
		if (f != std::string::npos && f <= n) return u.substr (0, f);
		return u.substr (0, n);
	}

	vdef::VesselDef &Def () { return H().doc.def; }

	// ---- the panels as read ------------------------------------------------------

	ck::Cockpit Read ()
	{
		ck::Cockpit c;
		ck::Read (Def (), c);
		return c;
	}

	// ---- values from the held ship ---------------------------------------------

	double Eval (const std::string &text)
	{
		if (text.empty () || !H().ship) return 0.0;
		State &st = S ();
		auto it = st.exprs.find (text);
		if (it == st.exprs.end ()) {
			vdef::Expr e;
			std::string err;
			if (!e.Parse (text, err)) e = vdef::Expr ();
			it = st.exprs.emplace (text, e).first;
		}
		const vdef::Expr &e = it->second;
		if (e.Empty ()) return 0.0;
		return e.Eval ([&](int i) {
			double x = 0;
			generic_vessel::GetChannel (H().ship, e.Channels ()[i].c_str (), x);
			return x;
		});
	}

	generic_vessel::Reading ReadWidget (const Widget &w)
	{
		generic_vessel::Reading r;
		const vdef::VesselDef &d = Def ();
		if (w.IsControl ()) {
			std::string sh = ck::Shows (d, w);
			r.hasShows = !sh.empty ();
			if (r.hasShows) r.value = Eval (sh);
		} else r.value = Eval (w.value);
		r.when = !w.when.empty () && Eval (w.when) != 0.0;
		r.lit = !w.lit.empty () && Eval (w.lit) != 0.0;
		r.enabled = w.enabledWhen.empty () || Eval (w.enabledWhen) != 0.0;
		for (const auto &c : w.cells) r.cells.push_back (!c.when.empty () && Eval (c.when) != 0.0);
		auto it = S ().held.find (w.id);
		if (it != S ().held.end ()) { r.cover = it->second.cover; r.pressed = it->second.pressed; }
		if (w.type == "attitude" && H().ship) {
			VESSEL *v = oapiGetVesselInterface (H().ship);
			if (v) {
				v->HorizonInvRot (_V (0, 1, 0), r.up);
				r.pitch = v->GetPitch () * DEG;
				double hd = 0;
				oapiGetHeading (H().ship, &hd);
				r.heading = hd * DEG;
			}
		}
		return r;
	}

	// ---- small widgets --------------------------------------------------------------

	bool BeginArea (const char *id, ImVec2 pos, ImVec2 size, float alpha = 0.97f)
	{
		ImGui::SetNextWindowPos (pos);
		ImGui::SetNextWindowSize (size);
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, alpha));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor (2);
		return r;
	}
	void FieldLabel (const char *text)
	{
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Header (const char *icon, const char *text)
	{
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", icon, text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Mono (const std::string &t, ui::Colour c = ui::TEXT_DIM)
	{
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
		ImGui::TextUnformatted (t.c_str ());
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	float Half () { return (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) * 0.5f; }
	void NextColumn ()
	{
		float y = ImGui::GetItemRectMin ().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos ().x, y));
		ImGui::GetCurrentWindow ()->DC.CurrLineTextBaseOffset = 0.0f;
	}
	/// A number, committed when let go
	bool Num (const char *label, double *v, const char *fmt, double speed, double lo, double hi, float width, const char *anchor = nullptr)
	{
		ImGui::BeginGroup ();
		if (label && *label) FieldLabel (label);
		ImGui::SetNextItemWidth (width);
		ImGui::PushID (label);
		ImGui::DragScalar ("##n", ImGuiDataType_Double, v, (float)speed, &lo, &hi, fmt, ImGuiSliderFlags_AlwaysClamp);
		if (anchor) uianchor::SetItem (anchor);
		bool done = ImGui::IsItemDeactivatedAfterEdit ();
		ImGui::PopID ();
		ImGui::EndGroup ();
		return done;
	}
	/// A line of text, committed when let go (key: its field; value: as written now)
	bool Text (const char *label, const std::string &key, std::string &value, float width, const char *anchor = nullptr, const char *hint = nullptr)
	{
		State &st = S ();
		auto it = st.text.find (key);
		if (it == st.text.end ()) it = st.text.emplace (key, value).first;
		char buf[512];
		snprintf (buf, sizeof (buf), "%s", it->second.c_str ());
		ImGui::BeginGroup ();
		if (label && *label) FieldLabel (label);
		ImGui::SetNextItemWidth (width);
		ImGui::PushID (key.c_str ());
		if (hint) ImGui::InputTextWithHint ("##t", hint, buf, sizeof (buf));
		else ImGui::InputText ("##t", buf, sizeof (buf));
		if (anchor) uianchor::SetItem (anchor);
		it->second = buf;
		bool done = ImGui::IsItemDeactivatedAfterEdit ();
		if (!ImGui::IsItemActive () && !done) it->second = value; // (follows the document while not typed in)
		ImGui::PopID ();
		ImGui::EndGroup ();
		if (done) value = buf;
		return done;
	}

	// ---- edits ----------------------------------------------------------------------

	/// After an edit of the bench's panel: it is the author's now, a commit (respawn)
	void Commit ()
	{
		cm::Own (Def (), S ().panel);
		Edited ();
	}
	json *SelJson ()
	{
		State &st = S ();
		return st.sel.size () == 1 ? cm::WidgetJson (Def (), st.panel, st.sel[0]) : nullptr;
	}
	void Select (const std::string &id, bool add)
	{
		State &st = S ();
		if (!add) st.sel.clear ();
		auto it = std::find (st.sel.begin (), st.sel.end (), id);
		if (it != st.sel.end ()) { if (add) st.sel.erase (it); }
		else st.sel.push_back (id);
	}

	const char *TypeIcon (const std::string &t)
	{
		if (t == "mfd") return ICON_LC_MONITOR;
		if (t == "attitude") return ICON_LC_CROSSHAIR;
		if (t == "dial") return ICON_LC_GAUGE;
		if (t == "tape") return ICON_LC_MOVE_VERTICAL;
		if (t == "bar") return ICON_LC_MINUS;
		if (t == "number") return ICON_LC_HASH;
		if (t == "lamp") return ICON_LC_LIGHTBULB;
		if (t == "warnings") return ICON_LC_SIREN;
		if (t == "switch") return ICON_LC_TOGGLE_LEFT;
		if (t == "guarded") return ICON_LC_SHIELD;
		if (t == "button") return ICON_LC_CIRCLE_DOT;
		if (t == "knob") return ICON_LC_ROTATE_CW;
		if (t == "lever") return ICON_LC_ARROW_UP_DOWN;
		if (t == "label") return ICON_LC_TYPE;
		return ICON_LC_SQUARE_DASHED;
	}
	const char *TypeName (const std::string &t)
	{
		static const std::map<std::string, const char *> n = {
			{ "mfd", "MFD" }, { "attitude", "Attitude ball" }, { "dial", "Dial" }, { "tape", "Tape" }, { "bar", "Bar" },
			{ "number", "Number" }, { "lamp", "Lamp" }, { "warnings", "Warning grid" }, { "switch", "Switch" },
			{ "guarded", "Guarded switch" }, { "button", "Push button" }, { "knob", "Knob" }, { "lever", "Lever" },
			{ "label", "Label" }, { "frame", "Group frame" } };
		auto it = n.find (t);
		return it != n.end () ? it->second : t.c_str ();
	}
	const char *TypeGroup (const std::string &t)
	{
		if (t == "mfd" || t == "attitude") return "SCREEN";
		if (t == "label" || t == "frame") return "PLATE";
		if (t == "switch" || t == "guarded" || t == "button" || t == "knob" || t == "lever") return "CONTROL";
		return "GAUGE";
	}

	// ---- left: panels, views, keys ------------------------------------------------------

	void DrawPalette ()
	{
		State &st = S ();
		static const struct { const char *group; const char *types[6]; } groups[] = {
			{ "Screens", { "mfd", "attitude" } },
			{ "Gauges", { "dial", "tape", "bar", "number", "lamp", "warnings" } },
			{ "Controls", { "switch", "button", "knob", "lever", "guarded" } },
			{ "Plate", { "label", "frame" } },
		};
		ui::SectionHeader ("Add to the panel");
		ui::TextDim ("Drag onto the bench, or click.");
		float tw = Half ();
		for (const auto &g : groups) {
			FieldLabel (g.group);
			int col = 0;
			for (const char *t : g.types) {
				if (!t) break;
				if (col == 1) NextColumn ();
				ImGui::PushID (t);
				ImVec2 p = ImGui::GetCursorScreenPos ();
				bool clicked = ImGui::InvisibleButton ("##tile", ImVec2(tw, ui::Px (40)));
				uianchor::SetItem ((std::string ("cockpit.palette.") + t).c_str ());
				bool hov = ImGui::IsItemHovered (), act = ImGui::IsItemActive ();
				if (act && ImGui::IsMouseDragging (0, ui::Px (4)) && st.drag == State::NONE && !st.tryIt) { st.drag = State::PALETTE; st.dragType = t; }
				ImDrawList *dl = ImGui::GetWindowDrawList ();
				dl->AddRectFilled (p, ImVec2(p.x + tw, p.y + ui::Px (40)), ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, 0.9f), ui::Px (6));
				dl->AddText (ImVec2(p.x + ui::Px (12), p.y + ui::Px (11)), ui::Col32 (ui::TEXT_DIM), TypeIcon (t));
				dl->AddText (ImVec2(p.x + ui::Px (36), p.y + ui::Px (11)), ui::Col32 (ui::TEXT), TypeName (t));
				if (clicked && st.drag == State::NONE && !st.tryIt) { // (a click: in the middle of the panel)
					ck::Cockpit c = Read ();
					if (st.panel < (int)c.panels.size ()) {
						double w, h;
						ck::DefaultSize (t, w, h);
						if (w <= 0) w = 300;
						if (h <= 0) h = 100;
						std::string id = cm::AddWidget (Def (), st.panel, t, c.panels[st.panel].w / 2 - w / 2, c.panels[st.panel].h / 2 - h / 2);
						if (!id.empty ()) { Select (id, false); Commit (); }
					}
				}
				ImGui::PopID ();
				col = 1 - col;
			}
		}
	}

	void DrawPanelsTab (const ck::Cockpit &c)
	{
		State &st = S ();
		bool sel = false;
		ui::ListRow ("##glass", ICON_LC_MONITOR, "Glass cockpit", "generic", sel);
		if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The glass cockpit: always there (F8 starts with it)");
		for (size_t i = 0; i < c.panels.size (); i++) {
			const auto &p = c.panels[i];
			std::string det = std::to_string (p.widgets.size ()) + " items";
			std::string lab = p.title.empty () ? p.id : p.title;
			if (!p.above.empty ()) lab += "  (overhead)";
			ImGui::PushID ((int)i);
			if (ui::ListRow ("##p", ICON_LC_LAYOUT_DASHBOARD, lab.c_str (), det.c_str (), st.panel == (int)i)) { st.panel = (int)i; st.sel.clear (); }
			uianchor::SetItem (("cockpit.panel." + p.id).c_str ());
			ImGui::PopID ();
		}
		if (ui::SecondaryButton (ICON_LC_PLUS "  Panel", ImVec2(-FLT_MIN, 0))) {
			st.panel = cm::AddPanel (Def (), c.panels.empty () ? "Main panel" : "Panel " + std::to_string (c.panels.size () + 1));
			st.sel.clear ();
			Edited ();
		}
		uianchor::SetItem ("cockpit.addpanel");
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		if (!c.panels.empty ()) DrawPalette ();
		else {
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("The ship has the glass cockpit only. Add a panel to lay out instruments and switches; "
				"in flight F8 goes from the glass cockpit to the panels.");
			ImGui::PopTextWrapPos ();
		}
	}

	void DrawViewsTab ()
	{
		State &st = S ();
		ck::Cockpit c = Read ();
		ImGui::PushTextWrapPos (0);
		ui::TextDim ("Seats the camera can take. The first is the cockpit camera; a panel shows the view it hangs under.");
		ImGui::PopTextWrapPos ();
		for (size_t i = 0; i < c.views.size (); i++) {
			const auto &v = c.views[i];
			ImGui::PushID ((int)i);
			std::string det = i == 0 ? "cockpit camera" : (v.part.empty () ? "" : "on " + v.part);
			if (ui::ListRow ("##v", ICON_LC_CAMERA, (v.name.empty () ? v.id : v.name).c_str (), det.c_str (), st.view == (int)i)) st.view = (int)i;
			uianchor::SetItem (("cockpit.view." + v.id).c_str ());
			ImGui::PopID ();
		}
		if (ui::SecondaryButton (ICON_LC_PLUS "  View", ImVec2(-FLT_MIN, 0))) {
			st.view = cm::AddView (Def (), "View " + std::to_string (c.views.size () + 1));
			Edited ();
		}
		uianchor::SetItem ("cockpit.addview");
		if (c.views.empty () || st.view >= (int)c.views.size ()) return;
		ImGui::Dummy (ImVec2(0, ui::Px (8)));
		const auto &v = c.views[st.view];
		ui::SectionHeader ("The view");
		std::string name = v.name.empty () ? v.id : v.name;
		if (Text ("Name", "view.name." + v.id, name, -FLT_MIN)) { json &vs = cm::ViewsJson (Def ()); vs[st.view]["name"] = name; Edited (); }
		FieldLabel ("On the part");
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo ("##vpart", v.part.empty () ? "(the ship's frame)" : v.part.c_str ())) {
			if (ui::ComboItem ("(the ship's frame)", v.part.empty ())) { json &vs = cm::ViewsJson (Def ()); vs[st.view].erase ("part"); Edited (); }
			for (const auto &p : Def ().parts)
				if (ui::ComboItem (p.id.c_str (), p.id == v.part)) { json &vs = cm::ViewsJson (Def ()); vs[st.view]["part"] = p.id; Edited (); }
			ui::EndCombo ();
		}
		double pos[3] = { v.pos[0], v.pos[1], v.pos[2] }, dir[3] = { v.dir[0], v.dir[1], v.dir[2] };
		float w3 = (ImGui::GetContentRegionAvail ().x - 2 * ImGui::GetStyle ().ItemSpacing.x) / 3;
		bool done = false;
		FieldLabel ("Position [m]");
		for (int k = 0; k < 3; k++) { if (k) NextColumn (); ImGui::PushID (k); done |= Num ("", &pos[k], "%.2f", 0.01, -100, 100, w3); ImGui::PopID (); }
		FieldLabel ("Looking along");
		for (int k = 0; k < 3; k++) { if (k) NextColumn (); ImGui::PushID (10 + k); done |= Num ("", &dir[k], "%.2f", 0.01, -1, 1, w3); ImGui::PopID (); }
		if (done) {
			json &vs = cm::ViewsJson (Def ());
			vs[st.view]["pos"] = json::array ({ pos[0], pos[1], pos[2] });
			vs[st.view]["dir"] = json::array ({ dir[0], dir[1], dir[2] });
			vs[st.view].erase ("from");
			Edited ();
		}
		if (st.view > 0 && ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove the view")) { cm::RemoveView (Def (), st.view); st.view = 0; Edited (); }
	}

	void DrawKeysTab ()
	{
		const vdef::VesselDef &d = Def ();
		ImGui::PushTextWrapPos (0);
		ui::TextDim ("The ship's keys: its actions (Systems > Actions edits them). A panel's switch can run the same action.");
		ImGui::PopTextWrapPos ();
		ImGui::Dummy (ImVec2(0, ui::Px (4)));
		if (d.actions.empty ()) ui::TextDim ("No actions yet.");
		for (const auto &a : d.actions) {
			ImGui::PushID (a.id.c_str ());
			ImGui::TextUnformatted ((a.label.empty () ? a.id : a.label).c_str ());
			ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (90));
			if (a.keys.empty ()) ui::TextDim ("no key");
			for (size_t k = 0; k < a.keys.size (); k++) { if (k) ImGui::SameLine (); ui::KeyCap (a.keys[k].c_str ()); }
			ImGui::PopID ();
		}
		if (stages::Staged () || d.extra.contains ("sequence")) {
			ImGui::TextUnformatted ("Next stage");
			ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (90));
			ui::KeyCap ("Space");
		}
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		ui::TextDim ("Orbiter's own keys stay: F8 cycles the cockpit views, the arrow keys move between panels.");
	}

	void DrawLeft (const stages::Layout &l)
	{
		State &st = S ();
		float x = l.m + stages::RailWidth (), y = l.top + l.m;
		if (!BeginArea ("##cleft", ImVec2(x, y), ImVec2(l.lw - stages::RailWidth (), l.ds.y - y - l.m))) { ImGui::End (); return; }
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted ("Cockpit");
		ui::PopFont ();
		static const char *tabs[] = { "Panels", "Views", "Keys" };
		{
			ImVec2 tp = ImGui::GetCursorScreenPos ();
			float tw = ImGui::GetContentRegionAvail ().x, th = ImGui::GetFrameHeight ();
			for (int i = 0; i < 3; i++) uianchor::Set ((std::string ("cockpit.tab.") + tabs[i]).c_str (), tp.x + tw * (i + 0.5f) / 3, tp.y + th * 0.5f);
		}
		ui::Segmented ("##ctabs", tabs, 3, &st.tab);
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		ck::Cockpit c = Read ();
		if (st.panel >= (int)c.panels.size ()) st.panel = std::max (0, (int)c.panels.size () - 1);
		if (st.tab == 0) DrawPanelsTab (c);
		else if (st.tab == 1) DrawViewsTab ();
		else DrawKeysTab ();
		ImGui::End ();
	}

	// ---- middle: the bench ----------------------------------------------------------------

	void EnsureSurface (int w, int h)
	{
		State &st = S ();
		if (st.surf && st.sw == w && st.sh == h) return;
		if (st.surf) oapiDestroySurface (st.surf);
		st.surf = oapiCreateSurfaceEx (w, h, OAPISURFACE_RENDERTARGET | OAPISURFACE_TEXTURE | OAPISURFACE_SKETCHPAD | OAPISURFACE_NOMIPMAPS);
		st.sw = w; st.sh = h;
		if (!st.canvas) st.canvas = std::make_unique<generic_vessel::PanelCanvas> ();
	}

	// the widget under the mouse (panel units): its index (-1 none), the last drawn first
	int HitWidget (const ck::Panel &p, double u, double v)
	{
		for (int i = (int)p.widgets.size () - 1; i >= 0; i--) {
			const Widget &w = p.widgets[i];
			if (u >= w.x && u <= w.x + w.w && v >= w.y && v <= w.y + w.h) {
				if (w.type == "frame" && u > w.x + 12 && u < w.x + w.w - 12 && v > w.y + 18 && v < w.y + w.h - 12) continue; // (a frame by its edge only)
				return i;
			}
		}
		return -1;
	}

	void Toolbar (const ck::Panel *p)
	{
		State &st = S ();
		int mode = st.tryIt ? 1 : 0;
		static const char *modes[] = { ICON_LC_MOUSE_POINTER "  Select", ICON_LC_HAND "  Try it" };
		{ // (in a box of its own: a segmented control takes the width it is given)
			ImVec2 a = ImGui::GetCursorScreenPos ();
			float bw = ui::Px (250), bh = ImGui::GetFrameHeight ();
			ImGui::BeginChild ("##cmodebox", ImVec2(bw, bh), 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
			if (ui::Segmented ("##cmode", modes, 2, &mode)) { st.tryIt = mode == 1; st.drag = State::NONE; st.held.clear (); }
			ImGui::EndChild ();
			uianchor::Set ("cockpit.select", a.x + bw * 0.25f, a.y + bh * 0.5f);
			uianchor::Set ("cockpit.tryit", a.x + bw * 0.75f, a.y + bh * 0.5f);
		}
		ImGui::SameLine (0, ui::Px (16));
		if (ui::IconButton (ICON_LC_GRID_3X3, "Snap to a 10-unit grid", st.grid)) st.grid = !st.grid;
		uianchor::SetItem ("cockpit.grid");
		ImGui::SameLine ();
		bool several = st.sel.size () >= 2 && !st.tryIt;
		ImGui::BeginDisabled (!several);
		if (ui::IconButton (ICON_LC_ALIGN_START_VERTICAL, "Align the selected with the first (left edges; Shift: tops)", false)) {
			cm::Align (Def (), st.panel, st.sel, ImGui::GetIO ().KeyShift ? "top" : "left");
			Commit ();
		}
		ImGui::SameLine ();
		if (ui::IconButton (ICON_LC_ALIGN_HORIZONTAL_DISTRIBUTE_CENTER, "Space the selected evenly (across; Shift: down)", false)) {
			cm::Space (Def (), st.panel, st.sel, !ImGui::GetIO ().KeyShift);
			Commit ();
		}
		ImGui::EndDisabled ();
		ImGui::SameLine ();
		if (ui::IconButton (ICON_LC_MOON, "Night: the backlit look", st.night)) st.night = !st.night;
		uianchor::SetItem ("cockpit.night");
		if (p) {
			ImGui::SameLine (0, ui::Px (16));
			std::string where = !p->above.empty () ? "overhead, over the window" : "under the window";
			ui::TextDim ("%s  %.0f x %.0f  (%.0f x %.0f mm)  %s in the cockpit view (F8)", (p->title.empty () ? p->id : p->title).c_str (),
				p->w, p->h, p->w * p->mmPerUnit, p->h * p->mmPerUnit, where.c_str ());
		}
	}

	void Bench (const ck::Panel &p, ImVec2 a0, ImVec2 size)
	{
		State &st = S ();
		ImGuiIO &io = ImGui::GetIO ();
		ImVec2 ds = io.DisplaySize;
		// at the scale it has in flight: fitted to the screen's width, the window's view beside it
		double sFit = size.x / p.w;
		double screenH = size.x * ds.y / ds.x;
		double winH = std::max (0.0, screenH - p.h * sFit);
		double total = p.h * sFit + winH;
		double k = total > size.y ? size.y / total : 1.0;
		double s = sFit * k;
		float pw = (float)(p.w * s), ph = (float)(p.h * s), wh = (float)(winH * k);
		float x0 = a0.x + (size.x - pw) * 0.5f;
		bool above = !p.above.empty ();
		float py = above ? a0.y : a0.y + wh;
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		// the window's view
		if (wh > ui::Px (8)) {
			float wy = above ? a0.y + ph : a0.y;
			dl->AddRect (ImVec2(x0, wy), ImVec2(x0 + pw, wy + wh), ui::Col32 (ui::LINE, 0.6f), ui::Px (4));
			dl->AddText (ImVec2(x0 + ui::Px (12), wy + ui::Px (10)), ui::Col32 (ui::TEXT_FAINT), "the view out of the window");
		}
		st.img0 = ImVec2(x0, py);
		st.img1 = ImVec2(x0 + pw, py + ph);
		st.s = s;
		// the panel as drawn in flight (its own renderer), live against the held ship
		int tw = std::max (8, (int)std::ceil (pw)), th = std::max (8, (int)std::ceil (ph));
		EnsureSurface (tw, th);
		if (st.surf && st.canvas) {
			bool lit = st.night || (!p.backlight.empty () && Eval (p.backlight) != 0.0); // (Night: as if the panel lights were on)
			st.canvas->Draw (st.surf, s, p, [](const Widget &w) { return ReadWidget (w); }, lit, st.night);
			dl->AddImage (ImTextureRef (ImGui::GetImTextureID (st.surf)), st.img0, ImVec2(x0 + tw, py + th));
		}
		uianchor::Set ("cockpit.bench", x0 + pw * 0.5f, py + ph * 0.5f);
		uianchor::Set ("cockpit.bench.tl", x0, py);
		auto scr = [&](double u, double v) { return ImVec2(x0 + (float)(u * s), py + (float)(v * s)); };
		// the grid
		if (st.grid && !st.tryIt) {
			double g = st.gridStep * 5;
			for (double u = g; u < p.w; u += g) dl->AddLine (scr (u, 0), scr (u, p.h), ui::Col32 (ui::ACCENT, 0.07f));
			for (double v = g; v < p.h; v += g) dl->AddLine (scr (0, v), scr (p.w, v), ui::Col32 (ui::ACCENT, 0.07f));
		}
		// the widgets' anchors (tests aim at them) and the selection
		for (const Widget &w : p.widgets) {
			ImVec2 c = scr (w.x + w.w / 2, w.y + w.h / 2);
			uianchor::Set (("cockpit.w." + w.id).c_str (), c.x, c.y);
			if (w.type == "switch" || w.type == "guarded") {
				ImVec2 u = scr (w.x + w.w / 2, w.y + 0.3 * w.h), d = scr (w.x + w.w / 2, w.y + 0.75 * w.h);
				uianchor::Set (("cockpit.w." + w.id + ".up").c_str (), u.x, u.y);
				uianchor::Set (("cockpit.w." + w.id + ".down").c_str (), d.x, d.y);
			}
			if (w.type == "dial") { // (the drawn needle's tip, as GenericPanel draws it)
				generic_vessel::Reading r = ReadWidget (w);
				double R = 0.5 * std::min (w.w, w.h), f = std::clamp ((r.value - w.lo) / (w.hi - w.lo), -0.03, 1.03);
				if (!std::isfinite (f)) f = 0;
				double a = (225.0 - 270.0 * f) * PI / 180.0;
				ImVec2 n = scr (w.x + w.w / 2 + std::cos (a) * R * 0.84, w.y + w.h / 2 - std::sin (a) * R * 0.84);
				uianchor::Set (("cockpit.w." + w.id + ".needle").c_str (), n.x, n.y);
			}
			ImVec2 corner = scr (w.x + w.w, w.y + w.h);
			uianchor::Set (("cockpit.w." + w.id + ".corner").c_str (), corner.x - 3, corner.y - 3);
		}
		if (!st.tryIt)
			for (const std::string &id : st.sel) {
				const Widget *w = p.Find (id);
				if (!w) continue;
				ImVec2 a = scr (w->x, w->y), b = scr (w->x + w->w, w->y + w->h);
				dl->AddRect (ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), ui::Col32 (ui::ACCENT), 0, 0, 1.5f);
				float hsz = ui::Px (5);
				for (ImVec2 c : { a, ImVec2(b.x, a.y), ImVec2(a.x, b.y), b })
					dl->AddRectFilled (ImVec2(c.x - hsz, c.y - hsz), ImVec2(c.x + hsz, c.y + hsz), ui::Col32 (ui::ACCENT));
				if (st.sel.size () == 1) { // the binding, as a chip above it
					std::string what = w->IsControl () ? (!w->action.empty () ? "action: " + w->action : w->sets)
						: w->type == "lamp" ? w->when : w->type == "mfd" ? "MFD " + w->slot : w->value;
					if (!what.empty () || w->IsGauge () || w->IsControl ()) {
						std::string chip = std::string (ICON_LC_LINK "  ") + (what.empty () ? std::string ("nothing yet") : what);
						ImVec2 ts = ImGui::CalcTextSize (chip.c_str ());
						ImVec2 c0 (b.x + ui::Px (6), a.y - ts.y - ui::Px (8));
						dl->AddRectFilled (c0, ImVec2(c0.x + ts.x + ui::Px (14), c0.y + ts.y + ui::Px (6)), ui::Col32 (ui::PANEL, 0.95f), ui::Px (4));
						dl->AddRect (c0, ImVec2(c0.x + ts.x + ui::Px (14), c0.y + ts.y + ui::Px (6)), ui::Col32 (what.empty () ? ui::CAUTION : ui::ACCENT), ui::Px (4));
						dl->AddText (ImVec2(c0.x + ui::Px (7), c0.y + ui::Px (3)), ui::Col32 (what.empty () ? ui::CAUTION : ui::TEXT), chip.c_str ());
					}
				}
			}

		// ---- the mouse
		ImGui::SetCursorScreenPos (st.img0);
		ImGui::InvisibleButton ("##bench", ImVec2(std::max (1.0f, pw), std::max (1.0f, ph)), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		bool hov = ImGui::IsItemHovered ();
		double mu = (io.MousePos.x - x0) / s, mv = (io.MousePos.y - py) / s;
		if (st.tryIt) {
			auto click = [&](const Widget &w, int ev) {
				generic_vessel::Reading r = ReadWidget (w);
				generic_vessel::Click c;
				generic_vessel::ControlClick (w, ev, mu - w.x, mv - w.y, r, c);
				generic_vessel::Reading &held = st.held[w.id];
				held.cover = r.cover; held.pressed = r.pressed;
				if (!c.action.empty ()) generic_vessel::RunAction (H().ship, c.action.c_str ());
				else if (!c.channel.empty ()) generic_vessel::SetChannel (H().ship, c.channel.c_str (), c.value);
			};
			if (hov && (ImGui::IsMouseClicked (0) || ImGui::IsMouseClicked (1))) {
				int i = HitWidget (p, mu, mv);
				if (i >= 0 && p.widgets[i].IsControl ()) {
					click (p.widgets[i], ImGui::IsMouseClicked (0) ? PANEL_MOUSE_LBDOWN : PANEL_MOUSE_RBDOWN);
					if (p.widgets[i].type == "lever") { st.drag = State::LEVER; st.dragType = p.widgets[i].id; }
					if (p.widgets[i].type == "button") { st.drag = State::LEVER; st.dragType = p.widgets[i].id; }
				}
			}
			if (st.drag == State::LEVER) {
				const Widget *w = p.Find (st.dragType);
				if (!w) st.drag = State::NONE;
				else if (ImGui::IsMouseDown (0)) { if (w->type == "lever") click (*w, PANEL_MOUSE_LBPRESSED); }
				else { if (w->type == "button") click (*w, PANEL_MOUSE_LBUP); st.drag = State::NONE; }
			}
			return;
		}
		// Select: pick, move, size
		if (hov && ImGui::IsMouseClicked (0) && st.drag == State::NONE) {
			int i = HitWidget (p, mu, mv);
			// a selected widget's corner sizes it
			for (const std::string &id : st.sel) {
				const Widget *w = p.Find (id);
				if (w && std::fabs (mu - (w->x + w->w)) * s < ui::Px (9) && std::fabs (mv - (w->y + w->h)) * s < ui::Px (9)) { i = -2; st.sel = { id }; break; }
			}
			if (i == -2) st.drag = State::RESIZE;
			else if (i >= 0) {
				const std::string &id = p.widgets[i].id;
				bool selected = std::find (st.sel.begin (), st.sel.end (), id) != st.sel.end ();
				if (io.KeyShift) Select (id, true);
				else if (!selected) Select (id, false);
				st.drag = State::MOVE;
			} else st.sel.clear ();
			if (st.drag != State::NONE) {
				st.dragFrom = io.MousePos;
				st.moved = false;
				st.startBox.clear ();
				for (const std::string &id : st.sel)
					if (const Widget *w = p.Find (id)) st.startBox[id] = { w->x, w->y, w->w, w->h };
			}
		}
		if ((st.drag == State::MOVE || st.drag == State::RESIZE) && !st.startBox.empty ()) {
			double du = (io.MousePos.x - st.dragFrom.x) / s, dv = (io.MousePos.y - st.dragFrom.y) / s;
			if (std::fabs (du) + std::fabs (dv) > 0.5) st.moved = true;
			if (st.moved) {
				const auto &first = *st.startBox.begin ();
				double g = st.grid ? st.gridStep : 0;
				if (st.drag == State::MOVE) {
					double nx = cm::Snap (first.second[0] + du, g), ny = cm::Snap (first.second[1] + dv, g);
					double ox = nx - first.second[0], oy = ny - first.second[1];
					for (const auto &b : st.startBox) cm::Place (Def (), st.panel, b.first, b.second[0] + ox, b.second[1] + oy, b.second[2], b.second[3]);
				} else {
					double nw = cm::Snap (first.second[0] + first.second[2] + du, g) - first.second[0];
					double nh = cm::Snap (first.second[1] + first.second[3] + dv, g) - first.second[1];
					cm::Place (Def (), st.panel, first.first, first.second[0], first.second[1], nw, nh);
				}
			}
			if (!ImGui::IsMouseDown (0)) {
				if (st.moved) Commit ();
				st.drag = State::NONE;
			}
		}
	}

	void DrawBindings (const ck::Panel &p, float height)
	{
		State &st = S ();
		ui::SectionHeader ("What the panel is tied to");
		std::vector<cm::Binding> all = cm::Bindings (Def ());
		int n = 0;
		ImGui::BeginChild ("##bindings", ImVec2(-FLT_MIN, std::max (ui::Px (40), height - ui::Px (40))), 0, ImGuiWindowFlags_NoBackground);
		if (ImGui::BeginTable ("##bt", 3, ImGuiTableFlags_SizingStretchSame)) {
			for (const auto &b : all) {
				if (b.panel != st.panel) continue;
				ImGui::TableNextColumn ();
				ImGui::PushID (b.id.c_str ());
				std::string lab = std::string (TypeName (b.type)) + (b.label.empty () ? std::string () : "  " + b.label);
				bool selected = std::find (st.sel.begin (), st.sel.end (), b.id) != st.sel.end ();
				float cw = ImGui::GetContentRegionAvail ().x;
				if (ImGui::Selectable ("##b", selected, 0, ImVec2(cw, ImGui::GetTextLineHeight ()))) { Select (b.id, ImGui::GetIO ().KeyShift); st.tryIt = false; }
				uianchor::SetItem (("cockpit.binding." + b.id).c_str ());
				ImVec2 a = ImGui::GetItemRectMin ();
				ImDrawList *dl = ImGui::GetWindowDrawList ();
				dl->AddText (ImVec2(a.x + ui::Px (4), a.y), ui::Col32 (ui::TEXT), lab.c_str ());
				std::string what = b.bound ? b.what : (b.what.empty () ? "nothing yet" : b.what);
				ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
				dl->AddText (ImVec2(a.x + cw * 0.5f, a.y + ui::Px (2)), ui::Col32 (b.bound ? ui::TEXT_DIM : ui::CAUTION), what.c_str ());
				ui::PopFont ();
				ImGui::PopID ();
				n++;
			}
			ImGui::EndTable ();
		}
		if (n == 0) ui::TextDim ("Nothing on the panel yet.");
		ImGui::EndChild ();
		(void)p;
	}

	void DrawMiddle (const stages::Layout &l)
	{
		State &st = S ();
		float x = l.m + l.lw + l.m, y = l.top + l.m;
		float w = l.ds.x - l.m - l.rw - l.m - x;
		float bottom = l.ds.y - l.m - l.chkH - l.m; // (the checks bar under it)
		ImGui::SetNextWindowBgAlpha (0.0f);
		ImGui::SetNextWindowPos (ImVec2(x, y));
		ImGui::SetNextWindowSize (ImVec2(w, bottom - y));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.0f));
		bool open = ImGui::Begin ("##cmid", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor ();
		ImGui::PopStyleVar ();
		if (!open) { ImGui::End (); return; }
		ck::Cockpit c = Read ();
		const ck::Panel *p = st.panel < (int)c.panels.size () ? &c.panels[st.panel] : nullptr;
		// the toolbar on a panel of its own
		{
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			ImVec2 a = ImGui::GetCursorScreenPos ();
			dl->AddRectFilled (ImVec2(x, y), ImVec2(x + w, y + ui::Px (52)), ui::Col32 (ui::WINDOW, 0.97f), ui::Px (10));
			Toolbar (p);
		}
		ImGui::Dummy (ImVec2(0, ui::Px (10)));
		if (!p) {
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("No panel: the cockpit view is the glass cockpit. Add a panel on the left.");
			ImGui::PopTextWrapPos ();
			ImGui::End ();
			return;
		}
		float tableH = ui::Px (170);
		ImVec2 a0 (x + ui::Px (16), y + ui::Px (66));
		ImVec2 size (w - ui::Px (32), std::max (ui::Px (100), bottom - a0.y - tableH - ui::Px (16)));
		ImGui::GetWindowDrawList ()->AddRectFilled (ImVec2(x, y + ui::Px (52)), ImVec2(x + w, bottom - tableH - ui::Px (6)), ui::Col32 (ui::BACKDROP, 0.55f), ui::Px (10));
		Bench (*p, a0, size);
		// the bindings, on a panel of their own under the bench
		ImVec2 t0 (x, bottom - tableH);
		ImGui::GetWindowDrawList ()->AddRectFilled (t0, ImVec2(x + w, bottom), ui::Col32 (ui::WINDOW, 0.97f), ui::Px (10));
		ImGui::SetCursorScreenPos (ImVec2(t0.x + ui::Px (14), t0.y + ui::Px (12)));
		ImGui::BeginGroup ();
		ImGui::BeginChild ("##btable", ImVec2(w - ui::Px (28), tableH - ui::Px (18)), 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
		DrawBindings (*p, tableH - ui::Px (18));
		ImGui::EndChild ();
		ImGui::EndGroup ();
		ImGui::End ();
	}

	// ---- right: the widget or the panel ---------------------------------------------------

	// a combo's anchor (before it: once open, the last item is in its popup)
	void ComboAnchor (const char *name)
	{
		ImVec2 p = ImGui::GetCursorScreenPos ();
		float w = ImGui::GetContentRegionAvail ().x;
		uianchor::Set (name, p.x + w * 0.5f, p.y + ImGui::GetFrameHeight () * 0.5f);
	}
	// the channel or action of a pick-list's row, dim at its right (Full)
	void Aside (const std::string &t)
	{
		ImVec2 b = ImGui::GetItemRectMax (), a = ImGui::GetItemRectMin ();
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
		ImVec2 ts = ImGui::CalcTextSize (t.c_str ());
		ImGui::GetWindowDrawList ()->AddText (ImVec2(b.x - ts.x - ui::Px (34), (a.y + b.y - ts.y) * 0.5f), ui::Col32 (ui::TEXT_FAINT), t.c_str ()); // (clear of the tick)
		ui::PopFont ();
	}
	void ChoiceCombo (const char *id, const std::string &cur, const std::vector<cm::Choice> &choices, const char *anchor, std::function<void (const cm::Choice &)> pick)
	{
		const vdef::VesselDef &d = Def ();
		std::string preview = cur.empty () ? "nothing yet" : cm::Words (d, cur);
		ImGui::SetNextItemWidth (-FLT_MIN);
		ComboAnchor (anchor);
		bool open = ui::BeginCombo (id, preview.c_str ());
		if (open) {
			std::string group;
			for (const auto &c : choices) {
				if (c.group != group) { group = c.group; ui::TextDim ("%s", group.c_str ()); }
				ImGui::PushID (c.expr.c_str ());
				if (ui::ComboItem (c.words.c_str (), c.expr == cur)) pick (c);
				if (stages::Full ()) Aside (c.expr);
				ImGui::PopID ();
			}
			ui::EndCombo ();
		}
	}

	void InspectWidget (json &wj, const Widget &w)
	{
		State &st = S ();
		const vdef::VesselDef &d = Def ();
		std::string key = std::to_string (st.panel) + "." + w.id + ".";
		Header (TypeIcon (w.type), (std::string (TypeGroup (w.type)) + ": " + Upper (TypeName (w.type))).c_str ());
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted (w.id.c_str ());
		ui::PopFont ();
		ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (64));
		if (ui::IconButton (ICON_LC_COPY, "Duplicate (Ctrl+D)", false)) { st.sel = cm::Duplicate (Def (), st.panel, st.sel); Commit (); return; }
		ImGui::SameLine ();
		if (ui::IconButton (ICON_LC_TRASH_2, "Remove (Delete)", false)) { cm::RemoveWidgets (Def (), st.panel, st.sel); st.sel.clear (); Commit (); return; }
		uianchor::SetItem ("cockpit.remove");
		bool changed = false;
		auto setStr = [&](const char *k, const std::string &v) { if (v.empty ()) wj.erase (k); else wj[k] = v; changed = true; };

		// ---- what it shows or does
		if (w.IsGauge () && w.type != "lamp" && w.type != "warnings") {
			ui::SectionHeader ("Shows");
			FieldLabel ("Value");
			ChoiceCombo ("##value", w.value, cm::GaugeChoices (d), "cockpit.value", [&](const cm::Choice &c) {
				wj["value"] = c.expr;
				wj["range"] = json::array ({ c.lo, c.hi });
				if (!c.unit.empty ()) wj["unit"] = c.unit; else wj.erase ("unit");
				if (w.type == "tape") wj["span"] = std::max (1.0, (c.hi - c.lo) / 25);
				if (w.label.empty () || w.label == Upper (w.type)) wj["label"] = FitLabel (c.words, w);
				changed = true;
			});
			if (stages::Full ()) {
				std::string v = w.value;
				if (Text ("Or an expression", key + "value", v, -FLT_MIN, "cockpit.valuetext", "tank:main * 100")) setStr ("value", v);
			}
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("Any value works: a tank, an engine, a moving part, a switch, a state, speed, height, or a value the ship's script sets.");
			ImGui::PopTextWrapPos ();
		} else if (w.type == "lamp") {
			ui::SectionHeader ("Lights when");
			ChoiceCombo ("##when", w.when, cm::LampChoices (d), "cockpit.when", [&](const cm::Choice &c) {
				wj["when"] = c.expr;
				if (w.label.empty () || w.label == "LAMP") wj["label"] = FitLabel (c.words, w);
				changed = true;
			});
			if (stages::Full ()) { std::string v = w.when; if (Text ("Or a condition", key + "when", v, -FLT_MIN, "cockpit.whentext", "tank:main < 0.1")) setStr ("when", v); }
		} else if (w.type == "warnings") {
			ui::SectionHeader ("Its lamps");
			std::vector<cm::Choice> lc = cm::LampChoices (d);
			for (size_t i = 0; i < w.cells.size (); i++) {
				ImGui::PushID ((int)i);
				std::string lab = w.cells[i].label;
				if (Text ("", key + "cell" + std::to_string (i), lab, Half ())) { wj["cells"][i]["label"] = lab; changed = true; }
				NextColumn ();
				ImGui::BeginGroup ();
				ChoiceCombo ("##cw", w.cells[i].when, lc, ("cockpit.cell" + std::to_string (i)).c_str (), [&](const cm::Choice &c) { wj["cells"][i]["when"] = c.expr; changed = true; });
				ImGui::EndGroup ();
				ImGui::PopID ();
			}
			if (ui::SecondaryButton (ICON_LC_PLUS "  Lamp")) { wj["cells"].push_back ({ { "label", "CELL " + std::to_string (w.cells.size () + 1) } }); changed = true; }
		} else if (w.IsControl ()) {
			ui::SectionHeader ("Does");
			std::vector<cm::Doing> dc = cm::ControlChoices (d);
			std::string cur = !w.action.empty () ? w.action : w.sets;
			std::string preview = cur.empty () ? std::string ("nothing yet") : cm::Words (d, cur);
			ImGui::SetNextItemWidth (-FLT_MIN);
			ComboAnchor ("cockpit.does");
			bool open = ui::BeginCombo ("##does", preview.c_str ());
			if (open) {
				for (const auto &x : dc) {
					if (w.type == "knob" && !x.action.empty ()) continue;
					if (w.type == "lever" && !x.action.empty ()) continue;
					ImGui::PushID ((x.action + "|" + x.sets).c_str ());
					bool picked = ui::ComboItem (x.words.c_str (), (!x.action.empty () && x.action == w.action) || (!x.sets.empty () && x.sets == w.sets));
					if (stages::Full ()) Aside (x.action.empty () ? x.sets : "action " + x.action);
					if (picked) {
						wj.erase ("action"); wj.erase ("sets"); wj.erase ("values"); wj.erase ("labels");
						if (!x.action.empty ()) wj["action"] = x.action; else wj["sets"] = x.sets;
						if (!x.values.empty () && (w.type == "knob")) { wj["values"] = x.values; wj["labels"] = x.labels; }
						if (w.label.empty () || w.label == Upper (w.type) || w.label == "GUARD") wj["label"] = FitLabel (x.words, w);
						changed = true;
					}
					ImGui::PopID ();
				}
				ui::EndCombo ();
			}
			if (w.type == "switch" || w.type == "guarded") {
				bool inv = w.invert;
				if (ui::Toggle ("Down when on (a gear lever)", &inv)) { if (inv) wj["invert"] = true; else wj.erase ("invert"); changed = true; }
			}
			if (stages::Full ()) {
				std::string lit = w.lit;
				if (w.type == "button" && Text ("Lit while", key + "lit", lit, -FLT_MIN, nullptr, "nav:killrot")) setStr ("lit", lit);
				std::string en = w.enabledWhen;
				if (Text ("Works only while", key + "enabled", en, -FLT_MIN, nullptr, "switch:arm")) setStr ("enabledWhen", en);
			}
		} else if (w.type == "mfd") {
			ui::SectionHeader ("Shows");
			FieldLabel ("MFD");
			static const char *slots[] = { "left", "right", "user1", "user2", "user3", "user4" };
			ImGui::SetNextItemWidth (-FLT_MIN);
			if (ui::BeginCombo ("##slot", w.slot.c_str ())) {
				for (const char *sl : slots) if (ui::ComboItem (sl, w.slot == sl)) { wj["slot"] = sl; changed = true; }
				ui::EndCombo ();
			}
			ui::TextDim ("A real MFD: its modes and buttons as in the glass cockpit.");
		} else if (w.type == "attitude") {
			ui::SectionHeader ("Shows");
			ui::TextDim ("The ship's attitude over the horizon: pitch, bank, heading.");
		}

		// ---- its face
		ui::SectionHeader ("Face");
		if (w.type != "attitude" && w.type != "mfd") {
			std::string lab = w.type == "label" ? (w.text.empty () ? w.label : w.text) : w.label;
			if (Text (w.type == "label" ? "Text" : "Label", key + "label", lab, w.IsGauge () && w.type != "lamp" && w.type != "warnings" ? Half () : -FLT_MIN, "cockpit.label")) {
				setStr (w.type == "label" ? "text" : "label", lab);
			}
			if (w.IsGauge () && w.type != "lamp" && w.type != "warnings") {
				NextColumn ();
				std::string u = w.unit;
				if (Text ("Unit", key + "unit", u, -FLT_MIN)) setStr ("unit", u);
				double lo = w.lo, hi = w.hi;
				bool done = Num ("Scale from", &lo, "%g", 1, -1e9, 1e9, Half ());
				NextColumn ();
				done |= Num ("to", &hi, "%g", 1, -1e9, 1e9, -FLT_MIN);
				if (done && hi > lo) { wj["range"] = json::array ({ lo, hi }); changed = true; }
				auto zone = [&](const char *k, const char *label, const std::optional<double> &v, float width) {
					std::string t = v ? Fmt ("%g", *v) : std::string ();
					if (Text (label, key + k, t, width, nullptr, "none")) { if (t.empty ()) wj.erase (k); else wj[k] = std::atof (t.c_str ()); changed = true; }
				};
				zone ("amberBelow", "Amber below", w.amberBelow, Half ()); NextColumn (); zone ("redBelow", "Red below", w.redBelow, -FLT_MIN);
				if (stages::Full ()) { zone ("amberAbove", "Amber above", w.amberAbove, Half ()); NextColumn (); zone ("redAbove", "Red above", w.redAbove, -FLT_MIN); }
				if (w.type == "number") { double dc = w.decimals; if (Num ("Decimals", &dc, "%.0f", 0.1, 0, 6, Half ())) { wj["decimals"] = (int)dc; changed = true; } }
				if (w.type == "dial" || w.type == "bar") { double tk = w.ticks; if (Num ("Marks", &tk, "%.0f", 0.1, 1, 20, Half ())) { wj["ticks"] = (int)tk; changed = true; } }
			}
		}
		if (w.type == "button") {
			FieldLabel ("Colour");
			static const char *styles[] = { "grey", "red", "green", "amber", "blue" };
			int si = 0;
			for (int i = 0; i < 5; i++) if (w.style == styles[i]) si = i;
			ImGui::SetNextItemWidth (-FLT_MIN);
			if (ui::Segmented ("##style", styles, 5, &si)) { wj["style"] = styles[si]; changed = true; }
		}
		if (w.type == "lamp" || w.type == "number") {
			FieldLabel ("Light");
			static const char *cols[] = { "amber", "red", "green", "white", "blue" };
			int ci = w.type == "number" ? 2 : 0;
			for (int i = 0; i < 5; i++) if (w.colour == cols[i]) ci = i;
			ImGui::SetNextItemWidth (-FLT_MIN);
			if (ui::Segmented ("##colour", cols, 5, &ci)) { wj["colour"] = cols[ci]; changed = true; }
		}
		if (w.type == "switch") {
			FieldLabel ("Positions");
			static const char *pos[] = { "2", "3" };
			int pi = w.positions == 3 ? 1 : 0;
			ImGui::SetNextItemWidth (Half ());
			if (ui::Segmented ("##positions", pos, 2, &pi)) { if (pi) wj["positions"] = 3; else wj.erase ("positions"); wj.erase ("labels"); wj.erase ("values"); changed = true; }
		}

		// ---- its place
		ui::SectionHeader ("Place");
		double x = w.x, y = w.y, ww = w.w, hh = w.h;
		bool done = Num ("Left", &x, "%.0f", 1, 0, 8192, Half (), "cockpit.x");
		NextColumn ();
		done |= Num ("Top", &y, "%.0f", 1, 0, 8192, -FLT_MIN, "cockpit.y");
		done |= Num (w.type == "label" ? "Text height" : "Width", w.type == "label" ? &hh : &ww, "%.0f", 1, 8, 8192, Half ());
		if (w.type != "label") { NextColumn (); done |= Num ("Height", &hh, "%.0f", 1, 8, 8192, -FLT_MIN); }
		if (done) { cm::Place (Def (), st.panel, w.id, x, y, ww, hh); changed = true; }
		if (changed) Commit ();
	}

	void InspectPanel (json &pj, const ck::Panel &p, const ck::Cockpit &c)
	{
		State &st = S ();
		std::string key = "panel" + std::to_string (st.panel) + ".";
		Header (ICON_LC_LAYOUT_DASHBOARD, "PANEL");
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted ((p.title.empty () ? p.id : p.title).c_str ());
		ui::PopFont ();
		if (pj.contains ("from")) {
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("The kit's default panel for %s: any change makes it the ship's own (and the kit leaves it alone).", pj["from"].is_string () ? pj["from"].get<std::string> ().c_str () : "the pod");
			ImGui::PopTextWrapPos ();
		}
		bool changed = false;
		std::string title = p.title;
		if (Text ("Title", key + "title", title, -FLT_MIN, "cockpit.panel.title")) { pj["title"] = title; changed = true; }
		double w = p.w, h = p.h, mm = p.mmPerUnit;
		bool done = Num ("Width", &w, "%.0f", 1, 100, 8192, Half ());
		NextColumn ();
		done |= Num ("Height", &h, "%.0f", 1, 50, 8192, -FLT_MIN);
		done |= Num ("mm a unit", &mm, "%.3f", 0.001, 0.05, 5, Half ());
		NextColumn ();
		ImGui::BeginGroup ();
		FieldLabel ("Its real size");
		ui::TextDim ("%.0f x %.0f mm", w * mm, h * mm);
		ImGui::EndGroup ();
		if (done) { pj["size"] = json::array ({ std::round (w), std::round (h) }); pj["mmPerUnit"] = mm; changed = true; }
		FieldLabel ("Where");
		static const char *places[] = { "Under the window", "Overhead" };
		int pl = p.above.empty () ? 0 : 1;
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::Segmented ("##place", places, 2, &pl)) {
			std::string v = c.views.empty () ? "pilot" : c.views[0].id;
			pj.erase ("below"); pj.erase ("above");
			pj[pl ? "above" : "below"] = v;
			changed = true;
		}
		FieldLabel ("Look");
		static const char *looks[] = { "Classic", "Flat" };
		int lk = p.style == "dark" ? 1 : 0;
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::Segmented ("##look", looks, 2, &lk)) { pj["style"] = lk ? "dark" : "grey"; changed = true; }
		uianchor::SetItem ("cockpit.panel.look");
		ui::SectionHeader ("Lit and dimmed");
		FieldLabel ("Backlit while");
		std::string bl = p.backlight.empty () ? std::string ("never (unlit)") : cm::Words (Def (), p.backlight);
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo ("##backlight", bl.c_str ())) {
			if (ui::ComboItem ("never (unlit)", p.backlight.empty ())) { pj.erase ("backlight"); changed = true; }
			if (ui::ComboItem ("always", p.backlight == "true")) { pj["backlight"] = "true"; changed = true; }
			for (const auto &s : Def ().switches) {
				std::string e = "switch:" + s.id;
				if (ui::ComboItem ((s.label.empty () ? s.id : s.label).c_str (), p.backlight == e)) { pj["backlight"] = e; changed = true; }
			}
			ui::EndCombo ();
		}
		ImGui::Dummy (ImVec2(0, ui::Px (10)));
		if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove the panel")) { cm::RemovePanel (Def (), st.panel); st.panel = std::max (0, st.panel - 1); st.sel.clear (); Edited (); return; }
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		ImGui::PushTextWrapPos (0);
		ui::TextDim ("Click a widget to change it; Shift+click picks several to align and space with the bar above the panel.");
		ImGui::PopTextWrapPos ();
		if (changed) Commit ();
	}

	void DrawRight (const stages::Layout &l)
	{
		State &st = S ();
		float y = l.top + l.m;
		if (!BeginArea ("##cright", ImVec2(l.ds.x - l.m - l.rw, y), ImVec2(l.rw, l.ds.y - y - l.m))) { ImGui::End (); return; }
		ck::Cockpit c = Read ();
		if (st.textOf != std::to_string (st.panel) + "|" + (st.sel.empty () ? std::string () : st.sel[0])) { st.text.clear (); st.textOf = std::to_string (st.panel) + "|" + (st.sel.empty () ? std::string () : st.sel[0]); }
		if (st.panel >= (int)c.panels.size ()) {
			Header (ICON_LC_GAUGE, "COCKPIT");
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("In flight F8 goes from the glass cockpit to the ship's panels and the outside view. "
				"A panel is a plate of instruments and switches, each tied to the ship: its tanks, engines, gear, switches.");
			ImGui::PopTextWrapPos ();
			ImGui::End ();
			return;
		}
		const ck::Panel &p = c.panels[st.panel];
		json *sel = SelJson ();
		const Widget *w = sel ? p.Find (st.sel[0]) : nullptr;
		if (sel && w) InspectWidget (*sel, *w);
		else if (st.sel.size () > 1) {
			Header (ICON_LC_SQUARE_DASHED, "SELECTED");
			ui::TextDim ("%d widgets: align and space them with the bar above the panel; Delete removes them.", (int)st.sel.size ());
		} else if (json *pj = cm::PanelJson (Def (), st.panel)) InspectPanel (*pj, p, c);
		ImGui::End ();
	}

	void Keys ()
	{
		State &st = S ();
		ImGuiIO &io = ImGui::GetIO ();
		if (io.WantTextInput || st.tryIt || st.sel.empty ()) return;
		if (ImGui::IsKeyPressed (ImGuiKey_Delete)) { cm::RemoveWidgets (Def (), st.panel, st.sel); st.sel.clear (); Commit (); }
		else if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_D)) { st.sel = cm::Duplicate (Def (), st.panel, st.sel); Commit (); }
	}

	// a widget from the palette, dragged: drawn at the mouse, added where it is let go on the bench
	void PaletteDrag ()
	{
		State &st = S ();
		if (st.drag != State::PALETTE) return;
		ImGuiIO &io = ImGui::GetIO ();
		ck::Cockpit c = Read ();
		if (st.panel >= (int)c.panels.size ()) { st.drag = State::NONE; return; }
		const ck::Panel &p = c.panels[st.panel];
		double w, h;
		ck::DefaultSize (st.dragType, w, h);
		if (w <= 0) w = st.dragType == "label" ? 80 : 300;
		if (h <= 0) h = st.dragType == "warnings" ? 88 : 100;
		ImVec2 m = io.MousePos;
		ImDrawList *dl = ImGui::GetForegroundDrawList ();
		ImVec2 a (m.x - (float)(w * st.s * 0.5), m.y - (float)(h * st.s * 0.5)), b (a.x + (float)(w * st.s), a.y + (float)(h * st.s));
		dl->AddRectFilled (a, b, ui::Col32 (ui::ACCENT, 0.18f), ui::Px (4));
		dl->AddRect (a, b, ui::Col32 (ui::ACCENT), ui::Px (4), 0, 1.5f);
		dl->AddText (ImVec2(a.x + ui::Px (6), a.y + ui::Px (4)), ui::Col32 (ui::TEXT), TypeName (st.dragType));
		if (ImGui::IsMouseDown (0)) return;
		st.drag = State::NONE;
		if (m.x < st.img0.x || m.x > st.img1.x || m.y < st.img0.y || m.y > st.img1.y) return;
		double u = (m.x - st.img0.x) / st.s - w / 2, v = (m.y - st.img0.y) / st.s - h / 2;
		if (st.grid) { u = cm::Snap (u, st.gridStep); v = cm::Snap (v, st.gridStep); }
		std::string id = cm::AddWidget (Def (), st.panel, st.dragType, u, v);
		if (!id.empty ()) { Select (id, false); Commit (); }
		(void)p;
	}
}

void Draw (const stages::Layout &l)
{
	DrawLeft (l);
	DrawMiddle (l);
	DrawRight (l);
	PaletteDrag ();
	Keys ();
}

void Close ()
{
	State &st = S ();
	if (st.surf) oapiDestroySurface (st.surf);
	st.surf = nullptr;
	st.sw = st.sh = 0;
	st.canvas.reset ();
	st.drag = State::NONE;
	st.held.clear ();
	st.exprs.clear ();
}

} // namespace cockpitui
} // namespace creator
