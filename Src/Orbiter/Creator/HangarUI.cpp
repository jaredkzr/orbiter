// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the hangar's panels - the bar along the top (tools,
// overlays, undo, Save, Fly, leave), the outliner (the ship's elements),
// the figures card, the drop test and test fire bar, the checks along the
// bottom, the Fly popover and the question on leaving unsaved.
// (The inspector: Inspector.cpp; the 3D view: HangarView.cpp.)
// =======================================================================

#include "Hangar.h"
#include "TechLevel.h" // [r19] (task 6.4 fix 1: tech::StackLaunch)
#include "Stages.h" // [stages]
#include "GuideUI.h" // [guided]
#include "KitSession.h" // [catalogue]
#include "Build.h" // [build]
#include "FlightsUI.h" // [flights]
#include "ViewCube.h" // [layout19]
#include "Viewport.h" // [layout19]
#include "ShapeEdit.h" // [panes19]
#include "ShapePanes.h" // [panes19]
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace creator {

namespace {
	// a fixed panel window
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

	bool Chip (const char *label, bool on, const char *anchor = nullptr)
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
		if (anchor) uianchor::SetItem (anchor);
		return r;
	}

	std::string Fmt (const char *fmt, double v) { char b[64]; snprintf (b, sizeof(b), fmt, v); return b; }
	std::string Mass (double kg) { return kg >= 1000 ? Fmt ("%.2f t", kg / 1000) : Fmt ("%.0f kg", kg); }
}

const char *KindName (Kind k)
{
	switch (k) {
	case Kind::GENERAL: return "General";
	case Kind::MASS: return "Mass and balance";
	case Kind::CAMERA: return "Cockpit camera";
	case Kind::TANK: return "Tanks";
	case Kind::THRUSTER: return "Thrusters";
	case Kind::GROUPS: return "Groups";
	case Kind::GEAR: return "Gear";
	case Kind::DOCK: return "Docks";
	case Kind::ATTACH: return "Attachments";
	case Kind::AERO: return "Aerodynamics";
	case Kind::LIGHT: return "Lights";
	case Kind::SOUND: return "Sound and plumes";
	case Kind::ANIM: return "Animations";
	case Kind::ACTION: return "Actions and keys";
	default: return "";
	}
}

HangarDlg::HangarDlg (): ImGuiDialog ("Hangar")
{
	active = true;
}

void HangarDlg::Display ()
{
	Hangar &h = H();
	build::ApplyLook (); // [gizmo19] (hidden parts, X-ray: Build's, on the live ship; taken off for the picture and elsewhere)
	if (h.hideUi) return; // (the picture's frame)
	// [accfixD] a plain click on a number field takes typing (the whole number selected); a drag still drags. The tester typed
	// a field only after a double-click (M4). The hangar's own: put back for the rest of Orbiter when its panels are drawn
	struct ClickToType {
		bool was = ImGui::GetIO ().ConfigDragClickToInputText;
		ClickToType () { ImGui::GetIO ().ConfigDragClickToInputText = true; }
		~ClickToType () { ImGui::GetIO ().ConfigDragClickToInputText = was; }
	} clickToType;
	// [impl17] a frame of panels: what an edit replaces (the checks, the stages' model, a whole
	// definition) waits for its end or is kept to it - each panel holds references while it draws
	BeginFrame ();
	ds = ImGui::GetIO().DisplaySize;
	m = ui::Px (14);
	top = ui::Px (60);
	lw = ui::Px (300) + stages::RailWidth (); // [stages] (the rail, left of the left panel)
	rw = ui::Px (400);
	if (h.openChecks) checksOpen = true, h.openChecks = false; // [B1]
	chkH = checksOpen ? ui::Px (262) : ui::Px (48);
	// [layout19] Build: its panels are icon strips with cards floating over the view (design 19, 6.1;
	// U11); a second slim bar under the top one holds the figures, the tests and the camera (U12)
	int bench = stages::GetBench ();
	bool viewBench = true;
	stages::Layout lay;
	// (made again when the rail changes the workbench in this frame: the new one's panels drawn in their
	// own places at once - drawn a frame in the old one's places, a click aimed at them missed)
	shapeedit::Check (); // [shapeops19] (its part gone by an undo: out of Shape mode properly, the camera back)
	bool shaping = false; // [panes19]
	auto layout = [&]() {
		bench = stages::GetBench ();
		viewBench = bench != stages::COCKPIT && bench != stages::FLIGHTS;
		lw = ui::Px (300) + stages::RailWidth (), rw = ui::Px (400);
		if (bench == stages::BUILD) lw = stages::RailWidth () + build::StripWidth (), rw = build::StripWidth ();
		slimH = viewBench ? ui::Px (40) : 0;
		lay = stages::Layout{ top, m, lw, rw, chkH, ds, slimH };
		// [camera19] the 3D view the player sees: between the panels (and Build's open cards), under the
		// bars, above the checks and the guide
		float x0 = m + lw + m, x1 = ds.x - m - rw - m;
		if (bench == stages::BUILD) build::ViewSpan (lay, x0, x1);
		float gh = guideui::Height ();
		h.viewRect = ImVec4(x0, top + slimH + m, x1, ds.y - m - chkH - m - (gh > 0 ? gh + m : 0));
		// [panes19] Shape mode: the flat panes take the screen under the top bar; the 3D view is the preview
		// corner under the numbers column (the rail, the slim bar, the checks and the guide make way)
		shaping = bench == stages::BUILD && shapeedit::Active ();
		if (shaping) panes::Layout (ds, top, m, guideui::ShapeLineHeight ()), h.viewRect = panes::PreviewRect (); // [r19] (the guide's line kept)
	};
	layout ();
	if (h.keepInView > 0 && !h.respawn && --h.keepInView == 0) h.KeepInView (); // [camera19] (after a respawn, an axes switch)
	Shortcuts ();
	if (shaping != (stages::GetBench () == stages::BUILD && shapeedit::Active ())) layout (); // [panes19] (E, Esc: in or out of Shape mode)
	if (shaping) overView = false; // [panes19] (the panes take the mouse; the preview corner only shows the ship)
	else ViewInput ();
	DrawView ();
	if (viewBench && !shaping) { // [layout19] the view cube, top right of the view
		Vessel *ship = Ship ();
		View v;
		if (ship && v.Begin (ship)) viewcube::Draw (v, ImGui::GetBackgroundDrawList ());
	}
	DrawTopBar ();
	// [stages] the rail; the workbench's panels (Systems: v1's outliner and inspector)
	if (!shaping) stages::DrawRail (lay);
	if (stages::GetBench () != bench) layout (); // [layout19]
	if (stages::GetBench () == stages::SYSTEMS) { DrawOutliner (); DrawInspector (); }
	else stages::DrawBench (lay);
	if (viewBench && !shaping) DrawSlimBar (); // [cockpit] (its bench covers the view); [impl16] (the Flights report's header under them); [layout19] (was: the figures, hold and view cards)
	if (!shaping) DrawChecks (); // [panes19] (Shape mode: the part's checks in its numbers column)
	if (!shaping) guideui::Draw (lay); // [guided] the guide card (Guided level)
	else guideui::DrawShapeLine (); // [r19] Shape mode: the guide as one line (design 19, 7.6; task 8.1)
	if (flyOpen) DrawFly ();
	kit::DrawOffer (ds); // [catalogue]
	if (h.draftOffer) DrawDraftOffer (); // [impl17]
	if (h.confirmLeave) DrawLeave ();
	EndFrame (); // [impl17]
	AfterPanels ();
}

void HangarDlg::Shortcuts ()
{
	Hangar &h = H();
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput) return;
	if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_Z, false)) { if (h.doc.CanUndo ()) Undo (); } // [impl17] (done after the panels)
	if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_Y, false)) { if (h.doc.CanRedo ()) Redo (); }
	if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_S, false)) Save ();
	if (ImGui::IsKeyPressed (ImGuiKey_Delete, false) && !h.doc.readOnly && stages::GetBench () == stages::SYSTEMS) DeleteSelected (); // [stages]
	if (stages::GetBench () == stages::SYSTEMS) SystemsKeys (); // [gizmo19] (arrows, PgUp/PgDn, Ctrl+D)
	bool buildEsc = stages::GetBench () == stages::BUILD && build::Keys (); // [build] ([ ] R X Delete; Esc: the part in hand)
	flightsui::Keys (); // [flights] (Ctrl+F: fly again)
	if (!buildEsc && ImGui::IsKeyPressed (ImGuiKey_Escape, false)) {
		if (flyOpen) flyOpen = false;
		else if (h.confirmLeave) h.confirmLeave = false;
		else h.sel = Selection ();
	}
	if (!io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_F, false) && !(stages::GetBench () == stages::BUILD && shapeedit::Active ())) h.FrameSelection (); // [camera19] (was FrameShip: the 3/4 view of the ship); [panes19] (Shape mode: F fits a pane)
}

// ---- the bar along the top ------------------------------------------------------

void HangarDlg::DrawTopBar ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	ImGui::PushStyleVar (ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, 0.0f);
	if (BeginArea ("##htop", ImVec2(0, 0), ImVec2(ds.x, top), 1.0f)) {
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddLine (ImVec2(0, top - 1), ImVec2(ds.x, top - 1), ui::Col32 (ui::LINE), 1.0f);
		float cy = top * 0.5f;
		// where we are, and the ship
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		float hx = m + ui::Px (4);
		const char *place = ICON_LC_WAREHOUSE "  H A N G A R";
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), place);
		hx += ImGui::CalcTextSize (place).x + ui::Px (18);
		ui::PopFont ();
		dl->AddLine (ImVec2(hx - ui::Px (9), cy - ui::Px (12)), ImVec2(hx - ui::Px (9), cy + ui::Px (12)), ui::Col32 (ui::DIVIDER), 1.0f);
		ui::PushFont (f.strong, ui::SIZE_LARGE);
		std::string title = h.doc.def.meta.title.empty () ? h.cls : h.doc.def.meta.title;
		if (title.size () > 28) title = title.substr (0, 26) + "...";
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT), title.c_str());
		hx += ImGui::CalcTextSize (title.c_str()).x + ui::Px (10);
		ui::PopFont ();
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f + ui::Px (1)), ui::Col32 (ui::TEXT_DIM), h.cls.c_str());
		hx += ImGui::CalcTextSize (h.cls.c_str()).x + ui::Px (16);
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		float endX = hx; // [shapeops19] (where the left part of the bar ends)
		if (h.doc.readOnly) {
			dl->AddText (ImVec2(hx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), ICON_LC_EYE "  Example: read-only");
			endX += ImGui::CalcTextSize (ICON_LC_EYE "  Example: read-only").x;
		} else if (stages::Dirty ()) { // [stages] (any of a staged ship's definitions)
			dl->AddCircleFilled (ImVec2(hx + ui::Px (4), cy), ui::Px (4), ui::Col32 (ui::CAUTION));
			dl->AddText (ImVec2(hx + ui::Px (14), cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::CAUTION), "Unsaved changes");
			endX += ui::Px (14) + ImGui::CalcTextSize ("Unsaved changes").x;
		}
		ui::PopFont ();

		// [shapeops19] Build: the Assemble | Shape switch (design 19's mock-up); in Shape mode it and the breadcrumb take
		// the overlays' place, in Assemble it sits left of them where the bar has room. Shape takes the selected shaped part
		const bool shaping = stages::GetBench () == stages::BUILD && shapeedit::Active ();
		// (the overlays' left edge: on a wide screen Build's sit further right, the switch left of them)
		const float ovx = stages::GetBench () == stages::BUILD && !shaping && ds.x >= ui::Px (1500) ? ds.x * 0.5f - ui::Px (100) : ds.x * 0.5f - ui::Px (190);
		if (stages::GetBench () == stages::BUILD) {
			const std::string sel = build::S().sel;
			const vdef::Part *sp = sel.empty () ? nullptr : h.doc.def.FindPart (sel);
			bool canShape = shaping || (sp && kit::IsShapePart (h.doc.def, sel));
			float sw = ui::Px (250), fh = ImGui::GetFrameHeight ();
			float sx = shaping ? ds.x * 0.5f - ui::Px (270) : ovx - sw - ui::Px (18);
			if (sx >= endX + ui::Px (12)) {
				static const char *modes[] = { ICON_LC_BOXES "  Assemble", ICON_LC_PENCIL_RULER "  Shape" };
				int mode = shaping ? 1 : 0, was = mode;
				ImGui::SetCursorScreenPos (ImVec2(sx, cy - fh * 0.5f));
				ImGui::BeginChild ("##hmode", ImVec2(sw, fh), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
				ImGui::BeginDisabled (!canShape);
				ui::Segmented ("##hmodes", modes, 2, &mode);
				ImGui::EndDisabled ();
				ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
				ImGui::EndChild ();
				uianchor::Set ("hangar.mode.assemble", a.x + (b.x - a.x) * 0.25f, (a.y + b.y) * 0.5f);
				uianchor::Set ("hangar.mode.shape", a.x + (b.x - a.x) * 0.75f, (a.y + b.y) * 0.5f);
				if (mode != was) {
					if (mode == 0) shapeedit::Done ();
					else if (sp) shapeedit::Enter (vdef::DataOf (h.doc.def, *sp).id);
				}
			}
			if (shaping && shapeedit::Active ()) {
				ui::PushFont (f.medium, ui::SIZE_SMALL + 1);
				std::string crumb = std::string ("Build  " ICON_LC_CHEVRON_RIGHT "  ") + shapeedit::S().part + "  " ICON_LC_CHEVRON_RIGHT "  Shape";
				dl->AddText (ImVec2(ds.x * 0.5f + ui::Px (2), cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), crumb.c_str ());
				ui::PopFont ();
			}
		}

		// tools and overlays, in the middle
		// [layout19] the tools are Systems' (its handles); Build's parts move by their own means
		// [gizmo19] one Select tool: the selection's gizmo moves and turns it (Move and Rotate folded into it)
		if (stages::GetBench () == stages::SYSTEMS) {
			static const char *tools[] = { ICON_LC_MOUSE_POINTER_2 "  Select", ICON_LC_CROSSHAIR "  Place on mesh" };
			static const int toolOf[2] = { 0, 2 };
			float tw = ui::Px (300);
			float ox = ds.x * 0.5f - ui::Px (345);
			ImGui::SetCursorScreenPos (ImVec2(ox, cy - ImGui::GetFrameHeight () * 0.5f));
			ImGui::BeginChild ("##tools", ImVec2(tw, ImGui::GetFrameHeight ()), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
			int shown = 0;
			for (int i = 0; i < 2; i++) if (toolOf[i] == h.tool) shown = i;
			if (ui::Segmented ("##tool", tools, 2, &shown)) h.tool = toolOf[shown];
			ImGui::EndChild ();
			ImGui::SameLine (0, ui::Px (22));
		} else ImGui::SetCursorScreenPos (ImVec2(ovx, cy)); // ([shapeops19] was centre - 190 for every bench)
		float chipY = cy - (ImGui::GetFontSize () + ui::Px (10)) * 0.5f;
		if (!shaping) { // [shapeops19] (Shape mode: the switch and the breadcrumb instead)
		static const char *ov[] = { ICON_LC_CROSSHAIR " CG", ICON_LC_FLAME " Thrust", ICON_LC_WIND " Lift", ICON_LC_BOX " Hulls", ICON_LC_WAVES " Water" };
		static const char *ova[] = { "hangar.overlay.cg", "hangar.overlay.thrust", "hangar.overlay.lift", "hangar.overlay.hulls", "hangar.overlay.water" };
		for (int i = 0; i < 5; i++) {
			if (i) ImGui::SameLine (0, ui::Px (6));
			ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, chipY));
			if (Chip (ov[i], h.overlay[i], ova[i])) h.overlay[i] = !h.overlay[i];
		}
		// [gizmo19] X-ray: the hull drawn see-through (the parts' meshes faint, their outlines over them)
		ImGui::SameLine (0, ui::Px (6));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, chipY));
		if (Chip (ICON_LC_SCAN_EYE " X-ray", build::XRay (), "hangar.overlay.xray")) build::SetXRay (!build::XRay ());
		}

		// history, save, fly, leave
		float bh = ImGui::GetFrameHeight () * 1.15f;
		float bx = ds.x - m - ui::Px (34) - 2 * ui::Px (110) - ui::Px (80) - ui::Px (30);
		ImGui::SetCursorScreenPos (ImVec2(bx, cy - ImGui::GetFrameHeight () * 0.5f));
		ImGui::BeginDisabled (!h.doc.CanUndo ());
		if (ui::IconButton (ICON_LC_UNDO_2, "Undo (Ctrl+Z)")) Undo ();
		ImGui::EndDisabled ();
		ImGui::SameLine (0, ui::Px (2));
		ImGui::BeginDisabled (!h.doc.CanRedo ());
		if (ui::IconButton (ICON_LC_REDO_2, "Redo (Ctrl+Y)")) Redo ();
		ImGui::EndDisabled ();
		ImGui::SameLine (0, ui::Px (12));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - bh * 0.5f));
		ImGui::BeginDisabled (h.doc.readOnly);
		if (ui::SecondaryButton (ICON_LC_SAVE "  Save", ImVec2(ui::Px (104), bh))) Save ();
		ImGui::EndDisabled ();
		uianchor::SetItem ("hangar.save");
		ImGui::SameLine (0, ui::Px (8));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - bh * 0.5f));
		flyBtn = ImGui::GetCursorScreenPos ();
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
		if (ui::PrimaryButton (ICON_LC_ROCKET "  Fly", ImVec2(ui::Px (104), bh))) {
			flyOpen = !flyOpen;
			if (flyOpen && !flyPicked) flyWhere = DefaultFlyStart (h.doc.def); // [r19] (task 6.4 fix 1) the ship as it is now
		}
		ImGui::PopStyleVar ();
		uianchor::SetItem ("hangar.fly");
		ImGui::SameLine (0, ui::Px (10));
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, cy - ImGui::GetFrameHeight () * 0.5f));
		if (ui::IconButton (ICON_LC_LOG_OUT, "Back to the launchpad")) {
			if (stages::Dirty ()) h.confirmLeave = true; // [stages]
			else h.outcome = Hangar::LEAVE;
		}
		uianchor::SetItem ("hangar.leave");
	}
	ImGui::End ();
	ImGui::PopStyleVar (2);

	// the last thing done, under the bar for a few seconds
	if (!h.status.empty () && h.statusT < 6.0) {
		ui::PushFont (f.medium, ui::SIZE_SMALL + 1);
		ImVec2 ts = ImGui::CalcTextSize (h.status.c_str());
		ui::PopFont ();
		ImVec2 pad (ui::Px (14), ui::Px (8));
		ImVec2 p (ds.x * 0.5f - ts.x * 0.5f - pad.x, top + ui::Px (10));
		if (stages::GetBench () == stages::BUILD && shapeedit::Active ()) p.y = ds.y - m - ts.y - 2 * pad.y - ui::Px (10); // [shapeops19] (Shape mode: at the foot, off the tool row)
		ImDrawList *dl = ImGui::GetForegroundDrawList ();
		dl->AddRectFilled (p, ImVec2(p.x + ts.x + 2 * pad.x, p.y + ts.y + 2 * pad.y), ui::Col32 (ui::WINDOW, 0.97f), ui::Px (8));
		dl->AddRect (p, ImVec2(p.x + ts.x + 2 * pad.x, p.y + ts.y + 2 * pad.y), ui::Col32 (h.statusError ? ui::WARNING : ui::LINE), ui::Px (8));
		ui::PushFont (f.medium, ui::SIZE_SMALL + 1);
		dl->AddText (ImVec2(p.x + pad.x, p.y + pad.y), ui::Col32 (h.statusError ? ui::WARNING : ui::TEXT), h.status.c_str());
		ui::PopFont ();
	}
}

// ---- the ship's elements, on the left --------------------------------------------

void HangarDlg::DrawOutliner ()
{
	Hangar &h = H();
	const vdef::VesselDef &d = h.doc.def;
	float y = top + m;
	float rail = stages::RailWidth (); // [stages] (right of the rail)
	if (!BeginArea ("##houtline", ImVec2(m + rail, y), ImVec2(lw - rail, ds.y - y - m))) { ImGui::End (); return; }
	stages::DrawOutlinerBanner (); // [stages] (a staged ship: which definition)

	auto category = [&](const char *icon, Kind k, int count) {
		char cnt[16] = "";
		if (count >= 0) snprintf (cnt, sizeof(cnt), "%d", count);
		bool open = h.sel.kind == k && count >= 0;
		ImGui::PushID ((int)k);
		bool selected = h.sel.kind == k && h.sel.id.empty () && h.sel.point < 0;
		if (ui::ListRow ("##cat", open ? ICON_LC_CHEVRON_DOWN : icon, KindName (k), cnt, selected)) {
			h.sel = Selection ();
			h.sel.kind = k;
		}
		uianchor::SetItem ((std::string ("hangar.cat.") + KindName (k)).c_str());
		ImGui::PopID ();
		return open;
	};
	auto element = [&](const char *icon, Kind k, const std::string &id, const char *detail) {
		ImGui::Indent (ui::Px (22));
		ImGui::PushID (id.c_str());
		bool on = h.sel.kind == k && h.sel.id == id;
		if (ui::ListRow ("##el", icon, id.c_str(), detail, on && h.sel.point < 0, nullptr, on ? ui::ACCENT : ui::TEXT_FAINT)) {
			h.sel = Selection ();
			h.sel.kind = k, h.sel.id = id;
		}
		uianchor::SetItem (("hangar.el." + id).c_str());
		ImGui::PopID ();
		ImGui::Unindent (ui::Px (22));
	};
	auto role = [&](const std::string &id) -> const char * {
		for (auto &x : d.groups.main) if (x == id) return "main";
		for (auto &x : d.groups.hover) if (x == id) return "hover";
		for (auto &x : d.groups.retro) if (x == id) return "retro";
		for (auto &g : d.groups.rcs) for (auto &x : g.second) if (x == id) return "rcs";
		return "";
	};

	ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(ui::Px (6), ui::Px (1)));
	ImGui::BeginChild ("##hotree", ImVec2(0, -ImGui::GetFrameHeight () * 1.4f), ImGuiChildFlags_None);
	ui::SectionHeader ("Ship");
	category (ICON_LC_INFO, Kind::GENERAL, -1);
	category (ICON_LC_WEIGHT, Kind::MASS, -1);
	category (ICON_LC_VIDEO, Kind::CAMERA, -1);
	ui::SectionHeader ("Propulsion");
	if (category (ICON_LC_FUEL, Kind::TANK, (int)d.tanks.size()))
		for (auto &t : d.tanks) element (ICON_LC_FUEL, Kind::TANK, t.id, Mass (t.capacity).c_str());
	if (category (ICON_LC_FLAME, Kind::THRUSTER, (int)d.thrusters.size()))
		for (auto &t : d.thrusters) element (ICON_LC_FLAME, Kind::THRUSTER, t.id, role (t.id));
	category (ICON_LC_GIT_BRANCH, Kind::GROUPS, -1);
	ui::SectionHeader ("Ground and docking");
	if (category (ICON_LC_PLANE_LANDING, Kind::GEAR, (int)d.gear.sets.size()))
		for (auto &g : d.gear.sets) element (ICON_LC_TRIANGLE, Kind::GEAR, g.id, g.when.empty () || g.when == "default" ? "otherwise" : "when ...");
	if (category (ICON_LC_LINK, Kind::DOCK, (int)d.docks.size()))
		for (auto &t : d.docks) element (ICON_LC_LINK, Kind::DOCK, t.id, "");
	if (category (ICON_LC_ANCHOR, Kind::ATTACH, (int)d.attachments.size()))
		for (auto &t : d.attachments) element (ICON_LC_ANCHOR, Kind::ATTACH, t.id, t.toParent ? "to a parent" : "for a child");
	ui::SectionHeader ("Flight");
	category (ICON_LC_WIND, Kind::AERO, -1);
	ui::SectionHeader ("Look and sound");
	if (category (ICON_LC_LIGHTBULB, Kind::LIGHT, (int)d.lights.size()))
		for (auto &t : d.lights) element (ICON_LC_LIGHTBULB, Kind::LIGHT, t.id, t.type.c_str());
	category (ICON_LC_VOLUME_2, Kind::SOUND, -1);
	ui::SectionHeader ("Behaviour");
	if (category (ICON_LC_ROTATE_3D, Kind::ANIM, (int)d.animations.size()))
		for (auto &t : d.animations) element (ICON_LC_ROTATE_3D, Kind::ANIM, t.id, "");
	if (category (ICON_LC_KEYBOARD, Kind::ACTION, (int)d.actions.size()))
		for (auto &t : d.actions) element (ICON_LC_KEYBOARD, Kind::ACTION, t.id, t.keys.empty () ? "" : t.keys[0].c_str());
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::PopStyleVar ();
	ImGui::BeginDisabled (h.doc.readOnly);
	if (ui::SecondaryButton (ICON_LC_PLUS "  Add", ImVec2(-FLT_MIN, ImGui::GetFrameHeight () * 1.2f))) ImGui::OpenPopup ("##hadd");
	ImGui::EndDisabled ();
	uianchor::SetItem ("hangar.add");
	// (above the button, where it stays: opened below, it would be moved up a frame later)
	ImGui::SetNextWindowPos (ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y - ui::Px (6)), ImGuiCond_Always, ImVec2(0, 1));
	ImGui::SetNextWindowSize (ImVec2(ImGui::GetItemRectSize().x, 0));
	if (ImGui::BeginPopup ("##hadd")) {
		static const struct { Kind k; const char *label; } adds[] = {
			{ Kind::TANK, ICON_LC_FUEL "  Tank" }, { Kind::THRUSTER, ICON_LC_FLAME "  Thruster" },
			{ Kind::GEAR, ICON_LC_PLANE_LANDING "  Touchdown set" }, { Kind::DOCK, ICON_LC_LINK "  Dock" },
			{ Kind::ATTACH, ICON_LC_ANCHOR "  Attachment" }, { Kind::LIGHT, ICON_LC_LIGHTBULB "  Light" },
			{ Kind::ANIM, ICON_LC_ROTATE_3D "  Animation" }, { Kind::ACTION, ICON_LC_KEYBOARD "  Action" } };
		for (auto &a : adds) {
			if (ui::ComboItem (a.label, false)) { AddElement (a.k); ImGui::CloseCurrentPopup (); }
			uianchor::SetItem ((std::string ("hangar.add.") + KindName (a.k)).c_str());
		}
		ImGui::EndPopup ();
	}
	ImGui::End ();
}

// ---- [layout19] the second bar: the figures, the drop test and test fire, the view and the
// hangar's place, each with a text label (design 19, 6.1; the user's U12: mock-up A) ------------

namespace { float slimOverlap = 0; } // [layout19] (the probe's: the stats running into the controls [px])
float SlimBarOverlap () { return slimOverlap; }

void HangarDlg::DrawSlimBar ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	float x0 = m + lw + m, x1 = ds.x - m - rw - m;
	float y = top + ui::Px (4), bh = slimH - ui::Px (6);
	const float padX = ui::Px (9), inGroup = ui::Px (2), between = ui::Px (4), divider = ui::Px (18);
	auto pill = [&](const char *label, bool on, const char *anchor, const char *tip = nullptr) {
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (7));
		ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(padX, ui::Px (4)));
		ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::Col (ui::ACCENT, 0.22f) : ui::Col (ui::RAISED, 0.85f));
		ImGui::PushStyleColor (ImGuiCol_ButtonHovered, on ? ui::Col (ui::ACCENT, 0.30f) : ui::Col (ui::RAISED_HOVER));
		ImGui::PushStyleColor (ImGuiCol_ButtonActive, ui::Col (ui::ACCENT, 0.34f));
		ImGui::PushStyleColor (ImGuiCol_Text, on ? ui::Col (ui::ACCENT) : ui::Col (ui::TEXT));
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		bool r = ImGui::Button (label);
		ui::PopFont ();
		ImGui::PopStyleColor (4);
		ImGui::PopStyleVar (2);
		if (anchor) uianchor::SetItem (anchor);
		if (tip && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%s", tip);
		return r;
	};
	auto pillW = [&](const char *label) {
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		std::string vis (label);
		size_t hh = vis.find ("##");
		if (hh != std::string::npos) vis.erase (hh);
		float w = ImGui::CalcTextSize (vis.c_str ()).x + 2 * padX;
		ui::PopFont ();
		return w;
	};
	// the figures, most needed first (dropped from the end when the bar is short)
	const Figures &fg = stages::CardFigures (h.fig); // [stages] (a staged ship in hand: the whole stack)
	struct Stat { std::string label, val; ui::Colour c; };
	std::vector<Stat> stats;
	if (stages::CardIsStack ()) stats.push_back ({ ICON_LC_LAYERS, "stack", ui::TEXT });
	stats.push_back ({ "Mass", Mass (fg.full), ui::TEXT });
	stats.push_back ({ stages::CardIsStack () ? "TWR lift-off" : "TWR", fg.hasMain ? Fmt ("%.2f", fg.twrMain) : "-", fg.hasMain && fg.twrMain < 1 ? ui::TEXT_DIM : ui::TEXT });
	stats.push_back ({ "\xce\x94v", fg.dv > 0 ? Fmt ("%.2f km/s", fg.dv / 1000) : "-", ui::TEXT });
	if (fg.hasHover) stats.push_back ({ "TWR hover", Fmt ("%.2f", fg.twrHover), fg.twrHover < 1.1 ? ui::CAUTION : ui::TEXT });
	stats.push_back ({ "fuel", Mass (fg.fuel), ui::TEXT });
	stats.push_back ({ "empty", Mass (fg.dry), ui::TEXT });
	if (!stages::CardIsStack ()) // [r19] (task 8.2) the speeds read-out (partsaero::AirSpeeds: stall and VR full, landing empty; a stack's card: its own figures, none)
		stats.push_back ({ "Stall/VR/land", fg.hasSpeeds ? Fmt ("%.0f / ", fg.vStall) + (fg.vTakeoff < 0 ? std::string ("never / ") : Fmt ("%.0f / ", fg.vTakeoff)) + Fmt ("%.0f m/s", fg.vLanding) : std::string ("n/a"),
			fg.hasSpeeds && fg.vTakeoff < 0 ? ui::CAUTION : ui::TEXT }); // [r19] (accfix C, M2: VR never - the elevators cannot raise the nose)
	stats.push_back ({ "Floats", !h.floatKnown ? "-" : h.floats ? Fmt ("yes, %.2f m", h.floatDepth) : "no", h.floatKnown && !h.floats ? ui::CAUTION : ui::TEXT });
	{ // [accfixA] (tests: the figures as the bar shows them - StatShown)
		auto &shown = StatsShown ();
		shown.clear ();
		for (const Stat &st : stats) shown[st.label] = st.val;
	}
	auto statW = [&](const Stat &st) {
		ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
		float w = ImGui::CalcTextSize (st.label.c_str ()).x + ui::Px (6);
		ui::PopFont ();
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		w += ImGui::CalcTextSize (st.val.c_str ()).x + ui::Px (16);
		ui::PopFont ();
		return w;
	};
	// the controls, with their words or (short of room) their icons
	static const char *fires[2][3] = { { ICON_LC_FLAME " Fire main", ICON_LC_FLAME " Fire hover", ICON_LC_FLAME " Fire retro" },
		{ ICON_LC_FLAME "##fmain", ICON_LC_FLAME " H##fhover", ICON_LC_FLAME " R##fretro" } };
	static const char *dropL[2] = { ICON_LC_ARROW_DOWN_TO_LINE " Drop test", ICON_LC_ARROW_DOWN_TO_LINE "##drop" };
	static const char *upL[2] = { ICON_LC_ARROW_UP_NARROW_WIDE " Upright", ICON_LC_ARROW_UP_NARROW_WIDE "##upright" };
	static const char *axL[2] = { ICON_LC_ROTATE_3D " Ship axes", ICON_LC_ROTATE_3D "##axes" };
	static const char *places[] = { "Ground", "Pad", "Orbit" };
	const std::vector<std::string> *grp[3] = { &h.doc.def.groups.main, &h.doc.def.groups.hover, &h.doc.def.groups.retro };
	auto controlsW = [&](int ic) {
		float w = pillW (dropL[ic]);
		for (int i = 0; i < 3; i++) if (!grp[i]->empty ()) w += between + pillW (fires[ic][i]);
		w += between + pillW (ICON_LC_ROTATE_CCW) + divider;
		w += pillW (upL[ic]) + inGroup + pillW (axL[ic]) + divider;
		for (int i = 0; i < 3; i++) w += pillW (places[i]) + (i ? inGroup : 0);
		return w;
	};
	float avail = x1 - x0 - ui::Px (28) - ui::Px (12);
	float statsW = 0;
	for (const Stat &st : stats) statsW += statW (st);
	int ic = statsW + controlsW (0) <= avail ? 0 : 1;
	float rightW = controlsW (ic);
	while (!stats.empty () && statsW + rightW > avail) { statsW -= statW (stats.back ()); stats.pop_back (); }

	ImGui::PushStyleVar (ImGuiStyleVar_WindowMinSize, ImVec2(1, 1)); // (the theme's least height is more than the bar's)
	bool slimOpen = BeginArea ("##hslim", ImVec2(x0, y), ImVec2(x1 - x0, bh), 0.88f);
	ImGui::PopStyleVar ();
	if (slimOpen) {
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		float cy = y + bh * 0.5f, x = x0 + ui::Px (14);
		for (const Stat &st : stats) {
			ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
			dl->AddText (ImVec2(x, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), st.label.c_str ());
			x += ImGui::CalcTextSize (st.label.c_str ()).x + ui::Px (6);
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_SMALL);
			dl->AddText (ImVec2(x, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (st.c), st.val.c_str ());
			x += ImGui::CalcTextSize (st.val.c_str ()).x + ui::Px (16);
			ui::PopFont ();
		}
		float rx = x1 - ui::Px (14) - rightW;
		slimOverlap = std::max (0.0f, x - ui::Px (4) - rx);
		ImGui::SetCursorScreenPos (ImVec2(rx, cy - (ImGui::GetFontSize () + ui::Px (8)) * 0.5f));
		ImGui::BeginGroup ();
		bool ground = h.env == GROUND;
		ImGui::BeginDisabled (!ground || !h.heldValid || h.hold != Hangar::HELD || h.fireT > 0);
		if (pill (dropL[ic], false, "hangar.drop", ground ? (ic ? "Drop test" : nullptr) : "On the ground only")) DropTest ();
		ImGui::EndDisabled ();
		ImGui::BeginDisabled (!h.heldValid || h.hold != Hangar::HELD || h.fireT > 0);
		static const char *fa[3] = { "hangar.fire.main", "hangar.fire.hover", "hangar.fire.retro" };
		static const char *ft[3] = { "Fire main", "Fire hover", "Fire retro" };
		for (int i = 0; i < 3; i++) {
			if (grp[i]->empty ()) continue;
			ImGui::SameLine (0, between);
			if (pill (fires[ic][i], false, fa[i], ic ? ft[i] : nullptr)) TestFire (i);
		}
		ImGui::EndDisabled ();
		ImGui::SameLine (0, between);
		ImGui::BeginDisabled (h.hold == Hangar::HELD && h.fireT <= 0);
		if (pill (ICON_LC_ROTATE_CCW, false, "hangar.reset", "Back where it stood")) { h.fireT = 0; ResetHold (); }
		ImGui::EndDisabled ();
		ImGui::SameLine (0, divider);
		{ ImVec2 c = ImGui::GetCursorScreenPos (); dl->AddLine (ImVec2(c.x - divider * 0.5f, cy - ui::Px (10)), ImVec2(c.x - divider * 0.5f, cy + ui::Px (10)), ui::Col32 (ui::DIVIDER), 1.0f); }
		bool upright = CameraUpright ();
		ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(inGroup, 0));
		if (pill (upL[ic], upright, "hangar.view.upright", "Upright: up is the local vertical (a rocket on its tail)") && !upright) SetCameraUpright (true);
		ImGui::SameLine ();
		if (pill (axL[ic], !upright, "hangar.view.axes", "Ship axes: the view turns with the ship") && upright) SetCameraUpright (false);
		ImGui::PopStyleVar ();
		ImGui::SameLine (0, divider);
		{ ImVec2 c = ImGui::GetCursorScreenPos (); dl->AddLine (ImVec2(c.x - divider * 0.5f, cy - ui::Px (10)), ImVec2(c.x - divider * 0.5f, cy + ui::Px (10)), ui::Col32 (ui::DIVIDER), 1.0f); }
		// [stages] where the hangar stands: moved, it opens again there
		static const Env envOf[3] = { GROUND, PAD, ORBIT };
		int place = h.env == PAD ? 1 : h.env == ORBIT ? 2 : 0;
		ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2(inGroup, 0));
		ImVec2 pa = ImGui::GetCursorScreenPos ();
		for (int i = 0; i < 3; i++) {
			if (i) ImGui::SameLine ();
			if (pill (places[i], i == place, nullptr, "Where the hangar stands: the KSC apron, on the pad upright on a launch stand, or in orbit") && i != place) stages::MoveTo (envOf[i]);
		}
		ImVec2 pb = ImGui::GetItemRectMax ();
		uianchor::Set ("hangar.place", (pa.x + pb.x) * 0.5f, cy);
		ImGui::PopStyleVar ();
		ImGui::EndGroup ();
	}
	ImGui::End ();
	// what a drop test or a test fire is doing, under the bar
	std::string say;
	if (h.hold == Hangar::DROPPING) say = Fmt ("Dropping... %.1f s", h.dropT);
	else if (h.hold == Hangar::SETTLED) say = h.dropResult;
	else if (h.fireT > 0) say = Fmt ("Firing, held in place... %.1f s", h.fireT);
	if (!say.empty ()) {
		ui::PushFont (f.medium, ui::SIZE_SMALL);
		ImVec2 ts = ImGui::CalcTextSize (say.c_str ());
		ImVec2 p (x1 - ts.x - ui::Px (24), top + slimH + ui::Px (4));
		ImDrawList *dl = ImGui::GetForegroundDrawList ();
		dl->AddRectFilled (p, ImVec2(p.x + ts.x + ui::Px (20), p.y + ts.y + ui::Px (10)), ui::Col32 (ui::WINDOW, 0.9f), ui::Px (6));
		dl->AddText (ImVec2(p.x + ui::Px (10), p.y + ui::Px (5)), ui::Col32 (ui::TEXT_DIM), say.c_str ());
		ui::PopFont ();
	}
}

// ---- the checks, along the bottom ------------------------------------------------

void HangarDlg::DrawChecks ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	float x = m + lw + m, w = ds.x - x - m - rw - m;
	if (!BeginArea ("##hchecks", ImVec2(x, ds.y - m - chkH), ImVec2(w, chkH))) { ImGui::End (); return; }
	// [impl13] at the Guided level: the checks about the ship as flown, in its words (the file's own
	// notes and warnings are the Full level's)
	const bool guided = !stages::Full ();
	auto shown = [&](const Check &c) { return !(guided && c.dev); };
	int n[3] = { 0, 0, 0 };
	for (auto &c : h.checks) if (shown (c)) n[c.level]++;
	ui::PushFont (f.medium, ui::SIZE_BODY);
	ImGui::TextUnformatted (ICON_LC_LIST_CHECKS "  Checks");
	ui::PopFont ();
	ImGui::SameLine (0, ui::Px (14));
	char b[64];
	if (n[0]) { snprintf (b, sizeof(b), "%d error%s", n[0], n[0] > 1 ? "s" : ""); ui::Badge (b, ui::WARNING); ImGui::SameLine (); }
	if (n[1]) { snprintf (b, sizeof(b), "%d warning%s", n[1], n[1] > 1 ? "s" : ""); ui::Badge (b, ui::CAUTION); ImGui::SameLine (); }
	if (n[2]) { snprintf (b, sizeof(b), "%d tip%s", n[2], n[2] > 1 ? "s" : ""); ui::Badge (b, ui::TEXT_DIM); ImGui::SameLine (); }
	if (!n[0] && !n[1]) { ui::Badge ("Ready to fly", ui::SUCCESS); ImGui::SameLine (); }
	if (!stages::Full () && guide::Hidden (h.doc.def) && !h.doc.readOnly) { // [guided] (the guide hidden: shown again from here)
		if (ui::SecondaryButton (ICON_LC_COMPASS "  Guide")) { guide::Hide (h.doc.def, false); Edited (); }
		uianchor::SetItem ("guide.unhide");
		ImGui::SameLine ();
	}
	guideui::ChecksLine (); // [guided] (Stages, Cockpit: the guide's line)
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight ());
	ImGui::SetCursorPosY (ImGui::GetCursorPosY () - ui::Px (4));
	if (ui::IconButton (checksOpen ? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_UP, checksOpen ? "Hide the list" : "Show the list")) checksOpen = !checksOpen;
	uianchor::SetItem ("hangar.checks");
	if (checksOpen) {
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		ImGui::BeginChild ("##hchkl", ImVec2(0, 0), ImGuiChildFlags_None);
		static const ui::Colour col[3] = { ui::WARNING, ui::CAUTION, ui::TEXT_DIM };
		static const char *icon[3] = { ICON_LC_CIRCLE_X, ICON_LC_TRIANGLE_ALERT, ICON_LC_INFO };
		int row = 0;
		std::string fixAsked; // [impl17] (done after the list: the fix remakes the checks it is drawn from)
		for (size_t i = 0; i < h.checks.size(); i++) {
			const Check &c = h.checks[i];
			if (!shown (c)) continue;
			ImGui::PushID ((int)i);
			Selection s = SelectionOf (c.path);
			const std::string &words = guided && !c.guided.empty () ? c.guided : c.text;
			if (ui::ListRow ("##chk", icon[c.level], words.c_str(), guided ? "" : c.path.c_str(), s.kind != Kind::NONE && s == h.sel, nullptr, col[c.level]))
				h.sel = s;
			uianchor::SetItem (("hangar.check." + std::to_string (row++)).c_str());
			if (!c.fix.empty () && !stages::Full () && !h.doc.readOnly) { // [guided] the check's Fix it
				ImGui::Indent (ui::Px (34));
				std::string fl = std::string (ICON_LC_WAND_SPARKLES "  Fix it: ") + FixWords (c.fix);
				if (ui::SecondaryButton (fl.c_str ()) && fixAsked.empty ()) fixAsked = c.fix;
				uianchor::SetItem (("hangar.fix." + c.fix).c_str());
				ImGui::Unindent (ui::Px (34));
			}
			ImGui::PopID ();
		}
		if (!row) ui::TextDim ("Nothing to say: it is ready to fly.");
		ui::ScrollFade ();
		ImGui::EndChild ();
		if (!fixAsked.empty ()) ApplyFix (fixAsked);
	}
	ImGui::End ();
}

// ---- Fly: where the flight starts ------------------------------------------------

// [accfixA] the top bar's figures as last drawn (label -> value), for the tests' probe (creator.stat)
std::map<std::string, std::string> &StatsShown () { static std::map<std::string, std::string> m; return m; }
std::string StatShown (const std::string &label)
{
	auto it = StatsShown ().find (label);
	return it == StatsShown ().end () ? std::string () : it->second;
}

void HangarDlg::DrawFly ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	float w = ui::Px (430);
	ImVec2 p (std::min (flyBtn.x + ui::Px (104) - w, ds.x - m - w), top + ui::Px (8));
	if (!BeginArea ("##hfly", p, ImVec2(w, 0), 1.0f, ImGuiWindowFlags_AlwaysAutoResize)) { ImGui::End (); return; }
	ui::BringToFront ();
	ui::PushFont (f.strong, ui::SIZE_LARGE);
	ImGui::TextUnformatted ("Fly the ship");
	ui::PopFont ();
	ui::TextDim (h.doc.readOnly ? "Starts a flight with the ship as it is saved." : "Saves it, then starts a flight. The flight ends back in the hangar.");
	ui::SectionHeader ("Start");
	static const char *st[][3] = {
		{ ICON_LC_MAP_PIN, "Here, as it stands", "the hangar" },
		{ ICON_LC_PLANE_TAKEOFF, "Runway", "Cape Canaveral SLF 33" },
		{ ICON_LC_ROCKET, "Launch pad", "Cape Canaveral, pad 1" },
		{ ICON_LC_ORBIT, "Orbit", "300 km over Earth" },
		{ ICON_LC_MOON, "Moon", "Brighton Beach, pad 1" },
		{ ICON_LC_DROPLETS, "Water", "the Atlantic, off the Cape" },
	};
	for (int i = 0; i < 6; i++) {
		ImGui::PushID (i);
		if (ui::ListRow ("##st", st[i][0], st[i][1], st[i][2], flyWhere == i)) flyWhere = i, flyPicked = true;
		uianchor::SetItem ((std::string ("hangar.fly.") + st[i][1]).c_str());
		ImGui::PopID ();
	}
	if (tech::LaunchChoosable (h.doc.def)) { // [accfixA] fix 1: how it launches - the player's choice, the rule's until picked
		ui::SectionHeader ("Launch");
		static const char *launchL[2] = { "Upright from the pad", "Level from the runway" };
		const bool chosen = !tech::LaunchChoice (h.doc.def).empty ();
		const bool offAxis = tech::UprightLaunch (h.doc.def) && tech::ThrustOffAxis (h.doc.def); // ([accfixA] fix 2: it is not stood up)
		// (shown: the choice, else what the ship does - its default start agrees: tech::FlyStartDefault)
		int sel = chosen ? (tech::LaunchChoice (h.doc.def) == "upright" ? 0 : 1) : (tech::StackLaunch (h.doc.def) ? 0 : 1);
		bool clicked = false;
		ImGui::BeginDisabled (h.doc.readOnly);
		ui::Segmented ("##launch", launchL, 2, &sel, &clicked);
		if (clicked && (!chosen || tech::LaunchChoice (h.doc.def) != (sel == 0 ? "upright" : "level"))) {
			// ([accfixA] fix 2: a click on the option shown records it too - the player's own choice from then on)
			tech::SetLaunchChoice (h.doc.def, sel == 0 ? "upright" : "level");
			Edited (); // (the author's choice: kept by Save)
			if (!flyPicked) flyWhere = DefaultFlyStart (h.doc.def);
		}
		ImGui::EndDisabled ();
		uianchor::SetItem ("hangar.fly.launch");
		ImGui::PushTextWrapPos (w - ui::Px (20));
		if (offAxis) {
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::CAUTION));
			ImGui::TextUnformatted (ICON_LC_TRIANGLE_ALERT "  Its engines don't push along its axis: it is not stood up. Turn the root in Build so they point down the tail.");
			ImGui::PopStyleColor ();
		} else ui::TextDim (chosen ? "Your choice, kept with the ship." : sel == 0 ? "From the ship: its stages drop away, and it is no spaceplane."
			: "From the ship: a spaceplane, or no step that lifts it off a stand yet.");
		ImGui::PopTextWrapPos ();
	}
	if (tech::StackLaunch (h.doc.def) && !(flyWhere == 2 || (flyWhere == 0 && h.env == PAD))) { // [r19] (task 6.4 fix 1)
		ImGui::PushTextWrapPos (w - ui::Px (20));
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::CAUTION));
		ImGui::TextUnformatted (ICON_LC_TRIANGLE_ALERT "  A stack launch: only the launch pad has a stand to hold it upright. This start has none.");
		ImGui::PopStyleColor ();
		ImGui::PopTextWrapPos ();
		uianchor::SetItem ("hangar.fly.nostand");
	}
	if (flyWhere == 2 || (flyWhere == 0 && h.env == PAD)) { // [impl13] (the stand: said before the flight, not found out on it)
		std::string first;
		bool ok = PadFirstStepOk (h.doc.def, &first);
		int rel = PadReleaseStep (h.doc.def); // [impl16] (the stand holds it until released: StandHold.h)
		ImGui::Dummy (ImVec2(0, ui::Px (4)));
		ImGui::PushTextWrapPos (w - ui::Px (20)); // (the window sizes itself: wrapped at its width)
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ok && (rel >= 0 || !first.empty ()) ? ui::TEXT_DIM : ui::CAUTION));
		if (rel == 0) ImGui::TextUnformatted (ICON_LC_ROCKET "  On the pad the launch stand holds it until Space runs the first step, \"Release from the stand\". Then open the throttle (Ctrl+Num+): it lifts off once the thrust passes its weight.");
		else if (rel > 0) ImGui::Text (ICON_LC_ROCKET "  On the pad the launch stand holds it until Space runs step %d, \"Release from the stand\". Then open the throttle (Ctrl+Num+): it lifts off once the thrust passes its weight.", rel + 1);
		else if (first.empty ()) ImGui::TextUnformatted (ICON_LC_ROCKET "  On the pad the launch stand holds it until you press Space. Then open the throttle (Ctrl+Num+): it lifts off once the thrust passes its weight. Checks: Fix it adds the step \"Release from the stand\".");
		else if (ok) ImGui::Text (ICON_LC_ROCKET "  On the pad the launch stand holds it until Space runs the first step, \"%s\". Then the throttle (Ctrl+Num+) lifts it off. Checks: Fix it adds a step \"Release from the stand\" before it.", first.c_str ());
		else ImGui::Text (ICON_LC_TRIANGLE_ALERT "  On the pad the launch stand holds it until Space - but Space's first step is \"%s\": it runs on the pad. Checks: Fix it adds a release step first.", first.c_str ());
		ImGui::PopStyleColor ();
		ImGui::PopTextWrapPos ();
	}
	if (flyWhere == 2 || flyWhere == 4 || (flyWhere == 0 && h.env != ORBIT)) { // [impl16] to orbit: east
		ImGui::PushTextWrapPos (w - ui::Px (20));
		ui::TextDim (ICON_LC_COMPASS "  To reach orbit, pitch over towards the east (heading 090) as it climbs; the test-flight card shows its heading and pitch. "
			"On a rocket standing upright, which key tips it east depends on how it is rolled: if pitch tips it the wrong way, use the yaw keys.");
		ImGui::PopTextWrapPos ();
	}
	ui::SectionHeader ("Fuel");
	ui::Slider ("##fuel", &flyFuel, 0, 100, "%.0f %%");
	uianchor::SetItem ("hangar.fly.fuel"); // [accfixA] (tests: the fuel a flight starts with)
	ui::Toggle ("Back to the hangar when the flight ends", &h.backToHangar);
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	float bh = ImGui::GetFrameHeight () * 1.5f;
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	if (ui::PrimaryButton (h.doc.readOnly ? ICON_LC_ROCKET "  Fly" : ICON_LC_ROCKET "  Save and fly", ImVec2(-FLT_MIN, bh))) {
		if (Fly (flyWhere, flyFuel / 100.0)) flyOpen = false;
	}
	ImGui::PopStyleVar ();
	uianchor::SetItem ("hangar.fly.go");
	ImGui::End ();
}

// ---- leaving with unsaved changes ---------------------------------------------------

void HangarDlg::DrawLeave ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	if (ui::ModalDim ("##hleavedim")) h.confirmLeave = false;
	ImGui::SetNextWindowPos (ImVec2(ds.x * 0.5f, ds.y * 0.42f), 0, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2(ui::Px (560), 0));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##hleave", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("Leave the hangar?");
	ui::PopFont ();
	ui::TextDim ("The ship has changes that are not saved.");
	ImGui::Dummy (ImVec2(0, ui::Px (10)));
	float bh = ImGui::GetFrameHeight () * 1.4f, sp = ImGui::GetStyle().ItemSpacing.x;
	float bw = (ImGui::GetContentRegionAvail().x - 2 * sp) / 3.0f;
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) h.confirmLeave = false;
	ImGui::SameLine ();
	if (ui::SecondaryButton ("Leave unsaved", ImVec2(bw, bh))) { h.confirmLeave = false; h.outcome = Hangar::LEAVE; DiscardDrafts (); } // [impl17] (the changes given up: no draft to offer back)
	uianchor::SetItem ("hangar.leave.discard");
	ImGui::SameLine ();
	if (ui::PrimaryButton (ICON_LC_SAVE "  Save and leave", ImVec2(bw, bh))) {
		h.confirmLeave = false;
		if (Save ()) h.outcome = Hangar::LEAVE;
	}
	uianchor::SetItem ("hangar.leave.save");
	ImGui::End ();
}

// ---- [impl17] unsaved changes found (autosaved): restore or discard ---------------

void HangarDlg::DrawDraftOffer ()
{
	Hangar &h = H();
	const ui::Fonts &f = ui::GetFonts ();
	ui::ModalDim ("##hdraftdim"); // (answered only by its buttons)
	ImGui::SetNextWindowPos (ImVec2(ds.x * 0.5f, ds.y * 0.42f), 0, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2(ui::Px (600), 0));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##hdraft", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	// when: the time today, else the day too
	char when[64] = "earlier";
	std::time_t now = std::time (nullptr);
	std::tm tw{}, tn{};
	if (h.draftTime && localtime_r (&h.draftTime, &tw) && localtime_r (&now, &tn))
		strftime (when, sizeof(when), tw.tm_yday == tn.tm_yday && tw.tm_year == tn.tm_year ? "%H:%M" : "%d %b %H:%M", &tw);
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("Unsaved changes found");
	ui::PopFont ();
	ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + ui::Px (552));
	ui::TextDim ("The editor keeps a copy of each change until it is saved. This ship has changes from %s that were never saved: the game may have closed or stopped before Save.", when);
	ImGui::PopTextWrapPos ();
	ImGui::Dummy (ImVec2(0, ui::Px (10)));
	float bh = ImGui::GetFrameHeight () * 1.4f, sp = ImGui::GetStyle().ItemSpacing.x;
	float bw = (ImGui::GetContentRegionAvail().x - sp) * 0.5f;
	if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Discard", ImVec2(bw, bh))) h.draftAnswer = -1;
	uianchor::SetItem ("hangar.draft.discard");
	ImGui::SameLine ();
	std::string r = std::string (ICON_LC_HISTORY "  Restore unsaved changes from ") + when;
	if (ui::PrimaryButton (r.c_str (), ImVec2(bw, bh))) h.draftAnswer = 1;
	uianchor::SetItem ("hangar.draft.restore");
	ImGui::End ();
}

} // namespace creator
