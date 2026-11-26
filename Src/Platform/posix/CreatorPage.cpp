// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "CreatorPage.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <cstring>

namespace fs = std::filesystem;

CreatorPage::CreatorPage (Orbiter *orbiter): orbiter(orbiter)
{
	// (design screenshots: ORBITER_CREATOR_MOCKUP=new opens the new ship's dialog)
	if (const char *m = getenv ("ORBITER_CREATOR_MOCKUP")) newShip = !strcmp (m, "new");
}

void CreatorPage::Scan ()
{
	ships.clear ();
	std::error_code ec;
	for (auto &e : fs::directory_iterator ("Vessels", ec)) {
		if (!e.is_directory ()) continue;
		std::string cls = e.path().filename().string();
		if (!fs::exists (e.path() / "vessel.def")) continue;
		// (test outputs in the build tree are not ships of the user's)
		if (cls.size() > 3 && cls.compare (cls.size() - 3, 3, "_rt") == 0) continue;
		if (cls.rfind ("Vdef", 0) == 0 || cls.rfind ("AudioDef", 0) == 0 || cls.rfind ("Vlogic", 0) == 0) continue; // (mockup: test outputs)
		Ship s;
		s.cls = cls;
		s.title = cls;
		ships.push_back (s);
	}
	std::sort (ships.begin(), ships.end(), [](const Ship &a, const Ship &b) { return a.cls < b.cls; });
	// (placeholder content for the mockup)
	for (auto &s : ships) {
		if (s.cls == "DGDef") s.title = "Delta-glider (data)", s.detail = "11.0 t  ·  21 thrusters", s.warnings = 0;
		else if (s.cls == "ShuttlePBDef") s.title = "Shuttle PB (data)", s.detail = "0.9 t  ·  16 thrusters", s.warnings = 1;
		else if (s.cls == "HSTDef") s.title = "Hubble Space Telescope", s.detail = "10.4 t  ·  logic.lua", s.warnings = 0;
	}
	Ship k; k.cls = "Kestrel"; k.title = "Kestrel"; k.detail = "6.2 t  ·  not flown yet"; k.errors = 1; k.warnings = 2;
	ships.insert (ships.begin(), k);
	scanned = true;
}

CreatorPage::Result CreatorPage::Draw (float x, float y, float w, float h)
{
	if (!scanned) Scan ();
	float gap = ui::Px (20);
	float lw = std::clamp (w * 0.27f, ui::Px (340), ui::Px (520));
	float rw = std::clamp (w * 0.36f, ui::Px (440), ui::Px (760));
	if (lw + rw + gap > w) rw = w - lw - gap;

	ImGui::SetCursorScreenPos (ImVec2(x, y));
	if (ui::BeginPanel ("##cships", ImVec2(lw, h))) DrawList (lw, h);
	ui::EndPanel ();

	ImGui::SetCursorScreenPos (ImVec2(x + w - rw, y));
	if (ui::BeginPanel ("##cpreview", ImVec2(rw, h))) DrawPreview (rw, h);
	ui::EndPanel ();

	if (newShip) DrawNewShip ();
	return NONE;
}

void CreatorPage::DrawList (float w, float h)
{
	const ui::Fonts &f = ui::GetFonts();
	float bh = ImGui::GetFrameHeight () * 1.5f;
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	if (ui::PrimaryButton (ICON_LC_PLUS "  New ship from a mesh", ImVec2(-FLT_MIN, bh))) newShip = true;
	ImGui::PopStyleVar ();
	uianchor::SetItem ("creator.new");
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ui::SearchField ("##cfilter", "Search ships", filter, sizeof(filter));
	ImGui::Dummy (ImVec2(0, ui::Px (4)));

	ImGui::BeginChild ("##clist", ImVec2(0, 0), ImGuiChildFlags_None);
	ui::SectionHeader ("Your ships");
	for (size_t i = 0; i < ships.size(); i++) {
		if (i == 1) {
			ImGui::Dummy (ImVec2(0, ui::Px (8)));
			ui::SectionHeader ("Examples");
		}
		const Ship &s = ships[i];
		char detail[64] = "";
		if (s.errors) snprintf (detail, sizeof(detail), "%d error%s", s.errors, s.errors > 1 ? "s" : "");
		else if (s.warnings) snprintf (detail, sizeof(detail), "%d warning%s", s.warnings, s.warnings > 1 ? "s" : "");
		ImGui::PushID ((int)i);
		if (ui::ListRow ("##ship", i == 0 ? ICON_LC_PENCIL_RULER : ICON_LC_ROCKET, s.title.c_str(), detail, sel == (int)i))
			sel = (int)i;
		ImGui::PopID ();
	}
	ImGui::Dummy (ImVec2(0, ui::Px (10)));
	ui::PushFont (f.body, ui::SIZE_SMALL);
	ui::TextDim ("A ship is a folder: Vessels/<Class>/vessel.def, with its mesh beside it. Ships made here fly with the generic glass cockpit.");
	ui::PopFont ();
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void CreatorPage::DrawPreview (float w, float h)
{
	const ui::Fonts &f = ui::GetFonts();
	if (sel >= (int)ships.size()) return;
	const Ship &s = ships[sel];
	float iw = ImGui::GetContentRegionAvail().x;

	// the ship's picture (rendered in the hangar when it is saved)
	{
		ImVec2 p = ImGui::GetCursorScreenPos ();
		ImVec2 q (p.x + iw, p.y + iw * 9.0f / 16.0f);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddRectFilledMultiColor (p, q, ui::Col32 (ui::RAISED), ui::Col32 (ui::RAISED), ui::Col32 (ui::BACKDROP), ui::Col32 (ui::BACKDROP));
		dl->AddRect (p, q, ui::Col32 (ui::LINE), ui::Px (6));
		ui::PushFont (f.body, ui::SIZE_DISPLAY * 1.6f);
		ImVec2 is = ImGui::CalcTextSize (ICON_LC_ROCKET);
		dl->AddText (ImVec2((p.x + q.x - is.x) * 0.5f, (p.y + q.y - is.y) * 0.5f - ui::Px (10)), ui::Col32 (ui::TEXT_FAINT), ICON_LC_ROCKET);
		ui::PopFont ();
		ui::PushFont (f.body, ui::SIZE_SMALL);
		const char *note = "[placeholder]  the hangar's picture of the ship, taken when it is saved";
		ImVec2 ns = ImGui::CalcTextSize (note);
		dl->AddText (ImVec2((p.x + q.x - ns.x) * 0.5f, q.y - ns.y - ui::Px (14)), ui::Col32 (ui::TEXT_FAINT), note);
		ui::PopFont ();
		ImGui::Dummy (ImVec2(iw, q.y - p.y));
	}

	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted (s.title.c_str());
	ui::PopFont ();
	ui::PushFont (f.mono, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
	ImGui::Text ("Vessels/%s/vessel.def", s.cls.c_str());
	ImGui::PopStyleColor ();
	ui::PopFont ();
	ImGui::Dummy (ImVec2(0, ui::Px (4)));
	if (s.errors) { ui::Badge ("1 error", ui::WARNING); ImGui::SameLine (); }
	if (s.warnings) { ui::Badge (s.warnings == 1 ? "1 warning" : "2 warnings", ui::CAUTION); ImGui::SameLine (); }
	if (!s.errors && !s.warnings) { ui::Badge ("Ready to fly", ui::SUCCESS); ImGui::SameLine (); }
	ui::Badge ("Single mesh", ui::TEXT_DIM);
	ImGui::Dummy (ImVec2(0, ui::Px (6)));

	ui::SectionHeader ("At a glance");
	if (ImGui::BeginTable ("##cglance", 2, ImGuiTableFlags_SizingStretchSame)) {
		auto cell = [&](const char *label, const char *value) {
			ImGui::TableNextColumn ();
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
			ImGui::TextUnformatted (label);
			ImGui::PopStyleColor ();
			ui::PopFont ();
			ui::PushFont (f.mono, ui::SIZE_BODY);
			ImGui::TextUnformatted (value);
			ui::PopFont ();
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
		};
		cell ("Mass, full", "6.2 t");             cell ("Fuel", "2.4 t in 2 tanks");
		cell ("Delta-v (vacuum)", "3.1 km/s");    cell ("Thrust / weight (Earth)", "1.38");
		cell ("Engines", "2 main, 2 hover, 12 RCS"); cell ("Docks, attachments", "1, 0");
		ImGui::EndTable ();
	}
	ui::SectionHeader ("Description");
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT, 0.86f));
	ImGui::TextWrapped ("[placeholder] The ship's meta description, as written in the hangar's Ship panel.");
	ImGui::PopStyleColor ();

	// actions at the bottom
	float bh = ImGui::GetFrameHeight () * 1.5f, sp = ImGui::GetStyle().ItemSpacing.x;
	float by = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - ImGui::GetStyle().WindowPadding.y - bh;
	ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, by));
	float bw = (ImGui::GetContentRegionAvail().x - 3 * sp) / 4.0f;
	ui::SecondaryButton (ICON_LC_COPY "  Duplicate", ImVec2(bw * 0.85f, bh));
	ImGui::SameLine ();
	ui::SecondaryButton (ICON_LC_FOLDER "  Files", ImVec2(bw * 0.7f, bh));
	ImGui::SameLine ();
	ui::SecondaryButton (ICON_LC_PLAY "  Fly", ImVec2(bw * 0.85f, bh));
	ImGui::SameLine ();
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	ui::PrimaryButton (ICON_LC_WAREHOUSE "  Open in hangar", ImVec2(-FLT_MIN, bh));
	ImGui::PopStyleVar ();
	uianchor::SetItem ("creator.open");
}

void CreatorPage::DrawNewShip ()
{
	const ui::Fonts &f = ui::GetFonts();
	if (ui::ModalDim ("##cnewdim")) newShip = false;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImVec2 size (ui::Px (760), ui::Px (720));
	ImGui::SetNextWindowPos (ImVec2(vp->Pos.x + (vp->Size.x - size.x) * 0.5f, vp->Pos.y + (vp->Size.y - size.y) * 0.5f));
	ImGui::SetNextWindowSize (size);
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##cnew", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();

	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("New ship");
	ui::PopFont ();
	ui::TextDim ("Bring one mesh, then mark it up in the hangar: engines, tanks, gear, docks.");

	ui::SectionHeader ("1   Mesh");
	ui::SearchField ("##cmeshf", "Search meshes", meshFilter, sizeof(meshFilter));
	static const char *meshes[][2] = {
		{ "Kestrel/kestrel", "Meshes/Kestrel/kestrel.msh  ·  14.2 x 3.8 x 18.0 m" },
		{ "ShuttleA", "Meshes/ShuttleA.msh  ·  24.0 x 8.1 x 19.6 m" },
		{ "ShuttlePB", "Meshes/ShuttlePB.msh  ·  7.1 x 2.5 x 8.7 m" },
		{ "DG/deltaglider", "Meshes/DG/deltaglider.msh  ·  17.8 x 5.2 x 18.0 m" },
		{ "Dragonfly/Dragonfly", "Meshes/Dragonfly/Dragonfly.msh  ·  9.4 x 7.0 x 15.2 m" },
	};
	ImGui::BeginChild ("##cmeshes", ImVec2(0, ui::Px (190)), ImGuiChildFlags_None);
	for (int i = 0; i < 5; i++) {
		ImGui::PushID (i);
		if (ui::ListRow ("##m", ICON_LC_BOX, meshes[i][0], meshes[i][1], meshSel == i)) meshSel = i;
		ImGui::PopID ();
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::SetNextItemWidth (-FLT_MIN);
	ImGui::InputTextWithHint ("##cmeshpath", ICON_LC_FOLDER "  Or a file: /path/to/ship.msh", meshPath, sizeof(meshPath));

	ui::SectionHeader ("2   Name");
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	ImGui::BeginGroup ();
	ui::TextDim ("Class (the folder's name)");
	ImGui::SetNextItemWidth (half);
	ImGui::InputText ("##ccls", className, sizeof(className));
	ImGui::EndGroup ();
	{ // (level with the first group: SameLine would align with its last line)
		float y = ImGui::GetItemRectMin().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, y));
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f;
	}
	ImGui::BeginGroup ();
	ui::TextDim ("Title");
	ImGui::SetNextItemWidth (half);
	ImGui::InputText ("##ctitle", title, sizeof(title));
	ImGui::EndGroup ();
	ui::PushFont (f.mono, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
	ImGui::Text ("Vessels/%s/vessel.def", className);
	ImGui::PopStyleColor ();
	ui::PopFont ();

	ui::SectionHeader ("3   Start");
	static const char *envs[] = { ICON_LC_WAREHOUSE "  Hangar on the ground", ICON_LC_ORBIT "  Hangar in orbit" };
	ui::Segmented ("##cenv", envs, 2, &hangarEnv);
	ImGui::Dummy (ImVec2(0, ui::Px (2)));
	ui::Toggle ("Copy the mesh into the ship's folder", &copyMesh);

	float bh = ImGui::GetFrameHeight () * 1.5f, sp = ImGui::GetStyle().ItemSpacing.x;
	float by = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - ImGui::GetStyle().WindowPadding.y - bh;
	ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, by));
	float bw = ui::Px (140);
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax().x - 2 * bw - ui::Px (110) - sp);
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) newShip = false;
	ImGui::SameLine ();
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	ui::PrimaryButton (ICON_LC_WAREHOUSE "  Create and open", ImVec2(-FLT_MIN, bh));
	ImGui::PopStyleVar ();
	ImGui::End ();
}
