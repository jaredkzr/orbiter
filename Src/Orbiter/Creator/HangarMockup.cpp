// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Stage 4, phase A: a design mockup of the hangar (creator mode's editor),
// drawn over a session whose focus vessel is a definition vessel, for
// screenshots: ORBITER_CREATOR_MOCKUP=thruster|gear|fly. The layout is the
// proposal; the panels' contents are partly placeholders, the marks in
// the view are the real ship's (from its definition).
// =======================================================================

#include "Creator.h"
#include "Viewport.h"
#include "Orbiter.h"
#include "Vessel.h"
#include "DlgMgr.h"
#include "UiTheme.h"
#include "imgui_internal.h"
#include "IconsLucide.h"
#include "CollisionHull.h"
#include "Mesh.h"
#include "GenericVessel.h"
#include "VesselDef.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>

extern Orbiter *g_pOrbiter;
extern Vessel *g_focusobj;

namespace creator {

namespace {

	Vector V (const vdef::Vec3 &a) { return Vector (a[0], a[1], a[2]); }

	// a full-screen-fixed panel window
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

	// a vector field: three drags with coloured axis tags
	void VecField (const char *id, double *v, const char *unit)
	{
		ImGui::PushID (id);
		float w = ImGui::GetContentRegionAvail().x, sp = ui::Px (6);
		float fw = (w - 2 * sp) / 3.0f;
		for (int i = 0; i < 3; i++) {
			if (i) ImGui::SameLine (0, sp);
			ImVec2 p = ImGui::GetCursorScreenPos ();
			ImGui::PushID (i);
			float fv = (float)v[i];
			ImGui::SetNextItemWidth (fw);
			ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (20), ImGui::GetStyle().FramePadding.y));
			char fmt[32];
			snprintf (fmt, sizeof(fmt), "%%.2f %s", unit);
			if (ImGui::DragFloat ("##c", &fv, 0.01f, 0, 0, fmt)) v[i] = fv;
			ImGui::PopStyleVar ();
			ImGui::PopID ();
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			float h = ImGui::GetFrameHeight ();
			dl->AddRectFilled (ImVec2(p.x + ui::Px (5), p.y + ui::Px (6)), ImVec2(p.x + ui::Px (8), p.y + h - ui::Px (6)), AxisColour (i), ui::Px (1));
		}
		ImGui::PopID ();
	}

	// a label over a control (dimmed, small)
	void FieldLabel (const char *text)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}

	// a chip: a small toggle pill with an icon
	bool Chip (const char *label, bool on)
	{
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (14));
		ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (10), ui::Px (5)));
		ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::Col (ui::ACCENT, 0.20f) : ui::Col (ui::RAISED));
		ImGui::PushStyleColor (ImGuiCol_ButtonHovered, on ? ui::Col (ui::ACCENT, 0.28f) : ui::Col (ui::RAISED_HOVER));
		ImGui::PushStyleColor (ImGuiCol_ButtonActive, ui::Col (ui::ACCENT, 0.34f));
		ImGui::PushStyleColor (ImGuiCol_Text, on ? ui::Col (ui::ACCENT) : ui::Col (ui::TEXT_DIM));
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL + 0.5f);
		bool r = ImGui::Button (label);
		ui::PopFont ();
		ImGui::PopStyleColor (4);
		ImGui::PopStyleVar (2);
		return r;
	}

	// a combo showing a value (mockup: no list)
	void ComboValue (const char *id, const char *value)
	{
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo (id, value)) {
			ui::ComboItem (value, true);
			ui::EndCombo ();
		}
	}

	// the second of two groups side by side, level with the first (SameLine
	// would align it with the first group's last line)
	void NextColumn ()
	{
		float y = ImGui::GetItemRectMin().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, y));
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f; // (no frame on this line yet)
	}

	void NumberField (const char *id, float *v, const char *fmt, float width = -FLT_MIN)
	{
		ImGui::SetNextItemWidth (width);
		ImGui::DragFloat (id, v, 1.0f, 0, 0, fmt);
	}

} // namespace

// =======================================================================

class HangarMockup : public ImGuiDialog {
public:
	explicit HangarMockup (const std::string &screen): ImGuiDialog ("Hangar"), screen(screen)
	{
		active = true;
		overlay[0] = true; overlay[1] = (screen != "gear"); // CG, thrust
		overlay[2] = (screen == "gear" || screen == "aero"); // lift
		overlay[3] = overlay[4] = (screen == "gear");       // hulls, waterline
		checksOpen = (screen == "gear");
		flyOpen = (screen == "fly");
	}
	void OnDraw () override {}
	void Display () override;

private:
	bool Load ();
	void DrawViewport ();
	void DrawTopBar ();
	void DrawOutliner ();
	void DrawInspector ();
	void DrawThruster ();
	void DrawGearSet ();
	void DrawAero ();
	void DrawChecks ();
	void DrawStats ();
	void DrawFly ();

	std::string screen;
	bool loaded = false, ok = false;
	vdef::VesselDef def;
	Vector cg;
	std::vector<collision::Hull> hulls;
	std::vector<std::pair<Vector, Vector>> hullEdges; // (their creases)
	bool overlay[5];
	bool checksOpen = false, flyOpen = false;
	int tool = 1;
	// layout (pixels; set each frame)
	float top = 0, lw = 0, rw = 0, m = 0, chkH = 0;
	ImVec2 ds;
	ImVec2 flyBtn;
};

bool HangarMockup::Load ()
{
	loaded = true;
	if (!g_focusobj) return false;
	std::string path = generic_vessel::DefPath (g_focusobj->ClassName ());
	std::vector<vdef::Finding> fnd;
	if (path.empty() || !vdef::ParseFile (path, def, fnd)) return false;
	vdef::MassProps mp = vdef::ComputeMassProps (def);
	cg = V(mp.cg);
	// the collision hulls of its mesh (as the vessel makes them)
	for (const vdef::Part &p : def.parts) {
		if (p.mesh.empty()) continue;
		std::string rel = "../Vessels/" + def.className + "/" + p.mesh;
		std::error_code ec;
		std::string name = std::filesystem::exists ("Vessels/" + def.className + "/" + p.mesh + ".msh", ec) ? rel : p.mesh;
		const Mesh *mesh = g_pOrbiter->LoadMeshGlobal (name.c_str());
		if (!mesh) continue;
		for (const collision::Hull &h : collision::MeshHulls (name, *mesh))
			hulls.push_back (collision::Offset (h, V(p.pos) - cg));
	}
	for (const collision::Hull &h : hulls) {
		std::map<std::pair<int, int>, Vector> seen; // edge -> the first face's normal
		for (const convex::Face &fc : h.f)
			for (size_t i = 0; i < fc.idx.size(); i++) {
				int a = fc.idx[i], b = fc.idx[(i + 1) % fc.idx.size()];
				std::pair<int, int> k (std::min (a, b), std::max (a, b));
				auto it = seen.find (k);
				if (it == seen.end ()) seen[k] = fc.n;
				else if (dotp (it->second, fc.n) < std::cos (25.0 * RAD)) hullEdges.push_back ({ h.v[a], h.v[b] });
			}
	}
	return true;
}

void HangarMockup::Display ()
{
	if (!loaded) ok = Load ();
	ds = ImGui::GetIO().DisplaySize;
	m = ui::Px (14);
	top = ui::Px (60);
	lw = ui::Px (300);
	rw = ui::Px (400);
	chkH = checksOpen ? ui::Px (262) : ui::Px (48);

	DrawViewport ();
	DrawTopBar ();
	DrawOutliner ();
	DrawInspector ();
	DrawStats ();
	DrawChecks ();
	if (flyOpen) DrawFly ();
}

// ---- the 3D view's marks ----------------------------------------------------

void HangarMockup::DrawViewport ()
{
	if (!ok) return;
	View v;
	if (!v.Begin (g_focusobj)) return;
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	const ui::Fonts &f = ui::GetFonts ();
	ImU32 accent = ui::Col32 (ui::ACCENT), dim = ui::Col32 (ui::TEXT, 0.55f), faint = ui::Col32 (ui::TEXT, 0.30f);
	ui::PushFont (f.medium, ui::SIZE_SMALL);

	// collision hulls: wire frames
	if (overlay[3]) {
		// (only the hulls' creases: an edge between faces that meet at an angle)
		ImU32 hc = ImGui::ColorConvertFloat4ToU32 (ui::Srgb (0x8FD3FF, 0.30f));
		for (const auto &e : hullEdges) Line (v, dl, e.first, e.second, hc, 1.0f);
	}
	// waterline: the hulls cut by the water's plane (placeholder height)
	if (overlay[4]) {
		const double yw = -0.95;
		ImU32 wc = ImGui::ColorConvertFloat4ToU32 (ui::Srgb (0x3FA9F5, 0.95f));
		for (const collision::Hull &h : hulls)
			for (const convex::Face &fc : h.f) {
				Vector pts[2]; int n = 0;
				for (size_t i = 0; i < fc.idx.size() && n < 2; i++) {
					const Vector &a = h.v[fc.idx[i]], &b = h.v[fc.idx[(i + 1) % fc.idx.size()]];
					if ((a.y - yw) * (b.y - yw) < 0) pts[n++] = a + (b - a) * ((yw - a.y) / (b.y - a.y));
				}
				if (n == 2) Line (v, dl, pts[0], pts[1], wc, 2.0f);
			}
		ImVec2 s;
		if (v.Project (Vector (9.5, yw, 0), s)) Label (dl, ImVec2(s.x + ui::Px (8), s.y), wc, ICON_LC_WAVES "  Waterline  (floats, 0.95 m below the CG)");
	}

	// touchdown points: the set in use, its ground triangle
	for (size_t si = 0; si < def.gear.sets.size(); si++) {
		const vdef::TouchdownSet &ts = def.gear.sets[si];
		bool sel = (screen == "gear" && si == 0);
		if (si > 0 && screen != "gear") continue;
		ImU32 col = sel ? accent : si == 0 ? dim : faint;
		if (ts.points.size() >= 3) {
			Vector a = V(ts.points[0].pos) - cg, b = V(ts.points[1].pos) - cg, c = V(ts.points[2].pos) - cg;
			ImU32 tc = sel ? ui::Col32 (ui::ACCENT, 0.7f) : faint;
			Line (v, dl, a, b, tc, 1.5f); Line (v, dl, b, c, tc, 1.5f); Line (v, dl, c, a, tc, 1.5f);
		}
		for (size_t i = 0; i < ts.points.size(); i++) {
			ImVec2 s;
			if (!v.Project (V(ts.points[i].pos) - cg, s)) continue;
			float r = sel ? ui::Px (7) : ui::Px (5);
			Diamond (dl, s, r, sel ? ui::Col32 (ui::ACCENT, 0.85f) : ui::Col32 (ui::BACKDROP, 0.7f), col);
			if (sel) {
				char t[16]; snprintf (t, sizeof(t), "%d", (int)i + 1);
				Label (dl, ImVec2(s.x + ui::Px (12), s.y), ui::Col32 (ui::TEXT), t);
			}
		}
		if (sel && ts.points.size() > 1) { // move handles on the point being dragged
			Vector p = V(ts.points[1].pos) - cg;
			for (int ax = 0; ax < 3; ax++) {
				Vector d (ax == 0, ax == 1, ax == 2);
				Arrow (v, dl, p, p + d * 1.6, AxisColour (ax), 2.5f, ui::Px (12));
			}
		}
	}

	// thrusters: a nozzle ring and the exhaust's way
	const vdef::Thruster *selTh = nullptr;
	for (const vdef::Thruster &t : def.thrusters) {
		bool sel = (screen == "thruster" && t.id == "main1");
		if (sel) selTh = &t;
		Vector p = V(t.pos) - cg, d = V(t.dir).unit ();
		bool rcs = t.thrust < 5000;
		double len = rcs ? 0.8 : 1.0 + 0.45 * std::cbrt (t.thrust / 1000.0);
		double r = rcs ? 0.12 : 0.25 + 0.03 * std::cbrt (t.thrust / 1000.0);
		ImU32 col = sel ? accent : rcs ? faint : dim;
		Ring (v, dl, p, d, r, col, sel ? 2.5f : 1.5f, 20);
		if (!rcs || sel) Arrow (v, dl, p, p - d * len, col, sel ? 2.5f : 1.5f, sel ? ui::Px (12) : ui::Px (8));
	}
	if (selTh) {
		Vector p = V(selTh->pos) - cg;
		for (int ax = 0; ax < 3; ax++) {
			Vector d (ax == 0, ax == 1, ax == 2);
			Arrow (v, dl, p, p + d * 2.2, AxisColour (ax), 3.0f, ui::Px (14));
			ImVec2 s;
			const char *n[3] = { "X", "Y", "Z" };
			if (v.Project (p + d * 2.55, s)) dl->AddText (ImVec2(s.x - ui::Px (4), s.y - ui::Px (8)), AxisColour (ax), n[ax]);
		}
		ImVec2 s;
		if (v.Project (p, s)) Label (dl, ImVec2(s.x + ui::Px (18), s.y + ui::Px (22)), ui::Col32 (ui::TEXT), "main1  ·  160 kN");
	}

	// docks: a ring and the way out
	for (const vdef::Dock &d : def.docks) {
		Vector p = V(d.pos) - cg, n = V(d.dir).unit ();
		Ring (v, dl, p, n, 0.7, dim, 1.5f);
		Arrow (v, dl, p, p + n * 1.4, dim, 1.5f, ui::Px (8));
		ImVec2 s;
		if (v.Project (p + n * 1.5, s)) Label (dl, ImVec2(s.x + ui::Px (6), s.y), dim, ICON_LC_LINK "  nose");
	}
	// lights: their colour
	for (const vdef::Light &l : def.lights) {
		ImVec2 s;
		if (!v.Project (V(l.pos) - cg, s)) continue;
		vdef::Vec3 c = l.type == "beacon" ? l.colour : vdef::Vec3{ l.diffuse[0], l.diffuse[1], l.diffuse[2] };
		ImU32 lc = ImGui::ColorConvertFloat4ToU32 (ImVec4((float)c[0], (float)c[1], (float)c[2], 1.0f));
		dl->AddCircleFilled (s, ui::Px (8), ImGui::ColorConvertFloat4ToU32 (ImVec4((float)c[0], (float)c[1], (float)c[2], 0.18f)));
		dl->AddCircleFilled (s, ui::Px (3.5f), lc);
		dl->AddCircle (s, ui::Px (3.5f), ui::Col32 (ui::BACKDROP, 0.8f), 0, 1.0f);
	}
	// the cockpit camera: a small view frustum
	if (def.cockpit.cameraPos) {
		Vector p = V(*def.cockpit.cameraPos) - cg;
		Vector d = def.cockpit.cameraDir ? V(*def.cockpit.cameraDir).unit () : Vector (0, 0, 1);
		Vector u (0, 1, 0), rgt = crossp (u, d).unit ();
		u = crossp (d, rgt);
		Vector q[4];
		for (int i = 0; i < 4; i++) q[i] = p + d * 0.9 + rgt * ((i & 1) ? 0.45 : -0.45) + u * ((i & 2) ? 0.3 : -0.3);
		for (int i = 0; i < 4; i++) Line (v, dl, p, q[i], dim, 1.2f);
		Line (v, dl, q[0], q[1], dim, 1.2f); Line (v, dl, q[1], q[3], dim, 1.2f);
		Line (v, dl, q[3], q[2], dim, 1.2f); Line (v, dl, q[2], q[0], dim, 1.2f);
	}

	// centre of thrust (main engines)
	if (overlay[1]) {
		Vector ct (0, 0, 0), ft (0, 0, 0);
		double tt = 0;
		for (const std::string &id : def.groups.main)
			if (const vdef::Thruster *t = def.FindThruster (id)) {
				ct += (V(t->pos) - cg) * t->thrust; tt += t->thrust;
				ft += V(t->dir).unit () * t->thrust;
			}
		if (tt > 0) {
			ct = ct / tt;
			ImU32 tc = ImGui::ColorConvertFloat4ToU32 (ui::Srgb (0xF2A33A));
			Arrow (v, dl, ct, ct + ft.unit () * 3.0, tc, 3.0f, ui::Px (14));
			ImVec2 s;
			if (v.Project (ct, s)) {
				dl->AddCircleFilled (s, ui::Px (6), tc);
				Label (dl, ImVec2(s.x - ui::Px (150), s.y + ui::Px (20)), tc, ICON_LC_FLAME "  Thrust  0.02 m off the CG");
			}
		}
	}
	// centre of lift (placeholder: the vertical airfoils' reference)
	if (overlay[2]) {
		Vector cl (0, 0, -0.42);
		for (const vdef::Airfoil &a : def.aero.airfoils) if (a.orientation == "vertical") { cl = V(a.ref) - cg; break; }
		ImU32 lc = ImGui::ColorConvertFloat4ToU32 (ui::Srgb (0x6FE3B4));
		ImVec2 s;
		if (v.Project (cl, s)) {
			dl->AddCircle (s, ui::Px (9), lc, 0, 2.5f);
			dl->AddLine (ImVec2(s.x, s.y - ui::Px (9)), ImVec2(s.x, s.y - ui::Px (34)), lc, 2.5f);
			Label (dl, ImVec2(s.x + ui::Px (14), s.y - ui::Px (26)), lc, ICON_LC_WIND "  Lift  0.31 m aft of the CG (3.0 %)");
		}
	}
	// centre of gravity
	if (overlay[0]) {
		ImVec2 s;
		if (v.Project (Vector (0, 0, 0), s)) {
			CgSymbol (dl, s, ui::Px (9));
			Label (dl, ImVec2(s.x + ui::Px (16), s.y - ui::Px (2)), ui::Col32 (ui::TEXT), "CG");
		}
	}
	ui::PopFont ();
}

// ---- the bar along the top ---------------------------------------------------

void HangarMockup::DrawTopBar ()
{
	const ui::Fonts &f = ui::GetFonts ();
	ImGui::PushStyleVar (ImGuiStyleVar_WindowBorderSize, 0.0f);
	if (BeginArea ("##htop", ImVec2(0, 0), ImVec2(ds.x, top), 1.0f)) {
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, 0.0f);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddLine (ImVec2(0, top - 1), ImVec2(ds.x, top - 1), ui::Col32 (ui::LINE), 1.0f);
		float cy = top * 0.5f;
		// where we are, and the ship
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		float hx = m + ui::Px (4);
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), ICON_LC_WAREHOUSE "  H A N G A R");
		hx += ImGui::CalcTextSize (ICON_LC_WAREHOUSE "  H A N G A R").x + ui::Px (18);
		ui::PopFont ();
		dl->AddLine (ImVec2(hx - ui::Px (9), cy - ui::Px (12)), ImVec2(hx - ui::Px (9), cy + ui::Px (12)), ui::Col32 (ui::DIVIDER), 1.0f);
		ui::PushFont (f.strong, ui::SIZE_LARGE);
		const char *title = "Delta-glider (data)";
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT), title);
		hx += ImGui::CalcTextSize (title).x + ui::Px (10);
		ui::PopFont ();
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f + ui::Px (1)), ui::Col32 (ui::TEXT_DIM), "DGDef");
		hx += ImGui::CalcTextSize ("DGDef").x + ui::Px (16);
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		dl->AddCircleFilled (ImVec2(hx + ui::Px (4), cy), ui::Px (4), ui::Col32 (ui::CAUTION));
		dl->AddText (ImVec2(hx + ui::Px (14), cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::CAUTION), "Unsaved changes");
		ui::PopFont ();

		// tools and overlays, in the middle
		static const char *tools[] = { ICON_LC_MOUSE_POINTER_2 "  Select", ICON_LC_MOVE_3D "  Move", ICON_LC_CROSSHAIR "  Place on mesh" };
		float tw = ui::Px (390);
		float ox = ds.x * 0.5f - ui::Px (290);
		ImGui::SetCursorScreenPos (ImVec2(ox, cy - ImGui::GetFrameHeight () * 0.5f));
		ImGui::BeginGroup ();
		ImGui::PushItemWidth (tw);
		ImGui::BeginChild ("##tools", ImVec2(tw, ImGui::GetFrameHeight ()), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		ui::Segmented ("##tool", tools, 3, &tool);
		ImGui::EndChild ();
		ImGui::PopItemWidth ();
		ImGui::EndGroup ();
		ImGui::SameLine (0, ui::Px (22));
		float chipY = cy - (ImGui::GetFontSize () + ui::Px (10)) * 0.5f;
		static const char *ov[] = { ICON_LC_CROSSHAIR " CG", ICON_LC_FLAME " Thrust", ICON_LC_WIND " Lift", ICON_LC_BOX " Hulls", ICON_LC_WAVES " Water" };
		for (int i = 0; i < 5; i++) {
			if (i) ImGui::SameLine (0, ui::Px (6));
			ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, chipY));
			if (Chip (ov[i], overlay[i])) overlay[i] = !overlay[i];
		}

		// history, save, fly, leave
		float bh = ImGui::GetFrameHeight () * 1.15f;
		float bx = ds.x - m - ui::Px (34) - ui::Px (110) - ui::Px (110) - ui::Px (80) - ui::Px (30);
		ImGui::SetCursorScreenPos (ImVec2(bx, cy - ImGui::GetFrameHeight () * 0.5f));
		ui::IconButton (ICON_LC_UNDO_2, "Undo (Ctrl+Z)");
		ImGui::SameLine (0, ui::Px (2));
		ui::IconButton (ICON_LC_REDO_2, "Redo (Ctrl+Y)");
		ImGui::SameLine (0, ui::Px (12));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - bh * 0.5f));
		ui::SecondaryButton (ICON_LC_SAVE "  Save", ImVec2(ui::Px (104), bh));
		ImGui::SameLine (0, ui::Px (8));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - bh * 0.5f));
		flyBtn = ImGui::GetCursorScreenPos ();
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
		if (ui::PrimaryButton (ICON_LC_ROCKET "  Fly", ImVec2(ui::Px (104), bh))) flyOpen = !flyOpen;
		ImGui::PopStyleVar ();
		ImGui::SameLine (0, ui::Px (10));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - ImGui::GetFrameHeight () * 0.5f));
		ui::IconButton (ICON_LC_LOG_OUT, "Back to the launchpad");
		ImGui::PopStyleVar ();
	}
	ImGui::End ();
	ImGui::PopStyleVar ();
}

// ---- the ship's elements, on the left ------------------------------------------

void HangarMockup::DrawOutliner ()
{
	const ui::Fonts &f = ui::GetFonts ();
	float y = top + m;
	if (!BeginArea ("##houtline", ImVec2(m, y), ImVec2(lw, ds.y - y - m))) { ImGui::End (); return; }

	struct Row { const char *icon, *label; int count; const char *open; };
	auto category = [&](const char *icon, const char *label, int count, bool open, bool selected) {
		char cnt[16] = "";
		if (count >= 0) snprintf (cnt, sizeof(cnt), "%d", count);
		char lbl[64];
		snprintf (lbl, sizeof(lbl), "%s", label);
		ImGui::PushID (label);
		ui::ListRow ("##cat", open ? ICON_LC_CHEVRON_DOWN : icon, lbl, cnt, selected);
		ImGui::PopID ();
	};
	auto element = [&](const char *icon, const char *label, const char *detail, bool selected) {
		ImGui::Indent (ui::Px (22));
		ImGui::PushID (label);
		ui::ListRow ("##el", icon, label, detail, selected, nullptr, selected ? ui::ACCENT : ui::TEXT_FAINT);
		ImGui::PopID ();
		ImGui::Unindent (ui::Px (22));
	};
	bool th = screen == "thruster", gr = screen == "gear", ae = screen == "fly" || screen == "aero";

	ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(ui::Px (6), ui::Px (1)));
	ImGui::BeginChild ("##hotree", ImVec2(0, -ImGui::GetFrameHeight () * 1.4f), ImGuiChildFlags_None);
	ui::SectionHeader ("Ship");
	category (ICON_LC_INFO, "General", -1, false, false);
	category (ICON_LC_WEIGHT, "Mass and balance", -1, false, false);
	category (ICON_LC_VIDEO, "Cockpit camera", -1, false, false);
	ui::SectionHeader ("Propulsion");
	category (ICON_LC_FUEL, "Tanks", (int)def.tanks.size(), false, false);
	category (ICON_LC_FLAME, "Thrusters", (int)def.thrusters.size(), th, false);
	if (th) {
		static const char *d[] = { "main", "main", "retro", "retro", "hover", "hover", "hover" };
		for (int i = 0; i < 7 && i < (int)def.thrusters.size(); i++)
			element (ICON_LC_FLAME, def.thrusters[i].id.c_str(), d[i], def.thrusters[i].id == "main1");
		element (ICON_LC_FLAME, "rcs1 ... rcs14", "rcs", false);
	}
	category (ICON_LC_GIT_BRANCH, "Groups", 15, false, false);
	ui::SectionHeader ("Ground and docking");
	category (ICON_LC_PLANE_LANDING, "Gear", (int)def.gear.sets.size(), gr, false);
	if (gr)
		for (size_t i = 0; i < def.gear.sets.size(); i++)
			element (ICON_LC_TRIANGLE, def.gear.sets[i].id.c_str(), i == 0 ? "when gear down" : "otherwise", i == 0);
	category (ICON_LC_LINK, "Docks", (int)def.docks.size(), false, false);
	category (ICON_LC_ANCHOR, "Attachments", (int)def.attachments.size(), false, false);
	ui::SectionHeader ("Flight");
	category (ICON_LC_WIND, "Aerodynamics", -1, false, ae);
	ui::SectionHeader ("Look and sound");
	category (ICON_LC_LIGHTBULB, "Lights", (int)def.lights.size(), false, false);
	category (ICON_LC_VOLUME_2, "Sound and plumes", -1, false, false);
	ui::SectionHeader ("Behaviour");
	category (ICON_LC_ROTATE_3D, "Animations", (int)def.animations.size(), false, false);
	category (ICON_LC_KEYBOARD, "Actions and keys", (int)def.actions.size(), false, false);
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::PopStyleVar ();
	ui::SecondaryButton (ICON_LC_PLUS "  Add", ImVec2(-FLT_MIN, ImGui::GetFrameHeight () * 1.2f));
	ImGui::End ();
	(void)f;
}

// ---- the selected element, on the right ---------------------------------------

void HangarMockup::DrawInspector ()
{
	float y = top + m;
	if (!BeginArea ("##hinspect", ImVec2(ds.x - m - rw, y), ImVec2(rw, ds.y - y - m))) { ImGui::End (); return; }
	if (screen == "thruster") DrawThruster ();
	else if (screen == "gear") DrawGearSet ();
	else DrawAero ();
	ImGui::End ();
}

namespace {
	void InspectorHeader (const char *icon, const char *kind, char *id, size_t n)
	{
		const ui::Fonts &f = ui::GetFonts ();
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", icon, kind);
		ImGui::PopStyleColor ();
		ui::PopFont ();
		if (id) {
			ui::PushFont (f.strong, ui::SIZE_LARGE);
			ImGui::SetNextItemWidth (-ImGui::GetFrameHeight () * 2.4f);
			ImGui::InputText ("##id", id, n);
			ui::PopFont ();
			ImGui::SameLine ();
			ui::IconButton (ICON_LC_COPY, "Duplicate");
			ImGui::SameLine (0, ui::Px (2));
			ui::IconButton (ICON_LC_TRASH_2, "Delete");
		}
	}
}

void HangarMockup::DrawThruster ()
{
	static char id[32] = "main1";
	InspectorHeader (ICON_LC_FLAME, "THRUSTER", id, sizeof(id));
	ImGui::BeginChild ("##hith", ImVec2(0, 0), ImGuiChildFlags_None);
	static double pos[3] = { -1.0, 0.0, -7.7 }, dir[3] = { 0, 0, 1 };
	ui::SectionHeader ("Placement");
	FieldLabel ("Position [m]");
	VecField ("pos", pos, "");
	float hw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	ui::SecondaryButton (ICON_LC_CROSSHAIR "  Place on mesh", ImVec2(hw, 0));
	ImGui::SameLine ();
	ui::SecondaryButton (ICON_LC_FLIP_HORIZONTAL_2 "  Mirror (main2)", ImVec2(hw, 0));
	FieldLabel ("Thrust direction");
	ComboValue ("##dirp", "Forward  (+z)");
	ui::SectionHeader ("Performance");
	static float thrust = 160, isp = 40000, ispsl = 32000;
	ImGui::BeginGroup (); FieldLabel ("Thrust, vacuum"); NumberField ("##thr", &thrust, "%.0f kN", hw); ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup (); FieldLabel ("Tank"); ImGui::SetNextItemWidth (hw);
	if (ui::BeginCombo ("##tank", "main  (13.0 t)")) ui::EndCombo ();
	ImGui::EndGroup ();
	ImGui::BeginGroup (); FieldLabel ("Isp, vacuum"); NumberField ("##isp", &isp, "%.0f m/s", hw); ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup (); FieldLabel ("Isp, sea level"); NumberField ("##ispsl", &ispsl, "%.0f m/s", hw); ImGui::EndGroup ();
	ui::TextDim ("Burns 4.0 kg/s: 54 min on a full tank.");
	ui::SectionHeader ("Groups");
	Chip (ICON_LC_CHECK " Main", true); ImGui::SameLine (0, ui::Px (6));
	Chip ("Retro", false); ImGui::SameLine (0, ui::Px (6));
	Chip ("Hover", false); ImGui::SameLine (0, ui::Px (6));
	Chip (ICON_LC_PLUS " User group", false);
	ImGui::Dummy (ImVec2(0, ui::Px (2)));
	ui::TextDim ("Attitude groups: none (it passes 0.02 m from the CG).");
	ui::SectionHeader ("Look and sound");
	FieldLabel ("Plume");
	ComboValue ("##plume", "Automatic  (hypergolic, from the Isp)");
	static float len = 12, wid = 1;
	ImGui::BeginGroup (); FieldLabel ("Flame length"); NumberField ("##fl", &len, "%.1f m", hw); ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup (); FieldLabel ("Flame width"); NumberField ("##fw", &wid, "%.1f m", hw); ImGui::EndGroup ();
	FieldLabel ("Sound");
	ComboValue ("##snd", "Automatic  (synthesized from thrust and Isp)");
	static bool light = true, gimbal = false;
	ui::Toggle ("Lights its surroundings", &light);
	ui::Toggle ("Gimbal", &gimbal);
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarMockup::DrawGearSet ()
{
	static char id[32] = "wheels";
	InspectorHeader (ICON_LC_PLANE_LANDING, "TOUCHDOWN SET", id, sizeof(id));
	ImGui::BeginChild ("##higr", ImVec2(0, 0), ImGuiChildFlags_None);
	ui::SectionHeader ("In use");
	static char when[64] = "anim:gear >= 1";
	FieldLabel ("When (a condition)");
	ImGui::SetNextItemWidth (-FLT_MIN);
	ui::PushFont (ui::GetFonts().mono, ui::SIZE_BODY);
	ImGui::InputText ("##when", when, sizeof(when));
	ui::PopFont ();
	ui::TextDim ("While the gear is fully down; otherwise the set \"belly\".");
	ui::SectionHeader ("Points");
	if (ImGui::BeginTable ("##pts", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn ("#", ImGuiTableColumnFlags_WidthFixed, ui::Px (18));
		ImGui::TableSetupColumn ("x"); ImGui::TableSetupColumn ("y"); ImGui::TableSetupColumn ("z");
		ImGui::TableSetupColumn ("", ImGuiTableColumnFlags_WidthFixed, ui::Px (56));
		ImGui::TableHeadersRow ();
		const vdef::TouchdownSet *ts = def.gear.sets.empty() ? nullptr : &def.gear.sets[0];
		for (size_t i = 0; ts && i < ts->points.size(); i++) {
			ImGui::TableNextRow ();
			if (i == 1) ImGui::TableSetBgColor (ImGuiTableBgTarget_RowBg0, ui::Col32 (ui::ACCENT, 0.16f));
			ImGui::TableNextColumn (); ImGui::Text ("%d", (int)i + 1);
			ui::PushFont (ui::GetFonts().mono, ui::SIZE_SMALL + 1);
			for (int k = 0; k < 3; k++) { ImGui::TableNextColumn (); ImGui::Text ("%.2f", ts->points[i].pos[k]); }
			ui::PopFont ();
			ImGui::TableNextColumn ();
			ui::PushFont (ui::GetFonts().body, ui::SIZE_SMALL);
			ImGui::TextDisabled (i < 3 ? "wheel" : "");
			ui::PopFont ();
		}
		ImGui::EndTable ();
	}
	float hw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	ui::SecondaryButton (ICON_LC_SPARKLES "  From the mesh", ImVec2(hw, 0));
	ImGui::SameLine ();
	ui::SecondaryButton (ICON_LC_PLUS "  Add a point", ImVec2(hw, 0));
	ui::SectionHeader ("Point 2");
	static double p2[3] = { -3.5, -2.57, -1.0 };
	FieldLabel ("Position [m]");
	VecField ("p2", p2, "");
	static float k = 1e6, d = 1e5, mu = 3, mul = 0.2f;
	ImGui::BeginGroup (); FieldLabel ("Stiffness"); NumberField ("##k", &k, "%.3g N/m", hw); ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup (); FieldLabel ("Damping"); NumberField ("##d", &d, "%.3g N s/m", hw); ImGui::EndGroup ();
	ImGui::BeginGroup (); FieldLabel ("Side friction"); NumberField ("##mu", &mu, "%.2f", hw); ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup (); FieldLabel ("Rolling friction"); NumberField ("##mul", &mul, "%.2f", hw); ImGui::EndGroup ();
	ui::TextDim ("Settles 4 cm under the ship's weight on Earth.");
	ui::SectionHeader ("Wheels");
	static bool steer = true;
	ui::Toggle ("Nose-wheel steering", &steer);
	static float brake = 200;
	FieldLabel ("Brake force");
	NumberField ("##brk", &brake, "%.0f kN");
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarMockup::DrawAero ()
{
	InspectorHeader (ICON_LC_WIND, "AERODYNAMICS", nullptr, 0);
	ui::PushFont (ui::GetFonts().strong, ui::SIZE_LARGE);
	ImGui::TextUnformatted ("Wings and body");
	ui::PopFont ();
	ImGui::BeginChild ("##hiae", ImVec2(0, 0), ImGuiChildFlags_None);
	ui::SectionHeader ("Model");
	static int model = 0;
	static const char *models[] = { "From the shape", "Flat plate", "Table" };
	ui::Segmented ("##aem", models, 3, &model);
	ui::TextDim ("Computed from the mesh's silhouettes; the lift acts 3 %% of a mean chord behind the CG, so it flies stable.");
	static float margin = 3.0f;
	FieldLabel ("Stability margin");
	ui::Slider ("##margin", &margin, 0.0f, 10.0f, "%.1f %%");
	ui::SectionHeader ("Result");
	if (ImGui::BeginTable ("##aer", 2, ImGuiTableFlags_SizingStretchSame)) {
		auto cell = [](const char *l, const char *v) {
			ImGui::TableNextColumn ();
			FieldLabel (l);
			ui::PushFont (ui::GetFonts().mono, ui::SIZE_BODY);
			ImGui::TextUnformatted (v);
			ui::PopFont ();
		};
		cell ("Lift slope", "415 m²/rad"); cell ("Drag at 0°", "3.6 m²");
		cell ("Best glide", "5.9 at 9°"); cell ("Stall", "21°");
		ImGui::EndTable ();
	}
	ui::SectionHeader ("Control surfaces");
	ui::ListRow ("##s1", ICON_LC_MOVE_VERTICAL, "elevator", "1.4 m²  ·  anim elevator", false);
	ui::ListRow ("##s2", ICON_LC_MOVE_HORIZONTAL, "rudder", "0.8 m²  ·  anim rudder", false);
	ui::ListRow ("##s3", ICON_LC_ROTATE_CCW, "ailerons", "2 x 0.3 m²", false);
	ui::SecondaryButton (ICON_LC_PLUS "  Add a surface", ImVec2(-FLT_MIN, 0));
	ui::TextDim ("The elevator trims from -4° to 14° angle of attack.");
	ui::SectionHeader ("Body");
	static bool bodyAuto = true;
	ui::Toggle ("Body drag from the shape", &bodyAuto);
	ui::ScrollFade ();
	ImGui::EndChild ();
}

// ---- figures, top left of the view ------------------------------------------

void HangarMockup::DrawStats ()
{
	const ui::Fonts &f = ui::GetFonts ();
	ImVec2 p (m + lw + m, top + m);
	ImGui::SetNextWindowSizeConstraints (ImVec2(ui::Px (236), 0), ImVec2(ui::Px (236), FLT_MAX));
	if (BeginArea ("##hstats", p, ImVec2(ui::Px (236), 0), 0.88f, ImGuiWindowFlags_AlwaysAutoResize)) {
		auto row = [&](const char *l, const char *v, ui::Colour c = ui::TEXT) {
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
			ImGui::TextUnformatted (l);
			ImGui::PopStyleColor ();
			ui::PopFont ();
			ImGui::SameLine (ui::Px (112));
			ui::PushFont (f.mono, ui::SIZE_BODY - 1);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
			ImGui::TextUnformatted (v);
			ImGui::PopStyleColor ();
			ui::PopFont ();
		};
		row ("Mass", "18.2 t");
		row ("  empty", "11.0 t");
		row ("  fuel", "7.2 t");
		row ("Delta-v", "4.71 km/s");
		row ("TWR, Earth", "1.79");
		row ("TWR, hover", "1.07", ui::CAUTION);
		row ("Floats", "yes, 0.95 m");
	}
	ImGui::End ();
}

// ---- the checks, along the bottom ---------------------------------------------

void HangarMockup::DrawChecks ()
{
	const ui::Fonts &f = ui::GetFonts ();
	float x = m + lw + m, w = ds.x - x - m - rw - m;
	if (!BeginArea ("##hchecks", ImVec2(x, ds.y - m - chkH), ImVec2(w, chkH))) { ImGui::End (); return; }
	// the summary line
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT));
	ui::PushFont (f.medium, ui::SIZE_BODY);
	ImGui::TextUnformatted (ICON_LC_LIST_CHECKS "  Checks");
	ui::PopFont ();
	ImGui::PopStyleColor ();
	ImGui::SameLine (0, ui::Px (14));
	ui::Badge ("1 error", ui::WARNING); ImGui::SameLine ();
	ui::Badge ("2 warnings", ui::CAUTION); ImGui::SameLine ();
	ui::Badge ("3 tips", ui::TEXT_DIM); ImGui::SameLine ();
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight ());
	ImGui::SetCursorPosY (ImGui::GetCursorPosY () - ui::Px (4));
	ui::IconButton (checksOpen ? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_UP, checksOpen ? "Hide the list" : "Show the list");
	if (checksOpen) {
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		struct Item { ui::Colour c; const char *icon, *text, *where; };
		static const Item items[] = {
			{ ui::WARNING, ICON_LC_CIRCLE_X, "Thruster has no tank: it gives no thrust", "thrusters/hover3" },
			{ ui::CAUTION, ICON_LC_TRIANGLE_ALERT, "Hover engines lift only 1.07 times the weight on Earth", "groups/hover" },
			{ ui::CAUTION, ICON_LC_TRIANGLE_ALERT, "Touchdown points 1, 2 and 3 are nearly in a line", "gear/belly" },
			{ ui::TEXT_DIM, ICON_LC_INFO, "No roll RCS: bank thrusters are missing (Auto RCS can add them)", "groups/rcs" },
			{ ui::TEXT_DIM, ICON_LC_INFO, "No attachment points: it cannot carry a payload", "attachments" },
			{ ui::TEXT_DIM, ICON_LC_INFO, "No thumbnail yet: saved with the next Save", "meta/thumbnail" },
		};
		ImGui::BeginChild ("##hchkl", ImVec2(0, 0), ImGuiChildFlags_None);
		for (int i = 0; i < 6; i++) {
			ImGui::PushID (i);
			ui::ListRow ("##chk", items[i].icon, items[i].text, items[i].where, i == 1, nullptr, items[i].c);
			ImGui::PopID ();
		}
		ui::ScrollFade ();
		ImGui::EndChild ();
	}
	ImGui::End ();
}

// ---- "Fly": where the flight starts ---------------------------------------------

void HangarMockup::DrawFly ()
{
	const ui::Fonts &f = ui::GetFonts ();
	float w = ui::Px (420);
	ImVec2 p (std::min (flyBtn.x + ui::Px (104) - w, ds.x - m - w), top + ui::Px (8));
	if (!BeginArea ("##hfly", p, ImVec2(w, ui::Px (560)), 1.0f)) { ImGui::End (); return; }
	ui::BringToFront ();
	ui::PushFont (f.strong, ui::SIZE_LARGE);
	ImGui::TextUnformatted ("Fly the ship");
	ui::PopFont ();
	ui::TextDim ("Saves it, then starts a flight. The flight ends back in the hangar.");
	ui::SectionHeader ("Start");
	static int start = 0;
	static const char *st[][3] = {
		{ ICON_LC_MAP_PIN, "Here, as it stands", "Cape Canaveral" },
		{ ICON_LC_PLANE_TAKEOFF, "Runway", "KSC Shuttle Landing Facility 33" },
		{ ICON_LC_ROCKET, "Launch pad", "KSC LC-39A" },
		{ ICON_LC_ORBIT, "Orbit", "300 km, circular, 51.6°" },
		{ ICON_LC_MOON, "Moon", "Brighton Beach, pad 1" },
		{ ICON_LC_DROPLETS, "Water", "Atlantic, off the Cape" },
	};
	for (int i = 0; i < 6; i++) {
		ImGui::PushID (i);
		if (ui::ListRow ("##st", st[i][0], st[i][1], st[i][2], start == i)) start = i;
		ImGui::PopID ();
	}
	ui::SectionHeader ("Fuel");
	static float fuel = 100;
	ui::Slider ("##fuel", &fuel, 0, 100, "%.0f %%");
	static bool back = true;
	ui::Toggle ("Back to the hangar when the flight ends", &back);
	float bh = ImGui::GetFrameHeight () * 1.5f;
	ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - ImGui::GetStyle().WindowPadding.y - bh));
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	ui::PrimaryButton (ICON_LC_ROCKET "  Save and fly", ImVec2(-FLT_MIN, bh));
	ImGui::PopStyleVar ();
	ImGui::End ();
}

// =======================================================================

void SessionStarted ()
{
	const char *m = getenv ("ORBITER_CREATOR_MOCKUP");
	if (!m || !*m || !strcmp (m, "new") || !strcmp (m, "page") || !g_pOrbiter || !g_pOrbiter->DlgMgr () || g_pOrbiter->IsBackdrop ()) return;
	HangarMockup *dlg = new HangarMockup (m); // (a mockup: one per session, not deleted)
	g_pOrbiter->DlgMgr ()->AddEntry (dlg);
	g_pOrbiter->DlgMgr ()->SetExclusive (dlg);
}

} // namespace creator
