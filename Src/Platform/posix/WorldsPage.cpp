// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldsPage.h"
#include "ScenarioBuilder.h"
#include "Orbiter.h"
#include "Config.h"
#include "ShipDefs.h"
#include "GenericVessel.h"
#include "GraphicsAPI.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

/// a world's folder name: what the page keys it by (two folders may carry one Name, a copy made by hand)
static std::string Folder (const worlds::WorldInfo &w)
{
	return fs::path (w.dir).filename ().string ();
}


namespace {

std::string Lower (std::string s)
{
	for (char &c : s) c = (char)std::tolower ((unsigned char)c);
	return s;
}

std::string TimeText (std::time_t t)
{
	std::tm tm {};
	localtime_r (&t, &tm);
	char buf[48];
	std::strftime (buf, sizeof (buf), "%d %b %Y, %H:%M", &tm);
	return buf;
}

const char *KindLabel (const std::string &kind)
{
	if (kind == "autosave") return "Autosave";
	if (kind == "quick") return "Quicksave";
	if (kind == "change") return "Before a change";
	if (kind == "start") return "Start";
	return "Save";
}

void FieldLabel (const char *text)
{
	ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
	ImGui::TextColored (ui::Col (ui::TEXT_DIM), "%s", text);
	ui::PopFont ();
}

void Warning (const std::string &text, const char *anchor)
{
	if (text.empty ()) return;
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
	ImGui::TextWrapped ("%s", text.c_str ());
	ImGui::PopStyleColor ();
	uianchor::SetItem (anchor);
}

} // namespace

WorldsPage::WorldsPage (Orbiter *o) : orbiter (o), root (worlds::Root ())
{
}

WorldsPage::~WorldsPage ()
{
	ReleaseResources ();
}

void WorldsPage::ReleaseResources ()
{
	if (image) {
		if (auto *gc = orbiter->GetGraphicsClient ()) gc->clbkReleaseSurface (image);
		image = NULL;
	}
	imageFor.clear ();
}

void WorldsPage::Scan ()
{
	list = worlds::List (root);
	if (!sel.empty () && !Selected ()) sel.clear ();
	if (sel.empty () && !list.empty ()) sel = Folder (list[0]);
	saves.clear ();
	if (const worlds::WorldInfo *w = Selected ()) saves = worlds::Saves (w->dir);
	if (!selSave.empty () && std::none_of (saves.begin (), saves.end (), [this](const worlds::SaveInfo &s) { return s.stem == selSave; }))
		selSave.clear ();
	scanned = true;
}

void WorldsPage::ScanScenarios ()
{
	scenarios.clear ();
	std::string dir = orbiter->Cfg ()->CfgDirPrm.ScnDir;
	std::replace (dir.begin (), dir.end (), '\\', '/');
	while (!dir.empty () && dir.back () == '/') dir.pop_back ();
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator (dir, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
		if (!it->is_regular_file (ec) || it->path ().extension () != ".scn") continue;
		std::string rel = fs::relative (it->path (), dir, ec).generic_string ();
		rel.resize (rel.size () - 4);
		// (not the saves of sessions: quicksaves, the current state, recordings, the builder's preview)
		if (rel.compare (0, 10, "Quicksave/") == 0 || rel.compare (0, 9, "Playback/") == 0 ||
			rel == "(Current state)" || rel.find ("(Preview)") != std::string::npos) continue;
		scenarios.push_back (rel);
	}
	std::sort (scenarios.begin (), scenarios.end (), [](const std::string &a, const std::string &b) { return Lower (a) < Lower (b); });
	scenariosScanned = true;
}

/// a new world's save 0 keeps the designs of its Creator ships (a copy of
/// each in the world, listed in the save) - as every save of a world does;
/// the world is removed again if they cannot be kept
static bool KeepDesigns (const worlds::WorldInfo &w, const std::string &text, std::string &err)
{
	std::string out;
	auto defPath = [](const std::string &cls) { return generic_vessel::DefPath (cls.c_str ()); };
	bool ok = shipdefs::AddSnapshots (w.dir, text, defPath, out, err);
	if (ok && out != text) {
		std::ofstream s (fs::path (w.dir) / "Saves" / "start.scn", std::ios::binary | std::ios::trunc);
		s << out;
		if (!s) ok = false, err = "Cannot write the world's start.";
	}
	if (!ok) {
		std::error_code ec;
		fs::remove_all (w.dir, ec);
		err = "Cannot keep the ships' designs: " + err;
	}
	return ok;
}

const worlds::WorldInfo *WorldsPage::Selected () const
{
	for (const worlds::WorldInfo &w : list) if (Folder (w) == sel) return &w;
	return nullptr;
}

WorldsPage::Result WorldsPage::Draw (float x, float y, float w, float h)
{
	Result res = NONE;
	if (!scanned) Scan ();
	{
		std::string e = orbiter->TakeLaunchError ();
		if (!e.empty ()) launchError = e;
	}
	float lw = std::min (ui::Px (420), w * 0.36f), gap = ui::Px (18), rw = w - lw - gap;

	ImGui::SetCursorScreenPos (ImVec2(x, y));
	if (ui::BeginPanel ("##wlist", ImVec2(lw, h))) DrawList (res);
	ui::EndPanel ();

	ImGui::SetCursorScreenPos (ImVec2(x + lw + gap, y));
	if (ui::BeginPanel ("##wdetail", ImVec2(rw, h))) {
		if (creating) DrawNew (res);
		else DrawWorld (res);
	}
	ui::EndPanel ();

	if (renaming) DrawRename ();
	if (deleting) DrawDelete ();
	return res;
}

void WorldsPage::DrawList (Result &res)
{
	float bh = ImGui::GetFrameHeight () * 1.5f;
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	if (ui::PrimaryButton (ICON_LC_PLUS "  New world", ImVec2(-FLT_MIN, bh))) {
		creating = true;
		newError.clear ();
		newName[0] = '\0';
	}
	uianchor::SetItem ("worlds.new");
	ImGui::PopStyleVar ();
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	Warning (launchError, "worlds.error");
	ui::SectionHeader ("Your worlds");
	ImGui::BeginChild ("##wl", ImVec2(0, 0), ImGuiChildFlags_None);
	if (list.empty ()) ui::TextDim ("No worlds yet. A world is a game that goes on: its ships, bases and time are saved together.");
	for (const worlds::WorldInfo &wi : list) {
		bool activated = false;
		const std::string folder = Folder (wi);
		if (ui::ListRow (("##w" + folder).c_str (), ICON_LC_GLOBE, wi.name.c_str (), wi.lastPlayed.c_str (), folder == sel && !creating, &activated)) {
			if (sel != folder) selSave.clear ();
			sel = folder;
			creating = false;
			scanned = false;
		}
		uianchor::SetItem (("worlds.item." + folder).c_str ());
		if (activated && !saves.empty ()) {
			launch = fs::absolute (saves[0].path).string ();
			res = LAUNCH;
		}
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void WorldsPage::DrawImage (float w, const std::string &file)
{
	if (imageFor != file) {
		ReleaseResources ();
		imageFor = file;
		auto *gc = orbiter->GetGraphicsClient ();
		std::error_code ec;
		if (gc && !file.empty () && fs::exists (file, ec)) {
			image = gc->clbkLoadSurface (file.c_str (), OAPISURFACE_TEXTURE, true);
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
		dl->AddImageRounded (ImTextureRef(id), p0, p1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, ui::Px (8));
	} else {
		dl->AddRectFilledMultiColor (p0, p1, ui::Col32 (ui::RAISED), ui::Col32 (ui::RAISED), ui::Col32 (ui::BACKDROP), ui::Col32 (ui::BACKDROP));
		ui::PushFont (ui::GetFonts().body, ui::SIZE_DISPLAY * 1.6f);
		ImVec2 is = ImGui::CalcTextSize (ICON_LC_GLOBE);
		dl->AddText (ImVec2((p0.x + p1.x - is.x) * 0.5f, (p0.y + p1.y - is.y) * 0.5f), ui::Col32 (ui::TEXT_FAINT), ICON_LC_GLOBE);
		ui::PopFont ();
	}
	ImGui::Dummy (ImVec2(w, h));
}

void WorldsPage::DrawWorld (Result &res)
{
	const worlds::WorldInfo *wi = Selected ();
	if (!wi) {
		ui::TextDim ("Make a world with New world: from any scenario, or a fresh start at a base of your choice.");
		return;
	}
	const ui::Fonts &f = ui::GetFonts ();
	const worlds::SaveInfo *save = nullptr;
	for (const worlds::SaveInfo &s : saves) if (s.stem == selSave) save = &s;
	if (!save && !saves.empty ()) save = &saves[0];

	float w = ImGui::GetContentRegionAvail ().x;
	float iw = std::min (w * 0.5f, ui::Px (420));
	ImVec2 top = ImGui::GetCursorScreenPos ();
	DrawImage (iw, save ? save->path.substr (0, save->path.size () - 4) + ".jpg" : std::string ());
	ImGui::SetCursorScreenPos (ImVec2(top.x + iw + ui::Px (18), top.y));
	ImGui::BeginGroup ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted (wi->name.c_str ());
	ui::PopFont ();
	ui::Property ("Created", "%s", wi->created.c_str ());
	ui::Property ("Last played", "%s", wi->lastPlayed.c_str ());
	ui::Property ("Started from", "%s", wi->start == "fresh" ? "a fresh start" : wi->start.c_str ());
	ImGui::Dummy (ImVec2(0, ui::Px (8)));
	float bh = ImGui::GetFrameHeight () * 1.5f, bw = ui::Px (150);
	ImGui::BeginDisabled (saves.empty ());
	if (ui::PrimaryButton (ICON_LC_PLAY "  Continue", ImVec2(bw, bh)) && !saves.empty ()) {
		launch = fs::absolute (saves[0].path).string ();
		res = LAUNCH;
	}
	uianchor::SetItem ("worlds.continue");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_HISTORY "  Load save", ImVec2(bw, bh)) && save) {
		launch = fs::absolute (save->path).string ();
		res = LAUNCH;
	}
	uianchor::SetItem ("worlds.load");
	ImGui::EndDisabled ();
	if (ui::SecondaryButton (ICON_LC_PENCIL "  Rename", ImVec2(bw, bh))) {
		renaming = true;
		renameError.clear ();
		snprintf (renameName, sizeof (renameName), "%s", wi->name.c_str ());
	}
	uianchor::SetItem ("worlds.rename");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Delete", ImVec2(bw, bh))) {
		deleting = true;
		deleteError.clear ();
	}
	uianchor::SetItem ("worlds.delete");
	ImGui::EndGroup ();
	ImGui::SetCursorScreenPos (ImVec2(top.x, std::max (ImGui::GetItemRectMax ().y, top.y + iw * 9.0f / 16.0f) + ui::Px (14)));

	ui::SectionHeader ("Saves");
	ImGui::BeginChild ("##wsaves", ImVec2(0, 0), ImGuiChildFlags_None);
	for (const worlds::SaveInfo &s : saves) {
		bool activated = false;
		std::string label = std::string (KindLabel (s.kind)) + (s.kind == "start" ? "" : " " + std::to_string (s.number));
		if (ui::ListRow (("##s" + s.stem).c_str (), s.kind == "quick" ? ICON_LC_SAVE : ICON_LC_HISTORY, label.c_str (),
				TimeText (s.when).c_str (), save == &s, &activated))
			selSave = s.stem;
		uianchor::SetItem (("worlds.save." + s.stem).c_str ());
		if (activated) {
			launch = fs::absolute (s.path).string ();
			res = LAUNCH;
		}
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void WorldsPage::DrawNew (Result &res)
{
	const ui::Fonts &f = ui::GetFonts ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("New world");
	ui::PopFont ();
	ui::TextDim ("A world keeps going: its time, ships and bases are saved together, and Continue picks up where you left.");
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	FieldLabel ("Name");
	ImGui::SetNextItemWidth (-FLT_MIN);
	ImGui::InputText ("##wname", newName, sizeof (newName));
	uianchor::SetItem ("worlds.new.name");
	ImGui::Dummy (ImVec2(0, ui::Px (4)));
	static const char *kinds[2] = { "From a scenario", "Fresh start" };
	bool clicked = false;
	ui::Segmented ("##wkind", kinds, 2, &startKind, &clicked);
	{
		// (each half of the switch as its own anchor, for tests)
		ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
		float mid = (a.x + b.x) * 0.5f;
		uianchor::Set ("worlds.new.scenario", (a.x + mid) * 0.5f, (a.y + b.y) * 0.5f);
		uianchor::Set ("worlds.new.fresh", (mid + b.x) * 0.5f, (a.y + b.y) * 0.5f);
	}
	ImGui::Dummy (ImVec2(0, ui::Px (6)));

	float bh = ImGui::GetFrameHeight () * 1.5f, bw = ui::Px (170);
	float footer = bh + ui::Px (12) + (newError.empty () ? 0.0f : ImGui::GetTextLineHeightWithSpacing () * 2.0f);
	ImGui::BeginChild ("##wnewbody", ImVec2(0, -footer), ImGuiChildFlags_None);
	if (startKind == 0) {
		if (!scenariosScanned) ScanScenarios ();
		ui::SearchField ("##wfilter", "Search scenarios", filter, sizeof (filter));
		uianchor::SetItem ("worlds.new.filter");
		std::string flt = Lower (filter);
		ImGui::BeginChild ("##wscn", ImVec2(0, 0), ImGuiChildFlags_None);
		for (const std::string &s : scenarios) {
			if (!flt.empty () && Lower (s).find (flt) == std::string::npos) continue;
			if (ui::ListRow (("##scn" + s).c_str (), ICON_LC_FILE, s.c_str (), "", s == newScenario)) newScenario = s;
			uianchor::SetItem (("worlds.scn." + s).c_str ());
		}
		ui::ScrollFade ();
		ImGui::EndChild ();
	} else {
		if (!builder) builder = std::make_unique<ScenarioBuilder> (orbiter);
		builder->DrawWorldStart (ImGui::GetContentRegionAvail ().x);
	}
	ImGui::EndChild ();

	Warning (newError, "worlds.new.error");
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - 2 * bw - ImGui::GetStyle ().ItemSpacing.x);
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) creating = false;
	uianchor::SetItem ("worlds.new.cancel");
	ImGui::SameLine ();
	if (ui::PrimaryButton (ICON_LC_PLAY "  Create and fly", ImVec2(bw, bh))) {
		newError.clear ();
		std::string text, start;
		if (startKind == 0) {
			if (newScenario.empty ()) newError = "Choose the scenario the world starts from.";
			else {
				std::string dir = orbiter->Cfg ()->CfgDirPrm.ScnDir;
				std::replace (dir.begin (), dir.end (), '\\', '/');
				if (!dir.empty () && dir.back () != '/') dir += '/';
				std::ifstream in (dir + newScenario + ".scn", std::ios::binary);
				std::stringstream ss;
				ss << in.rdbuf ();
				if (!in) newError = "Cannot read the scenario " + newScenario + ".";
				text = ss.str (), start = newScenario;
			}
		} else if (builder && builder->WorldStartValid (newError)) {
			text = builder->Text (), start = "fresh";
		}
		worlds::WorldInfo made;
		if (newError.empty () && worlds::Create (root, newName, start, text, made, newError)
			&& KeepDesigns (made, text, newError)) {
			creating = false;
			sel = Folder (made);
			selSave.clear ();
			scanned = false;
			launch = fs::absolute (fs::path (made.dir) / "Saves" / "start.scn").string ();
			res = LAUNCH;
		}
	}
	uianchor::SetItem ("worlds.new.create");
}

void WorldsPage::DrawRename ()
{
	const ui::Fonts &f = ui::GetFonts ();
	if (ui::ModalDim ("##wrendim") || ImGui::IsKeyPressed (ImGuiKey_Escape, false)) renaming = false;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.4f), 0, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2(ui::Px (520), ui::Px (210)));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##wrename", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::Text ("Rename %s", Selected () ? Selected ()->name.c_str () : sel.c_str ());
	ui::PopFont ();
	FieldLabel ("New name");
	ImGui::SetNextItemWidth (-FLT_MIN);
	ImGui::InputText ("##wrenname", renameName, sizeof (renameName));
	uianchor::SetItem ("worlds.rename.name");
	Warning (renameError, "worlds.rename.error");
	ImGui::Dummy (ImVec2(0, ui::Px (8)));
	float bh = ImGui::GetFrameHeight () * 1.4f, bw = ui::Px (140);
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - 2 * bw - ImGui::GetStyle ().ItemSpacing.x);
	if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) renaming = false;
	ImGui::SameLine ();
	if (ui::PrimaryButton ("Rename", ImVec2(bw, bh))) {
		std::string to (renameName);
		if (worlds::Rename (root, sel, to, renameError)) {
			size_t a = to.find_first_not_of (" \t"), b = to.find_last_not_of (" \t");
			sel = a == std::string::npos ? to : to.substr (a, b - a + 1);
			renaming = false;
			scanned = false;
			ReleaseResources ();
		}
	}
	uianchor::SetItem ("worlds.rename.ok");
	ImGui::End ();
}

void WorldsPage::DrawDelete ()
{
	const ui::Fonts &f = ui::GetFonts ();
	if (ui::ModalDim ("##wdeldim") || ImGui::IsKeyPressed (ImGuiKey_Escape, false)) deleting = false;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.4f), 0, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2(ui::Px (520), ui::Px (236)));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##wdelete", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::Text ("Delete %s?", Selected () ? Selected ()->name.c_str () : sel.c_str ());
	ui::PopFont ();
	ImGui::TextWrapped ("All of its saves, its bases and its copies of ship designs are deleted. This cannot be undone.");
	Warning (deleteError, "worlds.delete.error");
	ImGui::Dummy (ImVec2(0, ui::Px (8)));
	float bh = ImGui::GetFrameHeight () * 1.4f, bw = ui::Px (140);
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - 2 * bw - ImGui::GetStyle ().ItemSpacing.x);
	if (ui::SecondaryButton ("Keep it", ImVec2(bw, bh))) deleting = false;
	ImGui::SameLine ();
	ImGui::PushStyleColor (ImGuiCol_Button, ui::Col (ui::WARNING));
	if (ui::PrimaryButton (ICON_LC_TRASH_2 "  Delete", ImVec2(bw, bh))) {
		ReleaseResources ();
		if (worlds::Remove (root, sel, deleteError)) {
			deleting = false;
			sel.clear ();
			selSave.clear ();
			scanned = false;
		}
	}
	ImGui::PopStyleColor ();
	uianchor::SetItem ("worlds.delete.confirm");
	ImGui::End ();
}
