// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "CreatorPage.h"
#include "Creator/Hangar.h"
#include "Creator/Tech.h" // [r19]
#include "Creator/GuideModel.h" // [r19] (a spaceplane: guide::SetSpaceplane)
#include "Orbiter.h"
#include "GraphicsAPI.h"
#include "GenericVessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {
	// the stock ships defined by data: examples, read-only (Duplicate to edit)
	const char *EXAMPLES[] = { "DGDef", "ShuttlePBDef", "HSTDef" };
	bool IsExample (const std::string &cls)
	{
		for (const char *e : EXAMPLES) if (cls == e) return true;
		return false;
	}

	std::string Lower (std::string s) { for (char &c : s) c = (char)tolower ((unsigned char)c); return s; }

	// a label over a control (dimmed, small)
	void FieldLabel (const char *text)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}

	// the second of two groups side by side, level with the first
	void NextColumn ()
	{
		float y = ImGui::GetItemRectMin().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, y));
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f;
	}

	std::string Fmt (const char *fmt, double v) { char b[64]; snprintf (b, sizeof(b), fmt, v); return b; }
	std::string Mass (double kg) { return kg >= 1000 ? Fmt ("%.1f t", kg / 1000) : Fmt ("%.0f kg", kg); }

	const char *FLY_PLACES[6] = { "The hangar's spot (Cape Canaveral)", "Runway, Cape Canaveral SLF 33", "Launch pad, Cape Canaveral",
		"Orbit, 300 km", "Moon, Brighton Beach", "Water, off the Cape" };
}

CreatorPage::CreatorPage (Orbiter *orbiter): orbiter(orbiter)
{
	// (screenshots: ORBITER_CREATOR_PAGE=new opens the new ship's dialog)
	if (const char *m = getenv ("ORBITER_CREATOR_PAGE")) newShip = !strcmp (m, "new");
}

CreatorPage::~CreatorPage ()
{
	ReleaseResources ();
}

void CreatorPage::ReleaseResources ()
{
	if (image) {
		if (auto *gc = orbiter->GetGraphicsClient ()) gc->clbkReleaseSurface (image);
		image = NULL;
	}
	imageFor.clear ();
}

void CreatorPage::Scan ()
{
	std::string keep = sel < (int)ships.size() ? ships[sel].cls : creator::LastClass ();
	if (!creator::LastClass ().empty() && scanned == false) keep = creator::LastClass ();
	ships.clear ();
	std::error_code ec;
	// (Vessels/, and the creator's folder if it is another: tests)
	std::vector<std::string> roots = { "Vessels" };
	if (creator::ShipsDir () != "Vessels") roots.push_back (creator::ShipsDir ());
	for (const std::string &root : roots)
	for (auto &e : fs::directory_iterator (root, ec)) {
		if (!e.is_directory ()) continue;
		std::string cls = e.path().filename().string();
		std::string path = root + "/" + cls + "/vessel.def";
		if (!fs::exists (path, ec)) continue;
		if (std::any_of (ships.begin(), ships.end(), [&](const Ship &x) { return x.cls == cls; })) continue;
		Ship s;
		s.cls = cls;
		s.dir = root + "/" + cls;
		s.example = IsExample (cls);
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		if (vdef::ParseFile (path, d, f)) {
			if (!d.meta.focusable) continue; // [stages] (not a ship to fly: the launch stand)
			s.title = d.meta.title;
			s.description = d.meta.description;
			if (!d.meta.thumbnail.empty()) s.thumbnail = s.dir + "/" + d.meta.thumbnail;
			for (const creator::Check &c : creator::RunChecks (d))
				if (c.level == creator::Check::ERROR) s.errors++;
				else if (c.level == creator::Check::WARNING) s.warnings++;
			creator::Figures fg = creator::ComputeFigures (d);
			s.full = fg.full, s.fuel = fg.fuel, s.dv = fg.dv, s.twr = fg.twrMain;
			s.ntanks = (int)d.tanks.size(), s.nthrusters = (int)d.thrusters.size();
			s.nmain = (int)d.groups.main.size(), s.nhover = (int)d.groups.hover.size();
			std::set<std::string> rcs;
			for (auto &g : d.groups.rcs) rcs.insert (g.second.begin(), g.second.end());
			s.nrcs = (int)rcs.size();
			s.ndocks = (int)d.docks.size(), s.nattach = (int)d.attachments.size();
		} else s.errors = 1;
		{ // [impl17] a draft newer than the file (Document::FindDraft: the hangar offers it back)
			std::string dp = s.dir + "/draft.def";
			s.draft = !s.example && fs::exists (dp, ec) && fs::last_write_time (dp, ec) >= fs::last_write_time (path, ec);
		}
		if (s.title.empty()) s.title = cls;
		ships.push_back (s);
	}
	// yours first, then the examples; by title
	std::sort (ships.begin(), ships.end(), [](const Ship &a, const Ship &b) {
		if (a.example != b.example) return !a.example;
		return Lower (a.title) < Lower (b.title);
	});
	sel = 0;
	for (size_t i = 0; i < ships.size(); i++) if (ships[i].cls == keep) sel = (int)i;
	scanned = true;
	ReleaseResources ();
}

CreatorPage::Result CreatorPage::Draw (float x, float y, float w, float h)
{
	Result res = NONE;
	if (!scanned) Scan ();
	float gap = ui::Px (20);
	float lw = std::clamp (w * 0.27f, ui::Px (340), ui::Px (520));
	float rw = std::clamp (w * 0.36f, ui::Px (440), ui::Px (760));
	if (lw + rw + gap > w) rw = w - lw - gap;

	ImGui::SetCursorScreenPos (ImVec2(x, y));
	if (ui::BeginPanel ("##cships", ImVec2(lw, h))) DrawList (res);
	ui::EndPanel ();

	ImGui::SetCursorScreenPos (ImVec2(x + w - rw, y));
	if (ui::BeginPanel ("##cpreview", ImVec2(rw, h))) DrawPreview (res);
	ui::EndPanel ();

	if (newShip) DrawNewShip (res);
	if (dupOpen) DrawDuplicate ();
	return res;
}

void CreatorPage::DrawList (Result &res)
{
	const ui::Fonts &f = ui::GetFonts();
	float bh = ImGui::GetFrameHeight () * 1.5f;
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	// [impl16] two ways in, each its own button (the dialog can still switch): from parts, from a mesh
	float hw = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) * 0.5f;
	if (ui::PrimaryButton (ICON_LC_BLOCKS "  New ship from parts", ImVec2(hw, bh))) {
		newShip = true, newFrom = 0;
		newKind = 1, newTech = 0, techAuto = true; // [r19] (a rocket on Real tech, until picked)
		newError.clear ();
		titleAuto = true;
	}
	uianchor::SetItem ("creator.new");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_BOX "  New ship from a mesh", ImVec2(hw, bh))) {
		newShip = true, newFrom = 1;
		newError.clear ();
		titleAuto = true;
	}
	uianchor::SetItem ("creator.new.mesh");
	ImGui::PopStyleVar ();
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ui::SearchField ("##cfilter", "Search ships", filter, sizeof(filter));
	ImGui::Dummy (ImVec2(0, ui::Px (4)));
	std::string flt = Lower (filter);

	ImGui::BeginChild ("##clist", ImVec2(0, 0), ImGuiChildFlags_None);
	bool header = false, exHeader = false;
	for (size_t i = 0; i < ships.size(); i++) {
		const Ship &s = ships[i];
		if (!flt.empty() && Lower (s.title).find (flt) == std::string::npos && Lower (s.cls).find (flt) == std::string::npos) continue;
		if (!s.example && !header) { ui::SectionHeader ("Your ships"); header = true; }
		if (s.example && !exHeader) {
			if (header) ImGui::Dummy (ImVec2(0, ui::Px (8)));
			ui::SectionHeader ("Examples (duplicate to edit)");
			exHeader = true;
		}
		char detail[64] = "";
		if (s.draft) snprintf (detail, sizeof(detail), "unsaved changes"); // [impl17]
		else if (s.errors) snprintf (detail, sizeof(detail), "%d error%s", s.errors, s.errors > 1 ? "s" : "");
		else if (s.warnings) snprintf (detail, sizeof(detail), "%d warning%s", s.warnings, s.warnings > 1 ? "s" : "");
		ImGui::PushID ((int)i);
		bool act = false;
		if (ui::ListRow ("##ship", s.example ? ICON_LC_ROCKET : ICON_LC_PENCIL_RULER, s.title.c_str(), detail, sel == (int)i, &act,
			s.errors ? ui::WARNING : s.warnings ? ui::CAUTION : ui::TEXT_DIM))
			sel = (int)i, status.clear ();
		uianchor::SetItem (("creator.ship." + s.cls).c_str());
		ImGui::PopID ();
		if (act) {
			creator::RequestHangar (s.cls); // [impl13] (where it stood the last time)
			res = HANGAR;
		}
	}
	if (!header) {
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		ui::TextDim ("No ships of your own yet: make one from parts or from a mesh, or duplicate an example.");
	}
	ImGui::Dummy (ImVec2(0, ui::Px (10)));
	ui::PushFont (f.body, ui::SIZE_SMALL);
	ui::TextDim ("A ship is a folder: Vessels/<Class>/vessel.def, with its mesh beside it. Ships made here fly with the generic glass cockpit.");
	ui::PopFont ();
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void CreatorPage::DrawImage (float w, const Ship &s)
{
	if (imageFor != s.thumbnail) {
		ReleaseResources ();
		imageFor = s.thumbnail;
		auto *gc = orbiter->GetGraphicsClient ();
		std::error_code ec;
		if (gc && !s.thumbnail.empty() && fs::exists (s.thumbnail, ec)) {
			image = gc->clbkLoadSurface (s.thumbnail.c_str(), OAPISURFACE_TEXTURE, true);
			imageW = imageH = 0;
			if (image) gc->clbkGetSurfaceSize (image, &imageW, &imageH);
		}
	}
	float h = w * 9.0f / 16.0f;
	ImVec2 p0 = ImGui::GetCursorScreenPos (), p1 (p0.x + w, p0.y + h);
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	auto *gc = orbiter->GetGraphicsClient ();
	ImTextureID id = (image && imageW && imageH && gc) ? (ImTextureID)gc->clbkImGuiSurfaceTexture (image) : ImTextureID();
	if (id) {
		float ia = (float)imageW / imageH, fa = w / h;
		ImVec2 uv0 (0, 0), uv1 (1, 1);
		if (ia > fa) { float c = (1.0f - fa / ia) * 0.5f; uv0.x = c, uv1.x = 1.0f - c; }
		else         { float c = (1.0f - ia / fa) * 0.5f; uv0.y = c, uv1.y = 1.0f - c; }
		dl->AddImageRounded (ImTextureRef(id), p0, p1, uv0, uv1, IM_COL32_WHITE, ui::Px (8));
	} else {
		dl->AddRectFilledMultiColor (p0, p1, ui::Col32 (ui::RAISED), ui::Col32 (ui::RAISED), ui::Col32 (ui::BACKDROP), ui::Col32 (ui::BACKDROP));
		ui::PushFont (ui::GetFonts().body, ui::SIZE_DISPLAY * 1.6f);
		ImVec2 is = ImGui::CalcTextSize (ICON_LC_ROCKET);
		dl->AddText (ImVec2((p0.x + p1.x - is.x) * 0.5f, (p0.y + p1.y - is.y) * 0.5f - ui::Px (10)), ui::Col32 (ui::TEXT_FAINT), ICON_LC_ROCKET);
		ui::PopFont ();
		ui::PushFont (ui::GetFonts().body, ui::SIZE_SMALL);
		const char *note = "No picture yet: the hangar takes one when the ship is saved";
		ImVec2 ns = ImGui::CalcTextSize (note);
		dl->AddText (ImVec2((p0.x + p1.x - ns.x) * 0.5f, p1.y - ns.y - ui::Px (14)), ui::Col32 (ui::TEXT_FAINT), note);
		ui::PopFont ();
	}
	dl->AddRect (p0, p1, ui::Col32 (ui::LINE), ui::Px (8));
	ImGui::Dummy (ImVec2(w, h));
}

void CreatorPage::DrawPreview (Result &res)
{
	const ui::Fonts &f = ui::GetFonts();
	if (sel >= (int)ships.size()) {
		ui::TextDim ("Make a ship: New ship from parts (or from a mesh), on the left.");
		return;
	}
	const Ship &s = ships[sel];
	float bh = ImGui::GetFrameHeight () * 1.5f, sp = ImGui::GetStyle().ItemSpacing.x;
	float footer = bh * 2 + ui::Px (16) + ImGui::GetTextLineHeightWithSpacing ();
	ImGui::BeginChild ("##cprevbody", ImVec2(0, -footer), ImGuiChildFlags_None);
	DrawImage (ImGui::GetContentRegionAvail().x, s);
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted (s.title.c_str());
	ui::PopFont ();
	ui::PushFont (f.mono, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
	ImGui::Text ("%s/vessel.def", s.dir.c_str());
	ImGui::PopStyleColor ();
	ui::PopFont ();
	ImGui::Dummy (ImVec2(0, ui::Px (4)));
	char b[64];
	if (s.errors) { snprintf (b, sizeof(b), "%d error%s", s.errors, s.errors > 1 ? "s" : ""); ui::Badge (b, ui::WARNING); ImGui::SameLine (); }
	if (s.warnings) { snprintf (b, sizeof(b), "%d warning%s", s.warnings, s.warnings > 1 ? "s" : ""); ui::Badge (b, ui::CAUTION); ImGui::SameLine (); }
	if (!s.errors && !s.warnings) { ui::Badge ("Ready to fly", ui::SUCCESS); ImGui::SameLine (); }
	ui::Badge (s.example ? "Example, read-only" : "Your ship", ui::TEXT_DIM);
	if (s.draft) ui::Badge (ICON_LC_HISTORY "  Unsaved changes: the hangar offers them back", ui::ACCENT); // [impl17]
	ImGui::Dummy (ImVec2(0, ui::Px (6)));

	ui::SectionHeader ("At a glance");
	if (ImGui::BeginTable ("##cglance", 2, ImGuiTableFlags_SizingStretchSame)) {
		auto cell = [&](const char *label, const std::string &value) {
			ImGui::TableNextColumn ();
			FieldLabel (label);
			ui::PushFont (f.mono, ui::SIZE_BODY);
			ImGui::TextUnformatted (value.c_str());
			ui::PopFont ();
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
		};
		cell ("Mass, full", Mass (s.full));
		cell ("Fuel", Mass (s.fuel) + " in " + std::to_string (s.ntanks) + (s.ntanks == 1 ? " tank" : " tanks"));
		cell ("Delta-v (vacuum)", s.dv > 0 ? Fmt ("%.2f km/s", s.dv / 1000) : "-");
		cell ("Thrust / weight (Earth)", s.twr > 0 ? Fmt ("%.2f", s.twr) : "-");
		cell ("Engines", std::to_string (s.nmain) + " main, " + std::to_string (s.nhover) + " hover, " + std::to_string (s.nrcs) + " RCS");
		cell ("Docks, attachments", std::to_string (s.ndocks) + ", " + std::to_string (s.nattach));
		ImGui::EndTable ();
	}
	if (!s.description.empty()) {
		ui::SectionHeader ("Description");
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT, 0.86f));
		ImGui::TextWrapped ("%s", s.description.c_str());
		ImGui::PopStyleColor ();
	}
	ui::ScrollFade ();
	ImGui::EndChild ();

	// the status line, the flight's start, the actions
	if (!status.empty()) {
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (statusError ? ui::WARNING : ui::TEXT_DIM));
		ImGui::TextUnformatted (status.c_str());
		ImGui::PopStyleColor ();
	} else ImGui::Dummy (ImVec2(0, ImGui::GetTextLineHeight ()));
	float bw = (ImGui::GetContentRegionAvail().x - sp) * 0.5f;
	ImGui::SetNextItemWidth (bw);
	ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (12), (bh - ImGui::GetFontSize ()) * 0.5f));
	if (ui::BeginCombo ("##cflywhere", FLY_PLACES[flyWhere])) {
		for (int i = 0; i < 6; i++) if (ui::ComboItem (FLY_PLACES[i], flyWhere == i)) flyWhere = i;
		ui::EndCombo ();
	}
	ImGui::PopStyleVar ();
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_PLAY "  Fly", ImVec2(-FLT_MIN, bh))) {
		vdef::VesselDef d;
		std::vector<vdef::Finding> fd;
		std::string rel, err;
		if (!vdef::ParseFile (s.dir + "/vessel.def", d, fd)) status = "Cannot read the ship's definition", statusError = true;
		else if (!creator::WriteFlight (s.cls, d, creator::GROUND, flyWhere, 1.0, rel, err)) status = err, statusError = true;
		else { flight = rel; res = FLY; }
	}
	uianchor::SetItem ("creator.fly");
	float b3 = (ImGui::GetContentRegionAvail().x - 2 * sp) / 3.0f;
	if (ui::SecondaryButton (ICON_LC_COPY "  Duplicate", ImVec2(b3 * 0.8f, bh))) {
		dupOpen = true;
		dupError.clear ();
		snprintf (dupName, sizeof(dupName), "%s%s", s.cls.c_str(), s.example ? "Mine" : "2");
	}
	uianchor::SetItem ("creator.duplicate");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_FOLDER "  Files", ImVec2(b3 * 0.6f, bh))) {
		std::error_code ec;
		std::string cmd = "xdg-open \"" + fs::absolute (s.dir, ec).string () + "\" >/dev/null 2>&1 &";
		if (std::system (cmd.c_str ()) != 0) status = s.dir + "/", statusError = false;
	}
	ImGui::SameLine ();
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	if (ui::PrimaryButton (s.example ? ICON_LC_WAREHOUSE "  Look in the hangar" : ICON_LC_WAREHOUSE "  Open in hangar", ImVec2(-FLT_MIN, bh))) {
		creator::RequestHangar (s.cls); // [impl13] (where it stood the last time)
		res = HANGAR;
	}
	ImGui::PopStyleVar ();
	uianchor::SetItem ("creator.open");
}

// ---- duplicating -------------------------------------------------------------

bool CreatorPage::Duplicate (const std::string &from, const std::string &to, std::string &err)
{
	if (!creator::ValidClassName (to)) { err = "A class name is letters, digits, _ and -"; return false; }
	std::error_code ec;
	if (fs::exists (creator::ShipsDir () + "/" + to, ec) || !generic_vessel::DefPath (to.c_str()).empty()) { err = creator::ShipsDir () + "/" + to + " exists already"; return false; }
	fs::copy (from, creator::ShipsDir () + "/" + to, fs::copy_options::recursive, ec);
	if (ec) { err = "Cannot copy the folder: " + ec.message (); return false; }
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	std::string path = creator::ShipsDir () + "/" + to + "/vessel.def";
	if (!vdef::ParseFile (path, d, f)) { err = "Cannot read the copy's definition"; return false; }
	d.className = to;
	d.meta.title = (d.meta.title.empty () ? fs::path (from).filename ().string () : d.meta.title) + " (copy)";
	if (!vdef::WriteFile (path, d)) { err = "Cannot write " + path; return false; }
	return true;
}

void CreatorPage::DrawDuplicate ()
{
	const ui::Fonts &f = ui::GetFonts();
	if (ui::ModalDim ("##cdupdim")) dupOpen = false;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImVec2 size (ui::Px (520), 0);
	ImGui::SetNextWindowPos (ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.4f), 0, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (size);
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##cdup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	const Ship &s = ships[sel];
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::Text ("Duplicate %s", s.title.c_str());
	ui::PopFont ();
	ui::TextDim ("A copy of its folder, as a ship of your own.");
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	FieldLabel ("Class of the copy (its folder's name)");
	ImGui::SetNextItemWidth (-FLT_MIN);
	ImGui::InputText ("##cdupname", dupName, sizeof(dupName));
	uianchor::SetItem ("creator.duplicate.name");
	if (!dupError.empty ()) {
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
		ImGui::TextWrapped ("%s", dupError.c_str());
		ImGui::PopStyleColor ();
	}
	ImGui::Dummy (ImVec2(0, ui::Px (8)));
	float bh = ImGui::GetFrameHeight () * 1.4f, bw = ui::Px (140);
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax().x - 2 * bw - ImGui::GetStyle().ItemSpacing.x);
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) dupOpen = false;
	ImGui::SameLine ();
	if (ui::PrimaryButton (ICON_LC_COPY "  Duplicate", ImVec2(bw, bh))) {
		if (Duplicate (s.dir, dupName, dupError)) {
			std::string to = dupName;
			dupOpen = false;
			scanned = false;
			Scan ();
			for (size_t i = 0; i < ships.size(); i++) if (ships[i].cls == to) sel = (int)i;
			status = "Duplicated: Vessels/" + to, statusError = false;
		}
	}
	uianchor::SetItem ("creator.duplicate.ok");
	ImGui::End ();
}

// ---- a new ship from a mesh ------------------------------------------------------

void CreatorPage::ScanMeshes ()
{
	meshes.clear ();
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator ("Meshes", ec); it != fs::recursive_directory_iterator (); it.increment (ec)) {
		if (ec) break;
		if (!it->is_regular_file () || Lower (it->path().extension().string()) != ".msh") continue;
		std::string rel = fs::relative (it->path(), "Meshes", ec).generic_string ();
		meshes.push_back (rel.substr (0, rel.size() - 4));
	}
	std::sort (meshes.begin(), meshes.end(), [](const std::string &a, const std::string &b) { return Lower (a) < Lower (b); });
	meshesScanned = true;
}

void CreatorPage::SelectMesh (const std::string &name)
{
	meshSel = name;
	if (infoFor == name) return;
	infoFor = name;
	creator::MeshInfo mi;
	infoOk = creator::MeshBox (name, mi);
	if (infoOk) {
		for (int i = 0; i < 3; i++) infoLo[i] = mi.lo[i], infoHi[i] = mi.hi[i];
		infoVolume = mi.volume, infoTriangles = mi.triangles;
		mass = (float)creator::EstimateMass (mi);
	}
	// a class name from the mesh's (its letters and digits)
	std::string stem = name.substr (name.find_last_of ('/') + 1), cls;
	for (char c : stem) if (isalnum ((unsigned char)c) || c == '_' || c == '-') cls += c;
	if (cls.empty()) cls = "MyShip";
	cls[0] = (char)toupper ((unsigned char)cls[0]);
	std::string base = cls;
	std::error_code ec;
	for (int i = 2; fs::exists (creator::ShipsDir () + "/" + cls, ec); i++) cls = base + std::to_string (i);
	snprintf (className, sizeof(className), "%s", cls.c_str());
	if (titleAuto) snprintf (title, sizeof(title), "%s", cls.c_str());
}

bool CreatorPage::CreateShip (std::string &err)
{
	std::string cls = className;
	if (newFrom == 0) { // [build] from parts: a definition with no part yet (the Build workbench fills it)
		if (!creator::ValidClassName (cls)) { err = "A class name is letters, digits, _ and -"; return false; }
		std::error_code ec;
		if (fs::exists (creator::ShipsDir () + "/" + cls, ec) || !generic_vessel::DefPath (cls.c_str()).empty()) { err = creator::ShipsDir () + "/" + cls + " exists already"; return false; }
		std::string dir = creator::ShipsDir () + "/" + cls;
		fs::create_directories (dir, ec);
		if (ec) { err = "Cannot make " + dir; return false; }
		vdef::VesselDef d;
		d.className = cls;
		d.meta.title = title[0] ? title : cls;
		creator::tech::Set (d, newTech == 1 ? creator::tech::FUTURE : creator::tech::REAL); // [r19] (design 19, 9: chosen at New ship)
		if (newKind == 0) creator::guide::SetSpaceplane (d); // [r19] (design 19, 7.6: the spaceplane's guide, Airframe bin, runway start)
		if (!vdef::WriteFile (dir + "/vessel.def", d)) { err = "Cannot write " + dir + "/vessel.def"; return false; }
		return true;
	}
	if (meshSel.empty()) { err = "Choose a mesh"; return false; }
	if (!infoOk) { err = "The mesh cannot be read"; return false; }
	if (!creator::ValidClassName (cls)) { err = "A class name is letters, digits, _ and -"; return false; }
	std::error_code ec;
	if (fs::exists (creator::ShipsDir () + "/" + cls, ec) || !generic_vessel::DefPath (cls.c_str()).empty()) { err = creator::ShipsDir () + "/" + cls + " exists already"; return false; }
	std::string dir = creator::ShipsDir () + "/" + cls;
	fs::create_directories (dir, ec);
	if (ec) { err = "Cannot make " + dir; return false; }
	std::string stem = meshSel.substr (meshSel.find_last_of ('/') + 1);
	std::string partMesh = meshSel; // (in Meshes/, unless copied)
	if (copyMesh) {
		// the mesh, and its textures beside it (the copy names them there: Textures/../<dir>/<file>)
		std::ifstream in (orbiter->MeshPath (meshSel.c_str()));
		std::ofstream out (dir + "/" + stem + ".msh");
		if (!in || !out) { err = "Cannot copy the mesh"; return false; }
		std::string line;
		int ntex = -1;
		while (std::getline (in, line)) {
			if (ntex < 0 && line.compare (0, 8, "TEXTURES") == 0) { ntex = atoi (line.c_str() + 8); out << line << "\n"; continue; }
			if (ntex > 0) {
				ntex--;
				std::istringstream ls (line);
				std::string tex, flag;
				ls >> tex >> flag;
				if (!tex.empty() && tex != "0") {
					std::string src = tex;
					std::replace (src.begin(), src.end(), '\\', '/');
					std::string file = src.substr (src.find_last_of ('/') + 1);
					fs::path from = fs::path ("Textures") / src;
					if (fs::exists (from, ec)) {
						fs::copy_file (from, fs::path (dir) / file, fs::copy_options::overwrite_existing, ec);
						// (its companion maps: <name>_norm.dds, _spec, ...)
						std::string base = fs::path (file).stem ().string ();
						for (auto &e : fs::directory_iterator (from.parent_path (), ec)) {
							std::string n = e.path().filename().string();
							if (n.size() > base.size() + 1 && n.compare (0, base.size() + 1, base + "_") == 0)
								fs::copy_file (e.path(), fs::path (dir) / n, fs::copy_options::overwrite_existing, ec);
						}
						tex = "../" + dir + "/" + file;
					}
					out << tex << (flag.empty() ? "" : " " + flag) << "\n";
					continue;
				}
			}
			out << line << "\n";
		}
		if (!out.good()) { err = "Cannot copy the mesh"; return false; }
		partMesh = stem;
	}
	creator::MeshInfo mi;
	for (int i = 0; i < 3; i++) mi.lo[i] = infoLo[i], mi.hi[i] = infoHi[i];
	mi.volume = infoVolume, mi.triangles = infoTriangles;
	vdef::VesselDef d = creator::Starter (cls, title[0] ? title : cls.c_str(), partMesh, mi, std::max (1.0f, mass));
	if (!vdef::WriteFile (dir + "/vessel.def", d)) { err = "Cannot write " + dir + "/vessel.def"; return false; }
	return true;
}

void CreatorPage::DrawNewShip (Result &res)
{
	const ui::Fonts &f = ui::GetFonts();
	if (!meshesScanned) ScanMeshes ();
	if (ui::ModalDim ("##cnewdim")) newShip = false;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImVec2 size (ui::Px (780), ui::Px (800));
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
	{ // [build] from parts, or from a mesh
		static const char *froms[] = { ICON_LC_BLOCKS "  From parts", ICON_LC_BOX "  From a mesh" };
		ui::Segmented ("##cfrom", froms, 2, &newFrom);
		ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		uianchor::Set ("creator.new.from.parts", a.x + (b.x - a.x) * 0.25f, (a.y + b.y) * 0.5f);
		uianchor::Set ("creator.new.from.mesh", a.x + (b.x - a.x) * 0.75f, (a.y + b.y) * 0.5f);
		if (newFrom == 0 && !className[0]) snprintf (className, sizeof(className), "%s", newKind == 0 ? "MySpaceplane" : "MyRocket");
	}
	ui::TextDim (newFrom == 0 ? "Snap parts from the kit together in the hangar's Build workbench: they wire themselves up."
		: "Bring one mesh, then mark it up in the hangar: engines, tanks, gear, docks.");

	if (newFrom == 0) { // [r19] design 19, 7.6 and 9: a spaceplane or a rocket, and the tech level (tests: creator.new.spaceplane / rocket,
		// creator.new.tech.real / future)
		ui::SectionHeader ("1   Ship");
		float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		ImGui::BeginGroup ();
		FieldLabel ("What it is");
		static const char *kinds[] = { ICON_LC_PLANE_TAKEOFF "  Spaceplane", ICON_LC_ROCKET "  Rocket" };
		int was = newKind;
		ImGui::BeginChild ("##ckindc", ImVec2(half, ImGui::GetFrameHeight ()), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		ui::Segmented ("##ckind", kinds, 2, &newKind);
		ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		ImGui::EndChild ();
		uianchor::Set ("creator.new.spaceplane", a.x + (b.x - a.x) * 0.25f, (a.y + b.y) * 0.5f);
		uianchor::Set ("creator.new.rocket", a.x + (b.x - a.x) * 0.75f, (a.y + b.y) * 0.5f);
		ImGui::EndGroup ();
		if (newKind != was) {
			if (techAuto) newTech = newKind == 0 ? 1 : 0; // (a spaceplane on Future: the DG reaches orbit; a rocket on Real)
			// (the default name follows the kind until it is typed)
			const char *from = was == 0 ? "MySpaceplane" : "MyRocket", *to = newKind == 0 ? "MySpaceplane" : "MyRocket";
			if (!strcmp (className, from)) {
				snprintf (className, sizeof(className), "%s", to);
				if (titleAuto) snprintf (title, sizeof(title), "%s", className);
			}
		}
		NextColumn ();
		ImGui::BeginGroup ();
		FieldLabel ("Tech level");
		static const char *techs[] = { "Real", "Future" };
		int t0 = newTech;
		ImGui::BeginChild ("##ctechc", ImVec2(half, ImGui::GetFrameHeight ()), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		ui::Segmented ("##ctech", techs, 2, &newTech);
		a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		ImGui::EndChild ();
		uianchor::Set ("creator.new.tech.real", a.x + (b.x - a.x) * 0.25f, (a.y + b.y) * 0.5f);
		uianchor::Set ("creator.new.tech.future", a.x + (b.x - a.x) * 0.75f, (a.y + b.y) * 0.5f);
		if (newTech != t0) techAuto = false;
		ImGui::EndGroup ();
		ImGui::PushTextWrapPos (0);
		ui::TextDim (newKind == 0 ? "A spaceplane opens in Build on the Airframe parts (fuselage, wings, tail) and flies from the runway."
			: "A rocket opens in Build on the crew's parts, then tanks and engines.");
		ui::TextDim (newTech == 1 ? "Future: the Delta-glider's numbers - fusion engines, light structure. A spaceplane reaches orbit on its own."
			: "Real: the Space Shuttle's numbers - today's engines and structure. A spaceplane alone cannot reach orbit.");
		ImGui::PopTextWrapPos ();
	}

	if (newFrom == 1) { // [build] (the mesh: only for a ship from a mesh)
	ui::SectionHeader ("1   Mesh");
	ui::SearchField ("##cmeshf", "Search meshes", meshFilter, sizeof(meshFilter));
	uianchor::SetItem ("creator.new.search");
	std::string flt = Lower (meshFilter);
	ImGui::BeginChild ("##cmeshes", ImVec2(0, ui::Px (200)), ImGuiChildFlags_None);
	int shown = 0;
	for (size_t i = 0; i < meshes.size() && shown < 400; i++) {
		if (!flt.empty() && Lower (meshes[i]).find (flt) == std::string::npos) continue;
		shown++;
		ImGui::PushID ((int)i);
		std::string detail = "Meshes/" + meshes[i] + ".msh";
		if (ui::ListRow ("##m", ICON_LC_BOX, meshes[i].c_str(), detail.c_str(), meshSel == meshes[i])) { SelectMesh (meshes[i]); meshPath[0] = '\0'; }
		uianchor::SetItem (("creator.mesh." + meshes[i]).c_str());
		ImGui::PopID ();
	}
	if (!shown) ui::TextDim ("No mesh matches.");
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ImGui::InputTextWithHint ("##cmeshpath", ICON_LC_FOLDER "  Or a file: /path/to/ship.msh", meshPath, sizeof(meshPath), ImGuiInputTextFlags_EnterReturnsTrue)) {
		std::error_code ec;
		fs::path p (meshPath);
		if (fs::exists (p, ec) && Lower (p.extension().string()) == ".msh") {
			std::string rel = fs::relative (fs::absolute (p, ec), fs::absolute ("Meshes", ec), ec).generic_string ();
			if (!rel.empty()) SelectMesh (rel.substr (0, rel.size() - 4));
		} else newError = "No .msh file there";
	}
	// what the mesh is
	if (!meshSel.empty()) {
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (infoOk ? ui::TEXT_DIM : ui::WARNING));
		if (infoOk) ImGui::Text ("%s:  %.1f x %.1f x %.1f m,  %zu triangles,  hulls %.0f m³", meshSel.c_str(),
			infoHi[0] - infoLo[0], infoHi[1] - infoLo[1], infoHi[2] - infoLo[2], infoTriangles, infoVolume);
		else ImGui::Text ("%s: cannot be read", meshSel.c_str());
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	} // [build]

	ui::SectionHeader (newFrom == 0 ? "2   Name" : "2   Name and mass"); // [r19] (from parts: the ship first)
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	ImGui::BeginGroup ();
	FieldLabel ("Class (the folder's name)");
	ImGui::SetNextItemWidth (half);
	bool clsEdited = ImGui::InputText ("##ccls", className, sizeof(className));
	uianchor::SetItem ("creator.new.class");
	if (clsEdited && titleAuto) snprintf (title, sizeof(title), "%s", className); // (the title follows until it is typed)
	ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup ();
	FieldLabel ("Title");
	ImGui::SetNextItemWidth (half);
	if (ImGui::InputText ("##ctitle", title, sizeof(title))) titleAuto = false;
	ImGui::EndGroup ();
	if (newFrom == 1) { // [build]
	ImGui::BeginGroup ();
	FieldLabel ("Empty mass");
	ImGui::SetNextItemWidth (half);
	ImGui::DragFloat ("##cmass", &mass, std::max (1.0f, mass * 0.005f), 1.0f, 1e9f, "%.0f kg");
	ImGui::EndGroup ();
	NextColumn ();
	ImGui::BeginGroup ();
	ImGui::Dummy (ImVec2(0, ImGui::GetTextLineHeight ()));
	ui::PushFont (f.body, ui::SIZE_SMALL);
	ui::TextDim ("Estimated: %.0f kg per m³ of hull volume", creator::DENSITY);
	ui::PopFont ();
	ImGui::EndGroup ();
	} // [build]
	ui::PushFont (f.mono, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
	ImGui::Text ("%s/%s/vessel.def", creator::ShipsDir ().c_str(), className);
	ImGui::PopStyleColor ();
	ui::PopFont ();

	ui::SectionHeader ("3   Start"); // [r19] (from parts: the ship, the name, the start)
	static const char *envs[] = { ICON_LC_WAREHOUSE "  On the ground", ICON_LC_ROCKET "  On the pad, upright", ICON_LC_ORBIT "  In orbit" }; // [stages] (the pad)
	ui::Segmented ("##cenv", envs, 3, &hangarEnv);
	{ // [build] (tests: creator.new.env.ground / pad / orbit)
		ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		static const char *ids[3] = { "ground", "pad", "orbit" };
		for (int i = 0; i < 3; i++) uianchor::Set ((std::string ("creator.new.env.") + ids[i]).c_str(), a.x + (b.x - a.x) * (i + 0.5f) / 3, (a.y + b.y) * 0.5f);
	}
	ImGui::Dummy (ImVec2(0, ui::Px (2)));
	if (newFrom == 1) ui::Toggle ("Copy the mesh and its textures into the ship's folder", &copyMesh); // [build]

	float bh = ImGui::GetFrameHeight () * 1.5f, sp = ImGui::GetStyle().ItemSpacing.x;
	float by = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - ImGui::GetStyle().WindowPadding.y - bh;
	if (!newError.empty ()) {
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, by - ImGui::GetTextLineHeightWithSpacing () - ui::Px (6)));
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
		ImGui::TextUnformatted (newError.c_str());
		ImGui::PopStyleColor ();
	}
	ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, by));
	float bw = ui::Px (140);
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax().x - 2 * bw - ui::Px (110) - sp);
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) newShip = false;
	ImGui::SameLine ();
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	ImGui::BeginDisabled (newFrom == 1 && (meshSel.empty() || !infoOk)); // [build]
	if (ui::PrimaryButton (ICON_LC_WAREHOUSE "  Create and open", ImVec2(-FLT_MIN, bh))) {
		if (CreateShip (newError)) {
			creator::RequestHangar (className, hangarEnv == 2 ? creator::ORBIT : hangarEnv == 1 ? creator::PAD : creator::GROUND); // [stages]
			newShip = false;
			scanned = false;
			res = HANGAR;
		}
	}
	ImGui::EndDisabled ();
	ImGui::PopStyleVar ();
	uianchor::SetItem ("creator.new.create");
	ImGui::End ();
}
