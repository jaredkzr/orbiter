// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stages] Creator mode: the rail of workbenches and the Stages workbench
// (Stages.h): the stage cards with their burn figures and the delta-v bar
// against the author's mark (left), the brackets and the steps' marks in
// the view, the sequence strip (bottom), the selected step (right); the
// workbenches still to come (Build, Cockpit, Flights).
// =======================================================================

#include "Stages.h"
#include "FlightsUI.h" // [flights]
#include "CockpitUI.h" // [cockpit]
#include "PlainWords.h" // [guided]
#include "Build.h" // [build]
#include "Viewport.h"
#include "VesselDefExpr.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

namespace creator {
namespace stages {

bool PieceBox (int piece, Vec3 &lo, Vec3 &hi); // (StagesSession.cpp)

namespace {
	using vdef::json;
	namespace vs = vdef::stack;

	// the groups' colours: the ship cyan, then amber, green, violet, rose, yellow
	ImU32 GCol (int i, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32 (ui::Srgb (ColourRgb (i), a)); }
	ImVec4 GColV (int i, float a = 1.0f) { return ui::Srgb (ColourRgb (i), a); }

	struct UiState {
		int selStep = -1, selGroup = -1;
		int lastStep = -2;         // (the text buffers' step)
		char label[128] = "", autoW[256] = "", enabled[256] = "";
		std::string markCls;       // (the mark's class, read once)
		float mark = 0;            // [km/s] 0 none
		char markLabel[64] = "";
		int dragFrom = -1;
	};
	UiState &U () { static UiState u; return u; }

	std::string Fmt (const char *f, double v) { char b[96]; snprintf (b, sizeof(b), f, v); return b; }
	std::string Mass (double kg) { return kg >= 1000 ? Fmt ("%.1f t", kg / 1000) : Fmt ("%.0f kg", kg); }
	std::string Dv (double v) { return Fmt ("%.2f km/s", v / 1000); }
	std::string Time (double s)
	{
		if (s >= 60) { char b[64]; snprintf (b, sizeof(b), "%d min %02d s", (int)(s / 60), (int)std::fmod (s, 60.0)); return b; }
		return Fmt ("%.0f s", s);
	}

	bool BeginArea (const char *id, ImVec2 pos, ImVec2 size, float alpha = 0.96f, ImGuiWindowFlags extra = 0)
	{
		ImGui::SetNextWindowPos (pos);
		ImGui::SetNextWindowSize (size);
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, alpha));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | extra);
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor (2);
		return r;
	}
	void FieldLabel (const char *text, const char *right = nullptr)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		if (right) {
			ImGui::SameLine (ImGui::GetContentRegionMax().x - ImGui::CalcTextSize (right).x);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_FAINT));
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
	void Mono (const char *t, ui::Colour c = ui::TEXT, float size = ui::SIZE_SMALL)
	{
		ui::PushFont (ui::GetFonts().mono, size);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
		ImGui::TextUnformatted (t);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	float Half () { return (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f; }
	void NextColumn ()
	{
		float y = ImGui::GetItemRectMin().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, y));
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f;
	}
	/// A number, committed when let go (*done)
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

	// [guided] a step's conditions in plain words: a stage's tank empty, a height, a time, the ship's own
	std::vector<cockpit::Choice> StepChoices (const Model &m)
	{
		std::vector<cockpit::Choice> c;
		for (const auto &p : m.pieces) {
			if (p.id == "ship" || !p.def || p.group < 0 || p.group >= (int)m.groups.size ()) continue;
			for (const auto &t : p.def->tanks)
				c.push_back ({ "stack:" + p.id + ".tank:" + t.id + " <= 0", m.groups[p.group].title + ": its tank " + t.id + " empty", "", 0, 1, "Stages" });
		}
		c.push_back ({ "alt > 50000", "Above 50 km", "", 0, 1, "Height and time" });
		c.push_back ({ "alt > 100000", "Above 100 km", "", 0, 1, "Height and time" });
		c.push_back ({ "apoapsis > 150000", "Highest point (apoapsis) above 150 km", "", 0, 1, "Height and time" });
		c.push_back ({ "met > 60", "A minute after lift-off", "", 0, 1, "Height and time" });
		c.push_back ({ "dynp < 1000", "Out of the thick air (under 1 kPa)", "", 0, 1, "Height and time" });
		if (!m.pieces.empty () && m.pieces[0].def)
			for (const auto &x : cockpit::LampChoices (*m.pieces[0].def)) c.push_back (x);
		return c;
	}

	// ---- the ship's sequence and stack as written (H().doc is the ship's in Stages) ----

	json &SeqJson ()
	{
		json &x = H().doc.def.extra;
		if (!x.contains ("sequence") || !x["sequence"].is_array ()) x["sequence"] = json::array ();
		return x["sequence"];
	}
	void SetStep (int i, const vs::Step &st)
	{
		json &q = SeqJson ();
		if (i < 0 || i >= (int)q.size ()) return;
		q[i] = StepJson (st, q[i]);
		Edited ();
	}
	std::string NewStepId (const std::string &base)
	{
		std::string id = base;
		const auto &steps = M().steps;
		for (int k = 2; std::any_of (steps.begin (), steps.end (), [&](const vs::Step &s) { return s.id == id; }); k++) id = base + std::to_string (k);
		return id;
	}
	// the group a step is about (its colour): the one it separates, else the one it fires; -1 none
	int StepGroup (const Model &m, const vs::Step &st)
	{
		for (const auto &e : st.effects)
			if (e.op == "separate")
				for (const auto &t : e.targets) for (const auto &p : m.pieces) if (p.joint == t) return p.group;
		for (const auto &e : st.effects)
			if (e.op == "ignite") for (const auto &t : e.targets) { int g = m.GroupOfMember (t); if (g >= 0) return g; if (t == "ship") return 0; }
		for (const auto &e : st.effects) if (e.op == "jettison") return 0;
		return -1;
	}
	const char *StepIcon (const vs::Step &st)
	{
		for (const auto &e : st.effects) if (e.op == "separate") return ICON_LC_UNLINK;
		for (const auto &e : st.effects) if (e.op == "jettison") return ICON_LC_PACKAGE_OPEN;
		for (const auto &e : st.effects) if (e.op == "ignite") return ICON_LC_FLAME;
		for (const auto &e : st.effects) if (e.op == "action") return ICON_LC_KEYBOARD;
		return ICON_LC_TIMER;
	}

	// ---- the author's delta-v mark (Config/Creator/<Class>.cfg: "Mark <km/s> <label>") ----

	std::string MarkFile () { return "Config/Creator/" + H().cls + ".cfg"; }
	void ReadMark ()
	{
		UiState &u = U();
		if (u.markCls == H().cls) return;
		u.markCls = H().cls;
		u.mark = 0, u.markLabel[0] = 0;
		std::string f = MarkFile ();
		for (char &c : f) if (c == '/' && &c > &f[15]) c = '_'; // (a member-like class "A/B": one file)
		std::ifstream in (f);
		std::string line;
		while (std::getline (in, line))
			if (line.compare (0, 5, "Mark ") == 0) {
				char lab[64] = "";
				float v = 0;
				if (sscanf (line.c_str () + 5, "%f %63[^\n]", &v, lab) >= 1) u.mark = v, snprintf (u.markLabel, sizeof(u.markLabel), "%s", lab);
			}
	}
	void WriteMark ()
	{
		UiState &u = U();
		std::error_code ec;
		std::filesystem::create_directories ("Config/Creator", ec);
		std::string f = MarkFile ();
		for (char &c : f) if (c == '/' && &c > &f[15]) c = '_';
		std::ofstream o (f);
		o << "Mark " << u.mark << " " << u.markLabel << "\n";
	}
}

// =======================================================================
// The rail

float RailWidth () { return ui::Px (76) + ui::Px (8); }

void DrawRail (const Layout &l)
{
	const ui::Fonts &f = ui::GetFonts ();
	float w = ui::Px (76);
	ImVec2 p (l.m, l.top + l.m);
	ImGui::PushStyleVar (ImGuiStyleVar_WindowMinSize, ImVec2(ui::Px (40), ui::Px (40))); // (narrower than the theme's least)
	bool open = BeginArea ("##hrail", p, ImVec2(w, l.ds.y - p.y - l.m), 0.96f);
	ImGui::PopStyleVar ();
	if (!open) { ImGui::End (); return; }
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	static const struct { Bench b; const char *icon, *name, *what; } benches[] = {
		{ BUILD, ICON_LC_BLOCKS, "Build", "The ship's body from the parts kit: the bin, symmetry, sizes" }, // [build]
		{ SYSTEMS, ICON_LC_SLIDERS_HORIZONTAL, "Systems", "Everything on the ship: engines, tanks, gear, docks, lights, behaviour" },
		{ STAGES, ICON_LC_LAYERS, "Stages", "What leaves when: the stages, the sequence, delta-v per stage" },
		{ COCKPIT, ICON_LC_GAUGE, "Cockpit", "Panels, views and keys" }, // [cockpit]
		{ FLIGHTS, ICON_LC_CHART_LINE, "Flights", "Test flights and tuning" }, // [flights]
	};
	float bw = w - 2 * ui::Px (8), bh = ui::Px (64);
	float x0 = p.x + ui::Px (8);
	float y = p.y + ui::Px (10);
	for (const auto &b : benches) {
		bool on = GetBench () == b.b;
		bool coming = false; // [build] (Build is here) [flights] (and Flights) [cockpit] (and Cockpit)
		ImGui::SetCursorScreenPos (ImVec2(x0, y));
		ImGui::PushID (b.name);
		if (ImGui::InvisibleButton ("##b", ImVec2(bw, bh))) SetBench (b.b);
		bool hov = ImGui::IsItemHovered ();
		uianchor::SetItem ((std::string ("hangar.rail.") + b.name).c_str());
		if (hov) ImGui::SetTooltip ("%s", b.what);
		ImGui::PopID ();
		if (on) {
			dl->AddRectFilled (ImVec2(x0, y), ImVec2(x0 + bw, y + bh), ui::Col32 (ui::ACCENT, 0.18f), ui::Px (8));
			dl->AddRectFilled (ImVec2(p.x + ui::Px (1), y + ui::Px (12)), ImVec2(p.x + ui::Px (4), y + bh - ui::Px (12)), ui::Col32 (ui::ACCENT), ui::Px (2));
		} else if (hov) dl->AddRectFilled (ImVec2(x0, y), ImVec2(x0 + bw, y + bh), ui::Col32 (ui::RAISED_HOVER, 0.6f), ui::Px (8));
		ImU32 col = on ? ui::Col32 (ui::ACCENT) : ui::Col32 (coming ? ui::TEXT_FAINT : ui::TEXT_DIM);
		ui::PushFont (f.medium, ui::SIZE_LARGE + 3);
		ImVec2 is = ImGui::CalcTextSize (b.icon);
		dl->AddText (ImVec2(x0 + (bw - is.x) * 0.5f, y + ui::Px (10)), col, b.icon);
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		ImVec2 ts = ImGui::CalcTextSize (b.name);
		dl->AddText (ImVec2(x0 + (bw - ts.x) * 0.5f, y + bh - ts.y - ui::Px (8)), col, b.name);
		ui::PopFont ();
		y += bh + ui::Px (6);
	}
	// the level, at the foot: a two-way switch, labelled, "Guided | Full" (one click on the side
	// not lit changes it; the lit side does nothing - no change by accident)
	bool full = Full ();
	float sh = ui::Px (30), cap = ui::Px (18);
	float fy = p.y + (l.ds.y - p.y - l.m) - cap - 2 * sh - ui::Px (14);
	ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
	{
		const char *t = "Level";
		ImVec2 ts = ImGui::CalcTextSize (t);
		dl->AddText (ImVec2(x0 + (bw - ts.x) * 0.5f, fy), ui::Col32 (ui::TEXT_FAINT), t);
	}
	ui::PopFont ();
	float sy = fy + cap;
	dl->AddRect (ImVec2(x0, sy), ImVec2(x0 + bw, sy + 2 * sh), ui::Col32 (ui::LINE, 0.9f), ui::Px (7));
	static const struct { bool full; const char *icon, *name, *tip; } sides[2] = {
		{ false, ICON_LC_GRADUATION_CAP, "Guided", "Guided: steps, plain words, the main choices" },
		{ true, ICON_LC_HASH, "Full", "Full: every number, no guide" },
	};
	for (int i = 0; i < 2; i++) {
		float y0 = sy + i * sh;
		bool on = sides[i].full == full;
		ImGui::SetCursorScreenPos (ImVec2(x0, y0));
		ImGui::PushID (i);
		if (ImGui::InvisibleButton ("##level", ImVec2(bw, sh)) && !on) SetFull (sides[i].full);
		ImGui::PopID ();
		uianchor::SetItem ((std::string ("hangar.rail.level.") + sides[i].name).c_str());
		bool hov = ImGui::IsItemHovered ();
		if (hov) ImGui::SetTooltip ("%s%s", sides[i].tip, on ? "" : "\nClick to change to it");
		if (on) dl->AddRectFilled (ImVec2(x0 + ui::Px (2), y0 + ui::Px (2)), ImVec2(x0 + bw - ui::Px (2), y0 + sh - ui::Px (2)), ui::Col32 (ui::ACCENT, 0.22f), ui::Px (6));
		else if (hov) dl->AddRectFilled (ImVec2(x0 + ui::Px (2), y0 + ui::Px (2)), ImVec2(x0 + bw - ui::Px (2), y0 + sh - ui::Px (2)), ui::Col32 (ui::RAISED_HOVER, 0.6f), ui::Px (6));
		ImU32 col = on ? ui::Col32 (ui::ACCENT) : ui::Col32 (ui::TEXT_DIM);
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		std::string label = std::string (sides[i].icon) + " " + sides[i].name;
		ImVec2 ts = ImGui::CalcTextSize (label.c_str ());
		dl->AddText (ImVec2(x0 + (bw - ts.x) * 0.5f, y0 + (sh - ts.y) * 0.5f), col, label.c_str ());
		ui::PopFont ();
	}
	dl->AddLine (ImVec2(x0, fy - ui::Px (8)), ImVec2(x0 + bw, fy - ui::Px (8)), ui::Col32 (ui::DIVIDER), 1.0f);
	ImGui::End ();
}

bool ShowMarks () { return GetBench () == SYSTEMS; }

void DrawOutlinerBanner ()
{
	if (!Staged ()) return;
	const Model &m = M();
	const std::string &act = Active ();
	// which definition: the ship's, or one of its members' (by class)
	std::string shown = "The ship  (" + H().cls + ")";
	std::vector<std::pair<std::string, std::string>> items; // class, label
	items.push_back ({ "", shown });
	for (const auto &g : m.groups) {
		if (g.ship) continue;
		const Piece &p = m.pieces[g.pieces[0]];
		if (std::any_of (items.begin (), items.end (), [&](const auto &x) { return x.first == p.cls; })) continue;
		std::string lab = g.title + (g.pieces.size () > 1 ? " x" + std::to_string (g.pieces.size ()) : std::string ()) + "  (" + p.cls + ")";
		items.push_back ({ p.cls, lab });
		if (p.cls == act) shown = lab;
	}
	FieldLabel ("Definition");
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ui::BeginCombo ("##hdefsel", shown.c_str())) {
		for (const auto &it : items)
			if (ui::ComboItem (it.second.c_str(), it.first == act)) Activate (it.first);
		ui::EndCombo ();
	}
	uianchor::SetItem ("hangar.definition");
	ImGui::Dummy (ImVec2(0, ui::Px (4)));
}

// =======================================================================
// The workbenches to come

namespace {
	void DrawComing (const Layout &l)
	{
		const ui::Fonts &f = ui::GetFonts ();
		float x = l.m + RailWidth (), y = l.top + l.m;
		Bench b = GetBench ();
		const char *icon = b == BUILD ? ICON_LC_BLOCKS : b == COCKPIT ? ICON_LC_GAUGE : ICON_LC_CHART_LINE;
		const char *title = b == BUILD ? "Build" : b == COCKPIT ? "Cockpit" : "Flights";
		const char *what = b == BUILD
			? "The ship's body: parts from the kit snapped node to node, mirror and radial symmetry, hulls shaped by sections. "
			  "It comes with the parts kit."
			: b == COCKPIT
			? "Panels, views and keys: a panel's layout on its bench, the widget palette, each widget's binding to the ship's channels."
			: "Test flights and tuning: each flight's report, plots against the flight before, goals, what changed, fly again.";
		if (BeginArea ("##hcoming", ImVec2(x, y), ImVec2(l.lw - RailWidth (), l.ds.y - y - l.m))) {
			ui::PushFont (f.medium, ui::SIZE_LARGE + 6);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_FAINT));
			ImGui::TextUnformatted (icon);
			ImGui::PopStyleColor ();
			ui::PopFont ();
			ui::PushFont (f.strong, ui::SIZE_LARGE);
			ImGui::TextUnformatted (title);
			ui::PopFont ();
			ImGui::Dummy (ImVec2(0, ui::Px (2)));
			ui::Badge ("Coming", ui::TEXT_DIM);
			ImGui::Dummy (ImVec2(0, ui::Px (6)));
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("%s", what);
			ImGui::Dummy (ImVec2(0, ui::Px (6)));
			ui::TextDim ("Systems has everything on the ship today; Stages, what leaves when.");
			ImGui::PopTextWrapPos ();
			ImGui::Dummy (ImVec2(0, ui::Px (10)));
			if (ui::SecondaryButton (ICON_LC_SLIDERS_HORIZONTAL "  Systems", ImVec2(-FLT_MIN, 0))) SetBench (SYSTEMS);
		}
		ImGui::End ();
		if (BeginArea ("##hcomingr", ImVec2(l.ds.x - l.m - l.rw, y), ImVec2(l.rw, l.ds.y - y - l.m))) {
			Header (icon, "NOTHING HERE YET");
			ImGui::PushTextWrapPos (0);
			ui::TextDim ("This workbench is still to come. Save and Fly work from every workbench.");
			ImGui::PopTextWrapPos ();
		}
		ImGui::End ();
	}
}

// =======================================================================
// Stages: the cards, on the left

namespace {
	void DrawCards (const Layout &l)
	{
		const ui::Fonts &f = ui::GetFonts ();
		const Model &m = M();
		UiState &u = U();
		float x = l.m + RailWidth (), y = l.top + l.m, w = l.lw - RailWidth ();
		if (!BeginArea ("##hstages", ImVec2(x, y), ImVec2(w, l.ds.y - y - l.m))) { ImGui::End (); return; }
		ui::PushFont (f.strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted ("Stages");
		ui::PopFont ();
		ImGui::PushTextWrapPos (0);
		ui::TextDim (m.Staged () ? "Each colour is a vessel of its own once it leaves. Until then they fly as one."
			: !m.drops.empty () ? "Each press of Space runs the next step: the parts it drops fall away (as debris). Until then they fly as one." // [impl16]
			: "This ship is one vessel: nothing leaves it yet. Decouplers make the stages: place one, and the steps that drop what hangs from it are written here.");
		ImGui::PopTextWrapPos ();
		ImGui::Dummy (ImVec2(0, ui::Px (4)));
		bool full = Full ();
		ImGui::BeginChild ("##hcards", ImVec2(0, -ui::Px (190)), ImGuiChildFlags_None);
		for (size_t gi = 0; gi < m.groups.size (); gi++) {
			const Group &g = m.groups[gi];
			const Piece &p0 = m.pieces[g.pieces[0]];
			ImGui::PushID ((int)gi);
			bool sel = u.selGroup == (int)gi;
			int lines = 2 + (g.burns ? 1 : 0) + (full && g.burns ? 1 : 0);
			float ch = ui::Px (40) + lines * ui::Px (19);
			ImVec2 c0 = ImGui::GetCursorScreenPos ();
			float cw = ImGui::GetContentRegionAvail().x;
			ImGui::SetNextItemAllowOverlap (); // (its pencil on top)
			ImGui::InvisibleButton ("##card", ImVec2(cw, ch));
			if (ImGui::IsItemClicked ()) u.selGroup = sel ? -1 : (int)gi;
			uianchor::SetItem (("hangar.stage." + std::to_string (gi)).c_str());
			bool hov = ImGui::IsItemHovered ();
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			dl->AddRectFilled (c0, ImVec2(c0.x + cw, c0.y + ch), ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, sel ? 0.95f : 0.7f), ui::Px (8));
			if (sel) dl->AddRect (c0, ImVec2(c0.x + cw, c0.y + ch), ui::Col32 (ui::ACCENT), ui::Px (8), 0, 1.5f);
			dl->AddRectFilled (ImVec2(c0.x + ui::Px (2), c0.y + ui::Px (8)), ImVec2(c0.x + ui::Px (6), c0.y + ch - ui::Px (8)), GCol (g.colour), ui::Px (2));
			float tx = c0.x + ui::Px (16), ty = c0.y + ui::Px (10);
			std::string title = g.title + (g.pieces.size () > 1 ? "  x" + std::to_string (g.pieces.size ()) : std::string ());
			ui::PushFont (f.strong, ui::SIZE_BODY);
			dl->AddText (ImVec2(tx, ty), ui::Col32 (ui::TEXT), title.c_str());
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL - 1);
			std::string cls = p0.cls;
			ImVec2 cs = ImGui::CalcTextSize (cls.c_str());
			dl->AddText (ImVec2(c0.x + cw - cs.x - ui::Px (36), ty + ui::Px (2)), ui::Col32 (ui::TEXT_DIM), cls.c_str());
			float ly = ty + ui::Px (26);
			auto line = [&](const std::string &t, ui::Colour c = ui::TEXT) {
				dl->AddText (ImVec2(tx, ly), ui::Col32 (c), t.c_str());
				ly += ui::Px (19);
			};
			if (g.burns) {
				double dv = g.seaLevel ? g.dvSl : g.dvVac;
				std::string a = "dv " + Dv (dv) + "   TWR " + Fmt ("%.2f", g.twr);
				if (!g.with.empty ()) {
					a += "   (with ";
					for (size_t k = 0; k < g.with.size (); k++) {
						std::string n = m.groups[g.with[k]].title;
						if (!m.groups[g.with[k]].ship) n[0] = (char)std::tolower ((unsigned char)n[0]);
						a += (k ? ", " : "") + n;
					}
					a += ")";
				}
				line (a);
				line ("burn " + Time (g.burnTime) + "   " + (g.seaLevel ? "sea level" : "vacuum"), ui::TEXT_DIM);
				if (full) line ("dv vacuum " + Dv (g.dvVac) + ",  sea level " + Dv (g.dvSl), ui::TEXT_DIM);
			} else line (g.ship ? "no engine of its own burns in the sequence" : "no engine burns", ui::TEXT_DIM);
			line (Mass (p0.dry + p0.fuel) + " full   " + Mass (p0.dry) + " empty" + (g.pieces.size () > 1 ? "   each" : ""), ui::TEXT_DIM);
			if (!p0.def) line ("its definition is missing", ui::WARNING);
			ui::PopFont ();
			// edit its definition (Systems)
			ImGui::SetCursorScreenPos (ImVec2(c0.x + cw - ui::Px (30), c0.y + ui::Px (4)));
			ImGui::BeginDisabled (!p0.def);
			if (ui::IconButton (ICON_LC_SQUARE_PEN, g.ship ? "Edit the ship's definition (Systems)" : "Edit this vessel's definition (Systems)")) {
				Activate (g.ship ? std::string () : p0.cls);
				SetBench (SYSTEMS);
			}
			ImGui::EndDisabled ();
			uianchor::SetItem (("hangar.stage.edit." + std::to_string (gi)).c_str());
			ImGui::SetCursorScreenPos (ImVec2(c0.x, c0.y + ch + ui::Px (8)));
			ImGui::Dummy (ImVec2(0, 0));
			ImGui::PopID ();
		}
		// [impl16] a ship of one vessel: what each step drops, a card each (click: the step)
		for (size_t di = 0; di < m.drops.size (); di++) {
			const Drop &dr = m.drops[di];
			ImGui::PushID (1000 + (int)di);
			bool sel = u.selStep == dr.step;
			float ch = ui::Px (40) + 2 * ui::Px (19);
			ImVec2 c0 = ImGui::GetCursorScreenPos ();
			float cw = ImGui::GetContentRegionAvail().x;
			ImGui::InvisibleButton ("##drop", ImVec2(cw, ch));
			if (ImGui::IsItemClicked ()) u.selStep = dr.step;
			uianchor::SetItem (("hangar.drop." + std::to_string (di + 1)).c_str());
			bool hov = ImGui::IsItemHovered ();
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			dl->AddRectFilled (c0, ImVec2(c0.x + cw, c0.y + ch), ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, sel ? 0.95f : 0.7f), ui::Px (8));
			if (sel) dl->AddRect (c0, ImVec2(c0.x + cw, c0.y + ch), ui::Col32 (ui::ACCENT), ui::Px (8), 0, 1.5f);
			dl->AddRectFilled (ImVec2(c0.x + ui::Px (2), c0.y + ui::Px (8)), ImVec2(c0.x + ui::Px (6), c0.y + ch - ui::Px (8)), GCol (dr.colour), ui::Px (2));
			float tx = c0.x + ui::Px (16), ty = c0.y + ui::Px (10);
			std::string title = "Step " + std::to_string (dr.step + 1) + ": " + dr.title;
			ui::PushFont (f.strong, ui::SIZE_BODY);
			dl->AddText (ImVec2(tx, ty), ui::Col32 (ui::TEXT), title.c_str());
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL - 1);
			float ly = ty + ui::Px (26);
			dl->AddText (ImVec2(tx, ly), ui::Col32 (ui::TEXT), dr.what.c_str());
			ly += ui::Px (19);
			std::string ms = Mass (dr.dry + dr.fuel) + " full   " + Mass (dr.dry) + " empty";
			dl->AddText (ImVec2(tx, ly), ui::Col32 (ui::TEXT_DIM), ms.c_str());
			ui::PopFont ();
			ImGui::SetCursorScreenPos (ImVec2(c0.x, c0.y + ch + ui::Px (8)));
			ImGui::Dummy (ImVec2(0, 0));
			ImGui::PopID ();
		}
		// [impl13] a ship of one vessel whose steps drop parts: its stages are those steps; the
		// delta-v of each stretch (each tank its own store: what is dropped takes its propellant)
		if (!m.Staged () && m.burn.dvBySegment.size () == m.steps.size () + 1 && m.steps.size () > 0) {
			bool drops = false;
			for (const auto &st : m.steps) for (const auto &e : st.effects) if (e.op == "jettison") drops = true;
			if (drops) {
				ui::SectionHeader ("Between the steps");
				for (size_t k = 0; k <= m.steps.size (); k++) {
					if (m.burn.dvBySegment[k] <= 0.5) continue;
					std::string lab = k < m.steps.size () ? "Until \"" + (m.steps[k].label.empty () ? m.steps[k].id : m.steps[k].label) + "\""
						: "After the last step";
					ui::PushFont (f.medium, ui::SIZE_SMALL);
					ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
					ImGui::TextUnformatted (lab.c_str ());
					ImGui::PopStyleColor ();
					ui::PopFont ();
					ImGui::SameLine (ui::Px (200));
					Mono (Dv (m.burn.dvBySegment[k]).c_str (), ui::TEXT, ui::SIZE_BODY - 1);
				}
			}
		}
		ui::ScrollFade ();
		ImGui::EndChild ();

		// all together
		const Burn &b = m.burn;
		ui::SectionHeader ("All together");
		auto row = [&](const char *lab, const std::string &v, ui::Colour c = ui::TEXT) {
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
			ImGui::TextUnformatted (lab);
			ImGui::PopStyleColor ();
			ui::PopFont ();
			ImGui::SameLine (ui::Px (150));
			Mono (v.c_str(), c, ui::SIZE_BODY - 1);
		};
		row ("On the pad", Mass (b.padMass));
		row ("TWR at lift-off", b.phases.empty () ? "-" : Fmt ("%.2f", b.twrLiftoff), !b.phases.empty () && b.twrLiftoff < 1 ? ui::CAUTION : ui::TEXT);
		row ("Delta-v, vacuum", Dv (b.dvVac));
		row (" first stage at sea level", Dv (b.dvSl));
		// the bar of the stages' shares against the author's mark
		ReadMark ();
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		ImVec2 bp = ImGui::GetCursorScreenPos ();
		float bw = ImGui::GetContentRegionAvail().x, bh = ui::Px (12);
		double total = std::max (b.dvVac, (double)u.mark * 1000.0) * 1.05;
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddRectFilled (bp, ImVec2(bp.x + bw, bp.y + bh), ui::Col32 (ui::RAISED), ui::Px (3));
		if (total > 0) {
			float xx = bp.x;
			// (in the order they burn: boosters, stage 1 ... the ship)
			std::vector<int> order;
			for (const auto &ph : b.phases) if (ph.credit >= 0 && std::find (order.begin (), order.end (), ph.credit) == order.end ()) order.push_back (ph.credit);
			for (int gi : order) {
				float ww = (float)(m.groups[gi].dvVac / total) * bw;
				if (ww < 1) continue;
				dl->AddRectFilled (ImVec2(xx, bp.y), ImVec2(xx + ww - ui::Px (2), bp.y + bh), GCol (m.groups[gi].colour, 0.9f), ui::Px (3));
				xx += ww;
			}
			if (u.mark > 0) {
				float mx = bp.x + (float)(u.mark * 1000.0 / total) * bw;
				dl->AddLine (ImVec2(mx, bp.y - ui::Px (4)), ImVec2(mx, bp.y + bh + ui::Px (4)), ui::Col32 (ui::TEXT), 2.0f);
			}
		}
		ImGui::Dummy (ImVec2(bw, bh + ui::Px (4)));
		ImGui::SetNextItemWidth (ui::Px (110));
		if (ImGui::DragFloat ("##mark", &u.mark, 0.01f, 0.0f, 100.0f, u.mark > 0 ? "mark %.2f km/s" : "no mark")) {}
		if (ImGui::IsItemDeactivatedAfterEdit ()) WriteMark ();
		uianchor::SetItem ("hangar.stages.mark");
		if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Your mark: the delta-v you are aiming for [km/s] (a number and a label; no presets)");
		ImGui::SameLine ();
		ImGui::SetNextItemWidth (-FLT_MIN);
		ImGui::InputTextWithHint ("##marklabel", "what it is for", u.markLabel, sizeof(u.markLabel));
		if (ImGui::IsItemDeactivatedAfterEdit ()) WriteMark ();
		ImGui::End ();
	}
}

// =======================================================================
// Stages: the brackets and the steps' marks in the view

namespace {
	void DrawBrackets (const Layout &l)
	{
		UiState &u = U();
		const Model &m = M();
		Vessel *ship = Ship ();
		View v;
		if (!ship || !v.Begin (ship) || Testing ()) return;
		Vec3 cg3 = Cg ();
		Vector cg (cg3[0], cg3[1], cg3[2]);
		ImDrawList *dl = ImGui::GetBackgroundDrawList ();
		const ui::Fonts &f = ui::GetFonts ();
		ImGuiIO &io = ImGui::GetIO ();
		bool click = ImGui::IsMouseClicked (0) && !io.WantCaptureMouse;
		struct Sb { float x0, x1, y0, y1; bool ok; };
		std::vector<Sb> sb (m.groups.size (), Sb{ 1e9f, -1e9f, 1e9f, -1e9f, false });
		float axR = -1e9f, sideL = 1e9f;
		for (size_t gi = 0; gi < m.groups.size (); gi++) {
			for (int p : m.groups[gi].pieces) {
				Vec3 lo, hi;
				if (!PieceBox (p, lo, hi)) continue;
				for (int c = 0; c < 8; c++) {
					Vector q (c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]);
					ImVec2 s;
					if (!v.Project (q - cg, s)) continue;
					Sb &x = sb[gi];
					x.x0 = std::min (x.x0, s.x), x.x1 = std::max (x.x1, s.x), x.y0 = std::min (x.y0, s.y), x.y1 = std::max (x.y1, s.y), x.ok = true;
				}
			}
			if (!sb[gi].ok) continue;
			if (m.groups[gi].axial) axR = std::max (axR, sb[gi].x1);
			else sideL = std::min (sideL, sb[gi].x0);
		}
		float vx0 = l.m + l.lw + l.m, vx1 = l.ds.x - l.m - l.rw - l.m;
		std::vector<std::pair<ImVec2, ImVec2>> taken; // (labels drawn: the steps' marks keep clear of them)
		for (size_t gi = 0; gi < m.groups.size (); gi++) {
			const Group &g = m.groups[gi];
			const Sb &x = sb[gi];
			if (!x.ok) continue;
			bool sel = u.selGroup == (int)gi;
			bool right = g.axial;
			// its name and figures
			std::string t1 = g.title + (g.pieces.size () > 1 ? "  x" + std::to_string (g.pieces.size ()) : std::string ());
			std::string t2;
			if (g.burns) t2 = "dv " + Dv (g.seaLevel ? g.dvSl : g.dvVac) + "   TWR " + Fmt ("%.2f", g.twr);
			else t2 = Mass (m.pieces[g.pieces[0]].dry + m.pieces[g.pieces[0]].fuel);
			ui::PushFont (f.medium, ui::SIZE_BODY);
			ImVec2 s1 = ImGui::CalcTextSize (t1.c_str());
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL);
			ImVec2 s2 = ImGui::CalcTextSize (t2.c_str());
			ui::PopFont ();
			float tw = std::max (s1.x, s2.x);
			// (beside the ship, the label kept in the view)
			float bx = right ? std::min (axR + ui::Px (40), vx1 - ui::Px (34) - tw) : std::max (sideL - ui::Px (40), vx0 + ui::Px (34) + tw);
			float y0 = std::max (x.y0, l.top + ui::Px (8)) + ui::Px (3), y1 = std::min (x.y1, l.ds.y - ui::Px (8)) - ui::Px (3);
			if (y1 <= y0) continue;
			ImU32 col = GCol (g.colour, sel ? 1.0f : 0.85f);
			float th = sel ? 3.0f : 1.8f, tick = ui::Px (12) * (right ? -1 : 1);
			dl->AddLine (ImVec2(bx, y0), ImVec2(bx, y1), col, th);
			dl->AddLine (ImVec2(bx, y0), ImVec2(bx + tick, y0), col, th);
			dl->AddLine (ImVec2(bx, y1), ImVec2(bx + tick, y1), col, th);
			float my = (y0 + y1) * 0.5f;
			dl->AddLine (ImVec2(bx, my), ImVec2(bx - tick, my), col, th);
			float lx = right ? bx - tick + ui::Px (8) : bx - tick - ui::Px (8) - tw;
			float ly = my - (s1.y + s2.y + ui::Px (2)) * 0.5f;
			ImVec2 r0 (lx - ui::Px (6), ly - ui::Px (4)), r1 (lx + tw + ui::Px (6), ly + s1.y + s2.y + ui::Px (6));
			dl->AddRectFilled (r0, r1, ui::Col32 (ui::BACKDROP, 0.55f), ui::Px (6));
			taken.push_back ({ r0, r1 });
			ui::PushFont (f.medium, ui::SIZE_BODY);
			dl->AddText (ImVec2(lx, ly), col, t1.c_str());
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL);
			dl->AddText (ImVec2(lx, ly + s1.y + ui::Px (2)), ui::Col32 (ui::TEXT, 0.8f), t2.c_str());
			ui::PopFont ();
			uianchor::Set (("hangar.bracket." + std::to_string (gi)).c_str(), (r0.x + r1.x) * 0.5f, (r0.y + r1.y) * 0.5f);
			ImVec2 mp = io.MousePos;
			if (click && mp.x >= r0.x && mp.x <= r1.x && mp.y >= r0.y && mp.y <= r1.y) u.selGroup = sel ? -1 : (int)gi;
		}
		// the steps that part the ship: a mark where it parts
		for (size_t si = 0; si < m.steps.size (); si++) {
			const vs::Step &st = m.steps[si];
			std::vector<Vector> at;
			for (const auto &e : st.effects) {
				if (e.op == "separate")
					for (const auto &t : e.targets)
						for (const auto &p : m.pieces) {
							if (p.joint != t || !p.def) continue;
							const vs::Joint *j = m.stack.FindJoint (t);
							if (!j) continue;
							const std::string &dock = j->a.member == p.id ? j->a.dock : j->b.dock;
							vdef::VesselDef r = vdef::Resolved (*p.def);
							for (const auto &d : r.docks) if (d.id == dock) { Vec3 q = p.T.Apply (d.pos); at.push_back (Vector (q[0], q[1], q[2])); }
						}
				if (e.op == "jettison" && m.pieces[0].def)
					for (const auto &t : e.targets)
						if (const vdef::Part *pt = m.pieces[0].def->FindPart (t)) {
							vdef::Placement pl = vdef::PlacementOf (*m.pieces[0].def, *pt);
							Vec3 q = pl.Apply (vdef::DataOf (*m.pieces[0].def, *pt).cg.value_or (Vec3{ 0, 0, 0 }));
							at.push_back (Vector (q[0], q[1], q[2]));
						}
			}
			if (at.empty ()) continue;
			// (one mark per step: where its first piece parts)
			ImVec2 s;
			if (!v.Project (at[0] - cg, s)) continue;
			bool sel = u.selStep == (int)si;
			int gcol = StepGroup (m, st);
			ImU32 col = gcol >= 0 ? GCol (gcol) : ui::Col32 (ui::ACCENT);
			std::string t = std::string (StepIcon (st)) + "  " + std::to_string (si + 1) + "  " + (st.label.empty () ? st.id : st.label);
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			ImVec2 ts = ImGui::CalcTextSize (t.c_str());
			float cx = std::max (s.x - ui::Px (70) - ts.x, vx0 + ui::Px (16));
			float cy = s.y;
			ImVec2 r0, r1;
			for (int k = 0; k < 8; k++) { // (below a label in the way)
				r0 = ImVec2(cx - ui::Px (10), cy - ts.y * 0.5f - ui::Px (6)), r1 = ImVec2(cx + ts.x + ui::Px (10), cy + ts.y * 0.5f + ui::Px (6));
				bool hit = false;
				for (const auto &t : taken) if (r0.x < t.second.x && r1.x > t.first.x && r0.y < t.second.y && r1.y > t.first.y) hit = true;
				if (!hit) break;
				cy += (r1.y - r0.y) + ui::Px (6);
			}
			taken.push_back ({ r0, r1 });
			dl->AddLine (ImVec2(r1.x, cy), s, col, 1.5f);
			dl->AddCircleFilled (s, ui::Px (3.5f), col);
			dl->AddRectFilled (r0, r1, sel ? ImGui::ColorConvertFloat4ToU32 (GColV (gcol, 0.35f)) : ui::Col32 (ui::WINDOW, 0.92f), ui::Px (6));
			dl->AddRect (r0, r1, col, ui::Px (6), 0, sel ? 2.0f : 1.2f);
			dl->AddText (ImVec2(cx, cy - ts.y * 0.5f), sel ? ui::Col32 (ui::TEXT) : col, t.c_str());
			ui::PopFont ();
			uianchor::Set (("hangar.stepmark." + std::to_string (si + 1)).c_str(), (r0.x + r1.x) * 0.5f, (r0.y + r1.y) * 0.5f);
			ImVec2 mp = io.MousePos;
			if (click && mp.x >= r0.x && mp.x <= r1.x && mp.y >= r0.y && mp.y <= r1.y) u.selStep = (int)si;
		}
	}
}

// =======================================================================
// Stages: the sequence strip, along the bottom

namespace {
	void Reorder (int from, int to)
	{
		json &q = SeqJson ();
		if (from < 0 || from >= (int)q.size () || to < 0 || to >= (int)q.size () || from == to) return;
		json x = q[from];
		q.erase (q.begin () + from);
		q.insert (q.begin () + to, x);
		U().selStep = to;
		Edited ();
	}

	void AddStep ()
	{
		const Model &m = M();
		vs::Step st;
		st.id = NewStepId ("step");
		st.label = "New step";
		// (a first guess: a joint the sequence does not part yet; else a short wait)
		std::set<std::string> parted;
		for (const auto &s : m.steps) for (const auto &e : s.effects) if (e.op == "separate") parted.insert (e.targets.begin (), e.targets.end ());
		vs::Effect e;
		for (const auto &j : m.stack.joints) if (!parted.count (j.id)) { e.op = "separate"; e.targets = { j.id }; break; }
		if (e.op.empty ()) { e.op = "wait"; e.seconds = 1.0; }
		st.effects.push_back (e);
		if (e.op != "wait") st.label = StepName (m, st); // [impl13] (named by what it does: "Separate stage 1")
		json &q = SeqJson ();
		q.push_back (StepJson (st));
		U().selStep = (int)q.size () - 1;
		Edited ();
	}

	void DrawStrip (const Layout &l, float stripH)
	{
		const ui::Fonts &f = ui::GetFonts ();
		const Model &m = M();
		UiState &u = U();
		Hangar &h = H();
		float x = l.m + l.lw + l.m, w = l.ds.x - x - l.m - l.rw - l.m;
		float y = l.ds.y - l.m - l.chkH - l.m - stripH;
		if (!BeginArea ("##hstrip", ImVec2(x, y), ImVec2(w, stripH))) { ImGui::End (); return; }
		ui::PushFont (f.medium, ui::SIZE_BODY);
		ImGui::TextUnformatted (ICON_LC_LIST_ORDERED "  Sequence");
		ui::PopFont ();
		ImGui::SameLine (0, ui::Px (14));
		ImGui::SetCursorPosY (ImGui::GetCursorPosY () + ui::Px (2));
		if (Testing ()) {
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
			ImGui::TextUnformatted ((std::string (ICON_LC_CIRCLE_PLAY "  ") + (TestStatus ().empty () ? "Testing" : TestStatus ())).c_str());
			ImGui::PopStyleColor ();
		} else ui::TextDim ("Each press of the Stage key (Space) runs the next step. Drag to reorder.");
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		float cardW = ui::Px (196), cardH = stripH - ui::Px (64), gap = ui::Px (26);
		ImGui::BeginChild ("##hstripl", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		ImGui::BeginDisabled (h.doc.readOnly);
		if (m.steps.empty ()) {
			if (m.Staged ()) {
				ui::TextDim ("No sequence yet. The stack suggests one: the bottom stage and its boosters ignite, boosters drop when empty, each stage separates and the next fires 2 s later.");
				if (ui::PrimaryButton (ICON_LC_WAND_SPARKLES "  Write the sequence from the stack")) {
					H().doc.def.extra["sequence"] = WriteSequence (m);
					u.selStep = 0;
					Edited ();
				}
				uianchor::SetItem ("hangar.seq.write");
				ImGui::SameLine ();
			} else ui::TextDim ("No sequence. A step can drop parts as debris or run an action.");
		}
		int moveFrom = -1, moveTo = -1; // [impl17] (a step dropped on another: moved after the strip is drawn from the model it remakes)
		for (size_t i = 0; i < m.steps.size (); i++) {
			const vs::Step &st = m.steps[i];
			ImGui::PushID ((int)i);
			ImVec2 c0 = ImGui::GetCursorScreenPos ();
			ImGui::InvisibleButton ("##step", ImVec2(cardW, cardH));
			bool sel = u.selStep == (int)i, hov = ImGui::IsItemHovered ();
			if (ImGui::IsItemClicked ()) u.selStep = (int)i;
			uianchor::SetItem (("hangar.step." + std::to_string (i + 1)).c_str());
			if (!h.doc.readOnly && ImGui::BeginDragDropSource ()) {
				int k = (int)i;
				ImGui::SetDragDropPayload ("STAGESTEP", &k, sizeof(k));
				ImGui::Text ("%s  %s", StepIcon (st), st.label.c_str());
				ImGui::EndDragDropSource ();
			}
			if (ImGui::BeginDragDropTarget ()) {
				if (const ImGuiPayload *pl = ImGui::AcceptDragDropPayload ("STAGESTEP")) moveFrom = *(const int*)pl->Data, moveTo = (int)i;
				ImGui::EndDragDropTarget ();
			}
			int gc = StepGroup (m, st);
			ImU32 col = gc >= 0 ? GCol (gc) : ui::Col32 (ui::ACCENT);
			dl->AddRectFilled (c0, ImVec2(c0.x + cardW, c0.y + cardH), ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, sel ? 1.0f : 0.75f), ui::Px (8));
			dl->AddRectFilled (c0, ImVec2(c0.x + cardW, c0.y + ui::Px (4)), col, ui::Px (8), ImDrawFlags_RoundCornersTop);
			if (sel) dl->AddRect (c0, ImVec2(c0.x + cardW, c0.y + cardH), ui::Col32 (ui::ACCENT), ui::Px (8), 0, 2.0f);
			ImGui::PushClipRect (c0, ImVec2(c0.x + cardW - ui::Px (6), c0.y + cardH), true);
			ui::PushFont (f.mono, ui::SIZE_SMALL);
			std::string num = std::to_string (i + 1);
			dl->AddText (ImVec2(c0.x + ui::Px (12), c0.y + ui::Px (16)), ui::Col32 (ui::TEXT_DIM), num.c_str());
			ui::PopFont ();
			ui::PushFont (f.medium, ui::SIZE_BODY);
			std::string t = std::string (StepIcon (st)) + "  " + (st.label.empty () ? st.id : st.label);
			dl->AddText (ImVec2(c0.x + ui::Px (30), c0.y + ui::Px (14)), ui::Col32 (ui::TEXT), t.c_str());
			ui::PopFont ();
			ui::PushFont (f.body, ui::SIZE_SMALL);
			std::string sum = StepSummary (m, st);
			if (!st.enabledWhen.empty ()) sum += "  (allowed when " + st.enabledWhen + ")";
			dl->AddText (nullptr, 0.0f, ImVec2(c0.x + ui::Px (12), c0.y + ui::Px (42)), ui::Col32 (ui::TEXT_DIM), sum.c_str(), nullptr, cardW - ui::Px (22));
			ui::PopFont ();
			ImGui::PopClipRect ();
			ImGui::PopID ();
			ImGui::SameLine (0, gap);
			// an arrow to the next
			float ay = c0.y + cardH * 0.5f, ax = c0.x + cardW + gap * 0.5f;
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			dl->AddText (ImVec2(ax - ui::Px (5), ay - ui::Px (8)), ui::Col32 (ui::TEXT_FAINT), ICON_LC_ARROW_RIGHT);
			ui::PopFont ();
		}
		if (moveFrom >= 0) Reorder (moveFrom, moveTo);
		// a new step at the end
		if (!m.steps.empty () || !m.Staged ()) {
			ImGui::SetCursorPosY (ImGui::GetCursorPosY () + cardH * 0.5f - ImGui::GetFrameHeight () * 0.5f);
			if (ui::IconButton (ICON_LC_PLUS, "Add a step at the end")) AddStep ();
			uianchor::SetItem ("hangar.seq.add");
		}
		ImGui::EndDisabled ();
		ImGui::EndChild ();
		ImGui::End ();
	}
}

// =======================================================================
// Stages: the selected step, on the right

namespace {
	const char *OPS_SHOWN[] = { "ignite", "shutdown", "separate", "jettison", "wait", "release", "action" };
	const char *OpName (const std::string &op)
	{
		if (op == "ignite") return "Fire";
		if (op == "shutdown") return "Shut down";
		if (op == "separate") return "Separate";
		if (op == "jettison") return "Jettison (debris)";
		if (op == "wait") return "Wait";
		if (op == "release") return "Release";
		if (op == "action") return "Run an action";
		if (op == "stage") return "Next step";
		return op.c_str ();
	}
	// [impl16] the op an effect chosen as op gets: Separate on a ship with no stack joints (its
	// decouplers are parts of it) is a jettison of a decoupler and what hangs from it
	std::string OpFor (const Model &m, const char *op)
	{
		if (std::string (op) == "separate" && m.stack.joints.empty () && !m.pieces.empty () && m.pieces[0].def) return "jettison";
		return op;
	}
	// what an effect of this op can name: (id, words)
	std::vector<std::pair<std::string, std::string>> Choices (const Model &m, const std::string &op)
	{
		std::vector<std::pair<std::string, std::string>> out;
		const vdef::VesselDef *d = m.pieces.empty () ? nullptr : m.pieces[0].def;
		if (op == "ignite" || op == "shutdown") {
			out.push_back ({ "ship", "the ship" });
			for (size_t i = 1; i < m.pieces.size (); i++) out.push_back ({ m.pieces[i].id, NameOf (m, m.pieces[i].id) });
		} else if (op == "separate") {
			for (const auto &j : m.stack.joints) {
				std::string who;
				for (const auto &p : m.pieces) if (p.joint == j.id) who = NameOf (m, p.id);
				out.push_back ({ j.id, j.id + (who.empty () ? std::string () : " (" + who + " leaves)") });
			}
		} else if (op == "jettison" && d) {
			// [impl13] by kind and position ("Booster 1 of 4"), the id after it at the Full level
			for (size_t i = 1; i < d->parts.size (); i++) {
				std::string n = PartName (*d, d->parts[i].id);
				if (Full () && n != d->parts[i].id) n += "  (" + d->parts[i].id + ")";
				out.push_back ({ d->parts[i].id, n });
			}
		} else if (op == "release" && d) {
			out.push_back ({ "stand", "The launch stand (on a pad)" }); // [impl16] (the step that lets go of it)
			for (const auto &a : d->attachments) out.push_back ({ a.id, a.id + (a.toParent ? " (to a parent)" : "") });
		} else if (op == "action" && d) {
			for (const auto &a : d->actions) out.push_back ({ a.id, a.label.empty () ? a.id : a.label });
		}
		return out;
	}

	void DrawStepInspector (const Layout &l)
	{
		const ui::Fonts &f = ui::GetFonts ();
		const Model &m = M();
		UiState &u = U();
		Hangar &h = H();
		float y = l.top + l.m;
		if (!BeginArea ("##hstep", ImVec2(l.ds.x - l.m - l.rw, y), ImVec2(l.rw, l.ds.y - y - l.m))) { ImGui::End (); return; }
		if (u.selStep >= (int)m.steps.size ()) u.selStep = (int)m.steps.size () - 1;
		std::string why;
		bool canTest = CanTest (why);
		auto tryIt = [&](int step) {
			ui::SectionHeader ("Try it here");
			if (Testing ()) {
				ImGui::PushTextWrapPos (0);
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
				ImGui::TextUnformatted (TestStatus ().c_str());
				ImGui::PopStyleColor ();
				ImGui::PopTextWrapPos ();
				if (ui::PrimaryButton (ICON_LC_ROTATE_CCW "  Back where it stood", ImVec2(-FLT_MIN, 0))) EndTest ();
				uianchor::SetItem ("hangar.test.back");
				return;
			}
			// [impl13] (the tests need the orbit hangar: said before they are tried, with the way there)
			bool needOrbit = h.env != ORBIT && !m.steps.empty ();
			if (needOrbit) {
				ImGui::PushTextWrapPos (0);
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::CAUTION));
				ImGui::TextUnformatted (ICON_LC_ORBIT "  The step tests run in the orbit hangar, where the pieces really part and drift.");
				ImGui::PopStyleColor ();
				ImGui::PopTextWrapPos ();
				if (ui::SecondaryButton (ICON_LC_ORBIT "  Move the hangar to orbit", ImVec2(-FLT_MIN, 0))) MoveTo (ORBIT);
				uianchor::SetItem ("hangar.test.toorbit");
			}
			float hw = Half ();
			ImGui::BeginDisabled (!canTest || step < 0);
			if (ui::SecondaryButton (needOrbit ? ICON_LC_PLAY "  Test this step (orbit)" : ICON_LC_PLAY "  Test this step", ImVec2(hw, 0))) StartTest (step);
			ImGui::EndDisabled ();
			uianchor::SetItem ("hangar.test.step");
			if (!canTest && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%s", why.c_str());
			ImGui::SameLine ();
			ImGui::BeginDisabled (!canTest);
			if (ui::SecondaryButton (ICON_LC_CIRCLE_PLAY "  Run the sequence", ImVec2(-FLT_MIN, 0))) StartTest (-1);
			ImGui::EndDisabled ();
			uianchor::SetItem ("hangar.test.run");
			if (!canTest && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%s", why.c_str());
			// the throttle an ignition step burns at, briefly
			ImGui::BeginDisabled (!canTest);
			float thr = TestThrottle () * 100.0f;
			if (ui::Slider ("##testthr", &thr, 0.0f, 100.0f, "throttle %.0f %%")) TestThrottle () = thr / 100.0f;
			uianchor::SetItem ("hangar.test.throttle");
			ImGui::EndDisabled ();
			ImGui::PushTextWrapPos (0);
			char note[256];
			snprintf (note, sizeof(note), "In the orbit hangar the pieces really part and drift; an ignition step burns %.0f s at this throttle, then all is shut down. \"Back where it stood\" puts the stack together again.", BURN_TIME);
			if (!needOrbit) ui::TextDim ("%s", canTest ? note : why.c_str());
			ImGui::PopTextWrapPos ();
		};

		if (u.selStep < 0) {
			Header (ICON_LC_LAYERS, "THE SEQUENCE");
			ImGui::PushTextWrapPos (0);
			ui::TextDim (m.steps.empty () ? "No steps yet." : "Choose a step in the strip below, or its mark in the view, to change what it does and when.");
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
			if (!m.steps.empty ()) ui::TextDim ("%d steps. The Stage key is Space in flight; a step can also run by itself on a condition.", (int)m.steps.size ());
			ImGui::PopTextWrapPos ();
			tryIt (-1);
			ImGui::End ();
			return;
		}
		vs::Step st = m.steps[u.selStep];
		const int si = u.selStep;
		if (u.lastStep != si || !ImGui::IsAnyItemActive ()) {
			if (u.lastStep != si || !ImGui::GetIO().WantTextInput) {
				snprintf (u.label, sizeof(u.label), "%s", st.label.c_str());
				snprintf (u.autoW, sizeof(u.autoW), "%s", st.autoWhen.c_str());
				snprintf (u.enabled, sizeof(u.enabled), "%s", st.enabledWhen.c_str());
			}
			u.lastStep = si;
		}
		ImGui::BeginDisabled (h.doc.readOnly);
		char hd[64];
		snprintf (hd, sizeof(hd), "STEP %d OF THE SEQUENCE", si + 1);
		float ib = ImGui::CalcTextSize (ICON_LC_COPY).x + 2 * ImGui::GetStyle().FramePadding.x;
		float hy = ImGui::GetCursorPosY ();
		ImGui::SetCursorPosY (hy + ui::Px (4));
		Header (ICON_LC_LAYERS, hd);
		// the step's own buttons, right of the header
		ImGui::SameLine (ImGui::GetContentRegionMax().x - 4 * ib - 3 * ui::Px (2));
		ImGui::SetCursorPosY (hy);
		ImGui::BeginDisabled (si == 0);
		if (ui::IconButton (ICON_LC_CHEVRON_LEFT, "Earlier")) Reorder (si, si - 1);
		ImGui::EndDisabled ();
		ImGui::SameLine (0, ui::Px (2));
		ImGui::BeginDisabled (si + 1 >= (int)m.steps.size ());
		if (ui::IconButton (ICON_LC_CHEVRON_RIGHT, "Later")) Reorder (si, si + 1);
		ImGui::EndDisabled ();
		ImGui::SameLine (0, ui::Px (2));
		if (ui::IconButton (ICON_LC_COPY, "Duplicate the step")) {
			json &q = SeqJson ();
			json c = q[si];
			c["id"] = NewStepId (st.id);
			q.insert (q.begin () + si + 1, c);
			u.selStep = si + 1;
			Edited ();
			ImGui::EndDisabled ();
			ImGui::End ();
			return;
		}
		ImGui::SameLine (0, ui::Px (2));
		if (ui::IconButton (ICON_LC_TRASH_2, "Delete the step")) {
			json &q = SeqJson ();
			q.erase (q.begin () + si);
			u.selStep = std::min (si, (int)q.size () - 1);
			Edited ();
			ImGui::EndDisabled ();
			ImGui::End ();
			return;
		}
		uianchor::SetItem ("hangar.step.delete");
		// its name
		ImGui::SetNextItemWidth (-FLT_MIN);
		ui::PushFont (f.strong, ui::SIZE_BODY);
		ImGui::InputText ("##slabel", u.label, sizeof(u.label));
		ui::PopFont ();
		uianchor::SetItem ("hangar.step.label");
		if (ImGui::IsItemDeactivatedAfterEdit ()) { st.label = u.label; SetStep (si, st); }
		ImGui::PushTextWrapPos (0);
		ui::TextDim ("%s", StepSummary (m, st).c_str());
		ImGui::PopTextWrapPos ();
		ImGui::BeginChild ("##hstepbody", ImVec2(0, 0), ImGuiChildFlags_None);

		// when
		ui::SectionHeader ("When");
		static const char *whens[] = { ICON_LC_KEYBOARD "  Stage key", ICON_LC_ZAP "  By itself" };
		int byItself = st.autoWhen.empty () ? 0 : 1;
		ImGui::BeginChild ("##hwhen", ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight ()), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		if (ui::Segmented ("##whenseg", whens, 2, &byItself)) {
			if (byItself) {
				// (a first condition: a booster's tank empty, else above 100 km)
				std::string guess = "alt > 100000";
				for (const auto &e : st.effects)
					if (e.op == "separate" && !e.targets.empty ())
						for (const auto &p : m.pieces)
							if (p.joint == e.targets[0] && p.def && !p.def->tanks.empty ()) guess = "stack:" + p.id + ".tank:" + p.def->tanks[0].id + " <= 0";
				st.autoWhen = guess;
			} else st.autoWhen.clear ();
			SetStep (si, st);
		}
		ImGui::EndChild ();
		uianchor::SetItem ("hangar.step.when");
		std::string err;
		if (byItself && !Full () && m.pieces[0].def) { // [guided] in plain words
			std::string e = st.autoWhen;
			if (plainwords::Condition ("By itself when", e, StepChoices (m), *m.pieces[0].def, "only by the Stage key", "hangar.step.auto")) { st.autoWhen = e; SetStep (si, st); }
		} else if (byItself) {
			FieldLabel ("By itself when (a channel expression)", Full () ? "auto" : nullptr);
			ui::PushFont (f.mono, ui::SIZE_BODY - 1);
			ImGui::SetNextItemWidth (-FLT_MIN);
			ImGui::InputText ("##sauto", u.autoW, sizeof(u.autoW));
			ui::PopFont ();
			uianchor::SetItem ("hangar.step.auto");
			if (ImGui::IsItemDeactivatedAfterEdit ()) { st.autoWhen = u.autoW; SetStep (si, st); }
			if (!st.autoWhen.empty () && m.pieces[0].def && !vdef::CheckExpr (*m.pieces[0].def, st.autoWhen, err)) {
				ImGui::PushTextWrapPos (0);
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
				ImGui::TextUnformatted (err.c_str());
				ImGui::PopStyleColor ();
				ImGui::PopTextWrapPos ();
			}
			ui::TextDim ("The Stage key still runs it before then.");
		}
		float hw = Half ();
		ImGui::BeginGroup ();
		FieldLabel ("Key");
		ImGui::SetNextItemWidth (hw);
		char key[32] = "Space";
		if (m.pieces[0].def) for (const auto &a : m.pieces[0].def->actions) for (const auto &e : a.effects) if (e.op == "stage" && !a.keys.empty ()) snprintf (key, sizeof(key), "%s", a.keys[0].c_str());
		ImGui::BeginDisabled ();
		ImGui::InputText ("##skey", key, sizeof(key), ImGuiInputTextFlags_ReadOnly);
		ImGui::EndDisabled ();
		ImGui::EndGroup ();
		NextColumn ();
		ImGui::BeginGroup ();
		if (!Full () && m.pieces[0].def) { // [guided] in plain words
			ImGui::PushItemWidth (hw);
			ImGui::BeginChild ("##senw", ImVec2(hw, ImGui::GetFrameHeightWithSpacing () + ImGui::GetTextLineHeightWithSpacing ()), 0, ImGuiWindowFlags_NoBackground);
			std::string e = st.enabledWhen;
			if (plainwords::Condition ("Allowed when", e, StepChoices (m), *m.pieces[0].def, "always", "hangar.step.enabled")) { st.enabledWhen = e; SetStep (si, st); }
			ImGui::EndChild ();
			ImGui::PopItemWidth ();
		} else {
		FieldLabel ("Allowed when");
		ImGui::SetNextItemWidth (hw);
		ui::PushFont (f.mono, ui::SIZE_BODY - 1);
		ImGui::InputTextWithHint ("##senabled", "always", u.enabled, sizeof(u.enabled));
		ui::PopFont ();
		uianchor::SetItem ("hangar.step.enabled");
		if (ImGui::IsItemDeactivatedAfterEdit ()) { st.enabledWhen = u.enabled; SetStep (si, st); }
		}
		ImGui::EndGroup ();
		if (!st.enabledWhen.empty () && m.pieces[0].def && !vdef::CheckExpr (*m.pieces[0].def, st.enabledWhen, err)) {
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
			ImGui::TextWrapped ("%s", err.c_str());
			ImGui::PopStyleColor ();
		}

		// then: the effects in order
		ui::SectionHeader ("Then");
		bool changed = false;
		int remove = -1, up = -1;
		for (size_t k = 0; k < st.effects.size (); k++) {
			vs::Effect &e = st.effects[k];
			ImGui::PushID ((int)k);
			float ibw = ImGui::CalcTextSize (ICON_LC_ARROW_UP).x + 2 * ImGui::GetStyle().FramePadding.x;
			float rw = ImGui::GetContentRegionAvail().x - 2 * ibw - ui::Px (8);
			ImGui::SetNextItemWidth (rw);
			if (ui::BeginCombo ("##op", OpName (e.op))) {
				for (const char *op : OPS_SHOWN)
					if (ui::ComboItem (OpName (op), e.op == op) && e.op != op) {
						e.op = OpFor (m, op); // [impl16] (Separate on a ship with no stack joints: a decoupler's jettison)
						e.targets.clear ();
						e.push = e.spin = -1;
						auto ch = Choices (m, e.op);
						if (!ch.empty () && e.op != "jettison") e.targets.push_back (ch[0].first); // [impl13] (what a jettison drops: the author's to tick, not a guess)
						if (e.op == "wait") e.seconds = 2.0;
						changed = true;
					}
				ui::EndCombo ();
			}
			uianchor::SetItem (("hangar.effect." + std::to_string (k + 1)).c_str());
			ImGui::SameLine (0, ui::Px (4));
			ImGui::BeginDisabled (k == 0);
			if (ui::IconButton (ICON_LC_ARROW_UP, "Earlier")) up = (int)k;
			ImGui::EndDisabled ();
			ImGui::SameLine (0, ui::Px (2));
			if (ui::IconButton (ICON_LC_X, "Remove")) remove = (int)k;
			ImGui::Indent (ui::Px (12));
			if (e.op == "wait") {
				if (Num ("", &e.seconds, "%.1f s", 0.1, 0.0, 600.0, ui::Px (120))) changed = true;
			} else {
				// the things it names, as toggles
				auto ch = Choices (m, e.op);
				if (ch.empty ()) ui::TextDim ("Nothing to choose: the ship has none");
				// [impl13] a jettison: what a decoupler holds, in one click
				if (e.op == "jettison" && m.pieces[0].def) {
					if (e.targets.empty ()) ui::TextDim ("Pick a decoupler and all below it, or tick the parts it drops:");
					int pk = 0;
					for (const auto &pick : DropPicks (*m.pieces[0].def)) {
						ImGui::PushID (pk);
						if (ui::SecondaryButton ((ICON_LC_PACKAGE_OPEN "  " + pick.first).c_str (), ImVec2(-FLT_MIN, 0))) { e.targets = pick.second; changed = true; }
						uianchor::SetItem (("hangar.effect." + std::to_string (k + 1) + ".pick." + std::to_string (pk + 1)).c_str());
						ImGui::PopID ();
						pk++;
					}
				}
				for (const auto &c : ch) {
					bool on = std::find (e.targets.begin (), e.targets.end (), c.first) != e.targets.end ();
					ImGui::PushID (c.first.c_str());
					if (ImGui::Checkbox (c.second.c_str(), &on)) {
						if (on) {
							if (e.op == "action") e.targets.clear ();
							e.targets.push_back (c.first);
						} else e.targets.erase (std::remove (e.targets.begin (), e.targets.end (), c.first), e.targets.end ());
						changed = true;
					}
					uianchor::SetItem (("hangar.effect." + std::to_string (k + 1) + "." + c.first).c_str());
					ImGui::PopID ();
				}
				if (Full () && (e.op == "separate" || e.op == "jettison" || e.op == "release")) {
					bool own = e.push >= 0;
					if (ImGui::Checkbox ("Its own push", &own)) { e.push = own ? (e.op == "jettison" ? 1.0 : 0.5) : -1.0; changed = true; }
					if (own) { ImGui::SameLine (); if (Num ("", &e.push, "%.2f m/s", 0.05, 0.0, 50.0, ui::Px (110))) changed = true; }
				}
			}
			ImGui::Unindent (ui::Px (12));
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
			ImGui::PopID ();
		}
		if (remove >= 0) { st.effects.erase (st.effects.begin () + remove); changed = true; }
		if (up > 0) { std::swap (st.effects[up], st.effects[up - 1]); changed = true; }
		if (ui::BeginCombo ("##addfx", ICON_LC_PLUS "  Add an effect")) {
			for (const char *op : OPS_SHOWN)
				if (ui::ComboItem (OpName (op), false)) {
					vs::Effect e;
					e.op = OpFor (m, op); // [impl16]
					auto ch = Choices (m, e.op);
					if (!ch.empty () && e.op != "jettison") e.targets.push_back (ch[0].first); // [impl13] (nothing ticked for a jettison)
					if (e.op == "wait") e.seconds = 2.0;
					if (e.op != "wait" && e.targets.empty () && !(e.op == "jettison" && !ch.empty ())) continue;
					st.effects.push_back (e);
					changed = true;
				}
			ui::EndCombo ();
		}
		uianchor::SetItem ("hangar.effect.add");
		if (changed) { // (a target list emptied: the effect goes)
			st.effects.erase (std::remove_if (st.effects.begin (), st.effects.end (), [](const vs::Effect &e) {
				return e.op != "wait" && e.op != "stage" && e.op != "jettison" && e.targets.empty (); }), st.effects.end ()); // [impl13] (a jettison not ticked yet stays: it drops nothing)
			// [impl13] a step named by what it does, while its name is not the author's own
			const vs::Step &was = m.steps[si];
			if (st.label.empty () || st.label == "New step" || st.label == StepName (m, was)) st.label = StepName (m, st);
			SetStep (si, st);
		}

		// the joints it parts: their push and spin (the stack's)
		std::vector<std::string> joints;
		for (const auto &e : st.effects) if (e.op == "separate") for (const auto &t : e.targets) if (m.stack.FindJoint (t)) joints.push_back (t);
		if (!joints.empty ()) {
			ui::SectionHeader (joints.size () > 1 ? "The joints" : "The joint");
			json *jl = nullptr; // (the stack's joints as written; never made here)
			{
				json &x = h.doc.def.extra;
				auto st2 = x.find ("stack");
				if (st2 != x.end () && st2->is_object ()) { auto jj = st2->find ("joints"); if (jj != st2->end () && jj->is_array ()) jl = &*jj; }
			}
			for (const auto &jid : joints) {
				const vs::Joint *j = m.stack.FindJoint (jid);
				ImGui::PushID (jid.c_str());
				FieldLabel ("Lets go at");
				std::string who;
				for (const auto &p : m.pieces) if (p.joint == jid) who = NameOf (m, p.id);
				std::string desc = jid + ":  " + j->a.member + ":" + j->a.dock + "  /  " + j->b.member + ":" + j->b.dock;
				Mono (desc.c_str(), ui::TEXT, ui::SIZE_SMALL);
				double push = j->push, spin = j->spin;
				float w2 = Half ();
				bool d1 = Num ("Push apart", &push, "%.2f m/s", 0.05, 0.0, 50.0, w2, ("hangar.joint.push." + jid).c_str());
				NextColumn ();
				bool d2 = Num ("Spin", &spin, "%.1f deg/s", 0.5, 0.0, 360.0, w2, ("hangar.joint.spin." + jid).c_str());
				if ((d1 || d2) && jl)
					for (auto &x : *jl)
						if (x.is_object () && x.value ("id", "") == jid) {
							x["push"] = push;
							if (spin > 0 || x.contains ("spin")) x["spin"] = spin;
							Edited ();
						}
				if (!who.empty ()) {
					who[0] = (char)std::toupper ((unsigned char)who[0]);
					ImGui::PushTextWrapPos (0);
					ui::TextDim (ICON_LC_CORNER_DOWN_RIGHT "  %s leaves; the ship goes on.", who.c_str());
					ImGui::PopTextWrapPos ();
				}
				ImGui::PopID ();
			}
		}
		ImGui::EndDisabled ();

		tryIt (si);

		// after it leaves
		if (!joints.empty ()) {
			ui::SectionHeader ("After it leaves");
			ImGui::PushTextWrapPos (0);
			for (const auto &jid : joints)
				for (const auto &p : m.pieces) {
					if (p.joint != jid || !p.def) continue;
					bool own = p.def->extra.contains ("sequence") || p.def->extra.contains ("logic");
					std::string n = NameOf (m, p.id);
					n[0] = (char)std::toupper ((unsigned char)n[0]);
					ui::TextDim ("%s then: %s", n.c_str(), own ? "its own definition takes over (its sequence or script)"
						: "on its own, no control: its engines keep their levels (shut it down in the step to stop them) and it falls");
				}
			ImGui::PopTextWrapPos ();
		}
		ImGui::EndChild ();
		ImGui::End ();
	}
}

// =======================================================================

void DrawBench (const Layout &l)
{
	switch (GetBench ()) {
	case STAGES: {
		// (a card's pencil leaves for Systems at once: nothing more of Stages this frame)
		float stripH = ui::Px (168);
		DrawBrackets (l);
		DrawCards (l);
		if (GetBench () != STAGES) break;
		DrawStrip (l, stripH);
		if (GetBench () != STAGES) break;
		DrawStepInspector (l);
		break;
	}
	case BUILD: // [build]
		build::Draw (l);
		break;
	case FLIGHTS: // [flights]
		flightsui::Draw (l);
		break;
	case COCKPIT: // [cockpit]
		cockpitui::Draw (l);
		break;
	default: break;
	}
}

} // namespace stages
} // namespace creator
