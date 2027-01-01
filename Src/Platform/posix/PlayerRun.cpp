// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The program as a player starts it (no scenario, no developer
// switch): it opens in the world played last, on its map (WorldShell). A
// mission is a session of its own; its end opens the world again. On a
// first start a world is made.
//
// Never locked out: a world that is missing or whose newest save is
// damaged, a session that could not be made, or an opening that never
// finished the last time (WorldStart.h: State::opening - an add-on or the
// graphics ended the program) lead to a small screen that needs none of
// them: open it again, an earlier save, another or a new world, the
// settings, quit.
// =======================================================================

#include "WorldShell.h"
#include "WorldsWindow.h"
#include "WorldStart.h"
#include "WorldStore.h"
#include "ShipList.h"
#include "SettingsUI.h"
#include "Orbiter.h"
#include "Config.h"
#include "DlgMgr.h"
#include "GraphicsAPI.h"
#include "Log.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "Audio/AudioSystem.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

extern char ScenarioName[256];

namespace {

std::string Absolute (const std::string &p) { std::error_code ec; return fs::absolute (p, ec).string (); }
std::string FolderOf (const std::string &dir) { return fs::path (dir).filename ().string (); }

/// what is shown while the next session is made
class CoverDlg: public ImGuiDialog {
public:
	explicit CoverDlg (const std::string &title): ImGuiDialog ("Opening"), title (title) { active = true; }
	void Display () override { playerui::Cover (title, "OPENING"); frames++; }
	void OnDraw () override {}
	std::string title;
	int frames = 0;
};

/// the screen without a world
class StartScreen: public ImGuiDialog {
public:
	StartScreen (Orbiter *o, const std::string &title, const std::string &text): ImGuiDialog ("Start"), orbiter (o), title (title), text (text), worlds (o) { active = true; }
	/// a save offered: "Open it again", "Open the save before it"
	void Offer (const std::string &label, const std::string &save) { offers.push_back ({ label, save }); }
	void OnDraw () override {}
	void Display () override;
	bool Done () const { return quit || !save.empty (); }
	void Release () { worlds.Release (); }

	bool quit = false;
	std::string save;

private:
	Orbiter *orbiter;
	std::string title, text;
	std::vector<std::pair<std::string, std::string>> offers;
	WorldsWindow worlds;
	std::unique_ptr<SettingsUI> settings;
	enum { MAIN, WORLDS, SETTINGS } page = MAIN;
};

void StartScreen::Display ()
{
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::GetBackgroundDrawList ()->AddRectFilled (vp->Pos, ImVec2 (vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), ui::Col32 (ui::BACKDROP));
	const float W = vp->Size.x, H = vp->Size.y, m = ui::Px (42), w = ui::Px (560);
	const bool esc = ImGui::IsKeyPressed (ImGuiKey_Escape, false);
	playerui::Begin ("##starthead", 0, 0, W, ui::Px (88), 0.0f);
	playerui::Spaced ("ORBITER", ui::Px (4.5f), ui::Col32 (ui::TEXT), 27.0f, ImVec2 (m, ui::Px (32)));
	ImGui::End ();

	playerui::Begin ("##start", (W - w) * 0.5f, H * 0.24f, w, 0.0f);
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_TITLE);
	ImGui::PushTextWrapPos (0.0f);
	ImGui::TextUnformatted (title.c_str ());
	ImGui::PopTextWrapPos ();
	ui::PopFont ();
	uianchor::SetItem ("start.title");
	if (!text.empty ()) playerui::Wrapped (text, ui::TEXT_DIM);
	ImGui::Dummy (ImVec2 (0, ui::Px (12)));
	const ImVec2 sz (-FLT_MIN, ImGui::GetFrameHeight () * 1.5f);
	for (size_t i = 0; i < offers.size (); i++) {
		const std::string l = std::string (ICON_LC_PLAY) + "   " + offers[i].first;
		if (i ? ui::SecondaryButton (l.c_str (), sz) : ui::PrimaryButton (l.c_str (), sz)) save = offers[i].second;
		uianchor::SetItem (("start.offer" + std::to_string (i)).c_str ());
	}
	if (ui::SecondaryButton (ICON_LC_GLOBE "   Another world or save", sz)) worlds.Show (), page = WORLDS;
	uianchor::SetItem ("start.worlds");
	if (ui::SecondaryButton (ICON_LC_PLUS "   New world", sz)) worlds.Show (true), page = WORLDS;
	uianchor::SetItem ("start.new");
	if (ui::SecondaryButton (ICON_LC_SETTINGS "   Settings", sz)) page = SETTINGS;
	uianchor::SetItem ("start.settings");
	if (ui::SecondaryButton (ICON_LC_POWER "   Quit", sz)) quit = true;
	uianchor::SetItem ("start.quit");
	ImGui::End ();

	if (page == WORLDS) {
		WorldsWindow::Result r = worlds.Draw ();
		if (r == WorldsWindow::CLOSED || (esc && !worlds.Back ())) page = MAIN;
		else if (r == WorldsWindow::OPEN) save = worlds.Path ();
	} else if (page == SETTINGS) {
		if (!settings) settings = std::make_unique<SettingsUI> (orbiter, SettingsUI::LAUNCHPAD);
		if (ui::ModalDim ("##setdim", 0.75f) || esc) page = MAIN;
		playerui::Begin ("##startsettings", m, ui::Px (96), W - 2 * m, H - ui::Px (96) - m, 1.0f);
		ui::BringToFront ();
		if (ui::SecondaryButton (ICON_LC_ARROW_LEFT "  Back")) page = MAIN;
		uianchor::SetItem ("start.settings.back");
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		settings->Draw (ImGui::GetContentRegionAvail ().x, ImGui::GetContentRegionAvail ().y, false);
		ImGui::End ();
	}
}

/// the first world: the first ship of the list on the runway at Cape Canaveral, by day
bool MakeFirstWorld (Orbiter *o, const std::string &root, std::string &save, std::string &err)
{
	std::string cfg (o->Cfg ()->CfgDirPrm.ConfigDir);
	std::replace (cfg.begin (), cfg.end (), '\\', '/');
	while (!cfg.empty () && cfg.back () == '/') cfg.pop_back ();
	const std::vector<shiplist::Ship> ships = shiplist::Load (cfg);
	const worldstart::Place &p = worldstart::Places ()[0];
	const shiplist::Ship *k = nullptr;
	for (const shiplist::Ship &s : ships) if (!k && (s.where & p.where)) k = &s;
	if (!k) { err = "No ship is installed that could start there."; return false; }
	const double now = (double)std::time (nullptr) / 86400.0 + 40587.0;
	worlds::WorldInfo w;
	if (!worlds::Create (root, worlds::FreeName (root, "My world"), "fresh", worldstart::Text (p, k->cls, worldstart::ShipName (k->prefix, {}), worldstart::DayTime (p, now), k->ground, k->first), w, err)) return false;
	save = (fs::path (w.dir) / "Saves" / "start.scn").string ();
	return true;
}

} // namespace

bool Orbiter::RunScreen (ImGuiDialog &screen, const std::function<bool ()> &done)
{
	DialogManager *dlg = new DialogManager (this, NULL); // (ImGui context)
	dlg->AddEntry (&screen);
	bool closed = false;
	auto next = std::chrono::steady_clock::now ();
	while (!done () && !closed) {
		gclient->clbkUpdate (false); // window events
		for (const DIDEVICEOBJECTDATA &k : platformKbuf) m_controls->Hear (k.dwOfs, (k.dwData & 0x80) != 0, platformKstate); // (the settings)
		platformKbuf.clear ();
		if (bPlatformClose) bPlatformClose = false, closed = true;
		dlg->ImGuiNewFrame ();
		gclient->clbkRenderScene ();
		gclient->clbkImGuiRenderDrawData ();
		gclient->clbkDisplayFrame ();
		if (m_audio) m_audio->Idle ();
		next += std::chrono::microseconds (16667);
		auto now = std::chrono::steady_clock::now ();
		if (next > now) std::this_thread::sleep_until (next);
		else next = now;
	}
	dlg->DelEntry (&screen);
	delete dlg;
	return !closed;
}

void Orbiter::MakeWorldShell ()
{
	worldShell = new WorldShell (this);
	pDlgMgr->AddEntry (worldShell);
	if (mapNext) worldShell->Open (true);
	mapNext = false;
}

void Orbiter::RunPlayer ()
{
	playerMode = true;
	const std::string root = worlds::Root ();
	std::string save, title, text; // (title: the start screen is due)
	std::vector<std::pair<std::string, std::string>> offers;
	bool openingFailed = worldstart::ReadState (root).opening;

	auto offerSaves = [&](const std::string &dir, const char *first) { // (its newest good save, and the one before)
		std::string err;
		int n = 0;
		for (const worlds::SaveInfo &s : worlds::Saves (dir)) {
			if (n == 2) break;
			if (!worlds::CheckSave (s.path, err)) continue;
			offers.push_back ({ n || !first ? "Open the save from " + playerui::When (s.when) : first, s.path });
			n++;
		}
	};
	// the world played last, or the first; what is wrong with it: title, text
	auto choose = [&]() {
		const worldstart::State st = worldstart::ReadState (root);
		const std::vector<worlds::WorldInfo> list = worlds::List (root);
		if (list.empty ()) {
			std::string err;
			if (!MakeFirstWorld (this, root, save, err)) title = "A world could not be made", text = err;
			return;
		}
		const worlds::WorldInfo *w = nullptr;
		for (const worlds::WorldInfo &i : list) if (FolderOf (i.dir) == st.world) w = &i;
		if (!w && !st.world.empty ()) {
			title = "\xE2\x80\x9C" + st.world + "\xE2\x80\x9D is gone";
			offerSaves (list[0].dir, ("Open " + list[0].name).c_str ());
			if (offers.size () > 1) offers.resize (1);
			return;
		}
		if (!w) w = &list[0];
		const std::vector<worlds::SaveInfo> saves = worlds::Saves (w->dir);
		std::string err;
		if (openingFailed) {
			title = "Orbiter ended while it opened \xE2\x80\x9C" + w->name + "\xE2\x80\x9D";
			offerSaves (w->dir, "Try again");
		} else if (saves.empty () || !worlds::CheckSave (saves[0].path, err)) {
			title = "The last save of \xE2\x80\x9C" + w->name + "\xE2\x80\x9D cannot be opened";
			text = (saves.empty () ? std::string ("The world has no saves.") : err);
			offerSaves (w->dir, nullptr);
		} else save = saves[0].path;
	};

	mapNext = true;
	for (;;) {
		if (save.empty () && title.empty ()) choose ();
		openingFailed = false;
		if (save.empty ()) {
			LOGOUT ("Start screen: %s", title.c_str ());
			StartScreen scr (this, title, text);
			for (const auto &o : offers) scr.Offer (o.first, o.second);
			const bool open = RunScreen (scr, [&]() { return scr.Done (); });
			scr.Release ();
			ApplyVideoSettings ();
			if (!open || scr.quit) break;
			save = scr.save;
			mapNext = true;
		}
		title.clear (), text.clear (), offers.clear ();

		// can it be opened?
		const std::string wd = worlds::WorldOfSave (save);
		std::string err, name = fs::path (save).stem ().string ();
		if (!wd.empty ()) {
			worlds::WorldInfo wi;
			if (worlds::Read (wd, wi)) name = wi.name;
			save = Absolute (save);
			if (worlds::CheckSave (save, err)) {
				const std::string sys = worldstart::SystemOf (save);
				std::error_code ec;
				if (!sys.empty () && !fs::exists (ConfigPath (sys.c_str ()), ec)) err = "Its planetary system \xE2\x80\x9C" + sys + "\xE2\x80\x9D is not installed.";
			}
		} else {
			std::error_code ec;
			if (!fs::exists (ScnPath (save.c_str ()), ec)) err = "The file is missing.";
		}
		if (!err.empty ()) {
			title = "\xE2\x80\x9C" + name + "\xE2\x80\x9D cannot be opened", text = err;
			if (!wd.empty ()) offerSaves (wd, nullptr);
			save.clear ();
			continue;
		}

		CoverDlg cover (name);
		if (!RunScreen (cover, [&]() { return cover.frames >= 2; })) break;
		worldstart::State st = worldstart::ReadState (root);
		if (!wd.empty ()) st.world = FolderOf (wd);
		st.opening = true;
		worldstart::WriteState (root, st);
		toWorld = dropWorld = false;
		RunSession (save);
		mapNext = mapNext && !relaunch.empty (); // (asked for by the one that ended)
		st = worldstart::ReadState (root); // (renamed, or another one by now)
		const std::string played = st.world;
		if (dropWorld) {
			std::string e;
			if (!worlds::Remove (root, played, e)) title = "The world could not be deleted", text = e;
			st.world.clear ();
		}
		st.opening = false;
		worldstart::WriteState (root, st);
		LOGOUT ("Player: session ended");

		std::string bad = TakeLaunchError (), next = TakeRelaunch ();
		save.clear ();
		if (!bad.empty ()) {
			title = "\xE2\x80\x9C" + name + "\xE2\x80\x9D: something went wrong", text = bad;
			if (!played.empty ()) offerSaves ((fs::path (root) / played).string (), nullptr);
			bExitRequested = toWorld = dropWorld = false;
			mapNext = true;
			continue;
		}
		if (bExitRequested || bFastExit) break;
		if (!next.empty ()) { save = next; continue; }
		if (!toWorld) break; // (the window was closed)
		mapNext = true;
	}
	playerMode = false;
}

bool Orbiter::RenameWorld (const std::string &to0, std::string &err)
{
	const std::string root = worlds::Root (), from = FolderOf (world.Dir ());
	if (!worlds::Rename (root, from, to0, err)) return false;
	std::string to (to0);
	to.erase (0, to.find_first_not_of (" \t"));
	to.erase (to.find_last_not_of (" \t") + 1);
	const std::string dir = (fs::path (root) / to).string ();
	world.Rebind (dir, to);
	if (!rootScenario.empty ()) rootScenario = Absolute ((fs::path (dir) / "Saves" / fs::path (rootScenario).filename ()).string ()); // (Restart goes there)
	if (rootScenario.size () < sizeof (ScenarioName)) strcpy (ScenarioName, rootScenario.c_str ());
	if (worldShell) worldShell->WorldMoved ();
	worldstart::State st = worldstart::ReadState (root);
	st.world = to;
	worldstart::WriteState (root, st);
	return true;
}

bool Orbiter::SaveWorldAs (const std::string &to, std::string &err)
{
	const std::string root = worlds::Root (), oldDir = world.Dir (), oldName = world.Name ();
	// (the one left behind keeps what happened in it)
	if (world.Changed () && SaveWorld ("autosave").empty ()) { err = "Not saved: " + world.SaveError (); return false; }
	worlds::WorldInfo w;
	if (!worlds::Branch (root, oldDir, to, w, err)) return false;
	world.Rebind (w.dir, w.name);
	const std::string save = SaveWorld ("quick");
	if (save.empty ()) {
		err = "Not saved: " + world.SaveError ();
		world.Rebind (oldDir, oldName);
		std::string e;
		worlds::Remove (root, FolderOf (w.dir), e);
		return false;
	}
	rootScenario = save;
	if (save.size () < sizeof (ScenarioName)) strcpy (ScenarioName, save.c_str ());
	if (worldShell) worldShell->WorldMoved ();
	worldstart::State st = worldstart::ReadState (root);
	st.world = FolderOf (w.dir);
	worldstart::WriteState (root, st);
	return true;
}

bool Orbiter::SaveMission (const std::string &name0, const std::string &about, std::string &err)
{
	std::string dir (pConfig->CfgDirPrm.ScnDir), name (name0);
	std::replace (dir.begin (), dir.end (), '\\', '/');
	dir = (fs::path (dir) / "My missions").string ();
	name.erase (0, name.find_first_not_of (" \t"));
	name.erase (name.find_last_not_of (" \t") + 1);
	if (name.empty ()) { err = "A mission needs a name."; return false; }
	if (!worlds::ValidName (name, dir, err)) return false;
	std::error_code ec;
	auto low = [](std::string s) { for (char &c : s) c = (char)tolower ((unsigned char)c); return s; };
	for (const auto &e : fs::directory_iterator (dir, ec))
		if (low (e.path ().filename ().string ()) == low (name + ".scn")) { err = "There is already a mission called " + e.path ().stem ().string () + "."; return false; }
	fs::create_directories (dir, ec);
	if (ec) { err = "Cannot make the folder " + dir + ": " + ec.message (); return false; }
	std::string text (about);
	for (const char *w : { "BEGIN_", "END_" }) // (no section of the file begins or ends in it)
		for (size_t p = 0; (p = text.find (w, p)) != std::string::npos;) text[p + strlen (w) - 1] = ' ';
	const std::string path = Absolute ((fs::path (dir) / (name + ".scn")).string ());
	savingMission = true;
	const bool ok = SaveScenario (path.c_str (), text.c_str (), 0);
	savingMission = false;
	if (!ok) { err = "Cannot write " + path + "."; return false; }
	if (worldShell) worldShell->KeepPicture (path);
	LOGOUT ("Mission %s: saved %s", name.c_str (), path.c_str ());
	return true;
}

std::string Orbiter::WorldFromMission (const std::string &scn, const std::string &title, std::string &err)
{
	if (!worlds::CheckSave (scn, err)) { err = "This mission cannot be opened as a world."; return ""; }
	std::ifstream f (scn, std::ios::binary);
	std::ostringstream text;
	text << f.rdbuf ();
	const std::string root = worlds::Root ();
	worlds::WorldInfo w;
	if (!worlds::Create (root, worlds::NameFrom (root, title), "mission", worlds::StartText (text.str ()), w, err)) return "";
	const fs::path saves = fs::path (w.dir) / "Saves";
	std::error_code ec;
	fs::copy_file (playerui::SavePicture (scn), (saves / "start.jpg").string (), ec);
	LOGOUT ("World %s: made of the mission %s", w.name.c_str (), scn.c_str ());
	return Absolute ((saves / "start.scn").string ());
}
