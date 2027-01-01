// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "MissionsWindow.h"
#include "Orbiter.h"
#include "Config.h"
#include "Vessel.h"
#include "ShipList.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using playerui::Wrapped;

static std::string Lower (std::string s)
{
	for (char &c : s) c = (char)tolower ((unsigned char)c);
	return s;
}

/// a flight that plays itself (a recording in Flights, of its own name or the one it names)
static bool IsRecording (const std::string &rel, const std::string &file)
{
	std::ifstream f (file);
	std::string line, name = rel.substr (rel.find_last_of ('/') == std::string::npos ? 0 : rel.find_last_of ('/') + 1);
	while (std::getline (f, line)) {
		size_t a = line.find_first_not_of (" \t");
		if (a == std::string::npos) continue;
		if (line.compare (a, 9, "Playback ") == 0) return true;
		if (line.compare (a, 15, "END_ENVIRONMENT") == 0) break;
	}
	std::error_code ec;
	return fs::is_directory ("Flights/" + name, ec);
}

static std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
	return a == std::string::npos ? "" : s.substr (a, b - a + 1);
}

static std::vector<std::string> Split (const std::string &s, char at)
{
	std::vector<std::string> l;
	std::istringstream is (s);
	for (std::string t; std::getline (is, t, at);) if (!(t = Trim (t)).empty ()) l.push_back (t);
	return l;
}

size_t MissionsWindow::Fit (const std::vector<std::string> &what, const std::string &rel)
{
	size_t best = 0;
	for (const std::string &w : what)
		if (w.back () == '/' ? rel.compare (0, w.size (), w) == 0 : rel == w) best = std::max (best, w.size ());
	return best;
}

void MissionsWindow::Scan ()
{
	scanned = true;
	list.clear (), colls.clear (), tabs.clear (), infos.clear ();
	dir = orbiter->Cfg ()->CfgDirPrm.ScnDir;
	std::replace (dir.begin (), dir.end (), '\\', '/');
	if (!dir.empty () && dir.back () != '/') dir += '/';

	std::string cfg (orbiter->Cfg ()->CfgDirPrm.ConfigDir);
	std::replace (cfg.begin (), cfg.end (), '\\', '/');
	if (!cfg.empty () && cfg.back () != '/') cfg += '/';
	std::ifstream ifs (cfg + "Launchpad/Missions.cfg");
	std::vector<std::string> hide;
	types.clear ();
	for (const shiplist::Ship &s : shiplist::Load (cfg)) types[Lower (s.cls)] = s.title;
	for (std::string line; std::getline (ifs, line);) {
		const size_t e = line.find ('=');
		if (line.empty () || line[0] == ';' || e == std::string::npos) continue;
		const std::string key = Trim (line.substr (0, e)), val = line.substr (e + 1);
		if (key == "Hide") for (const std::string &h : Split (val, ';')) hide.push_back (h);
		const std::vector<std::string> f = Split (val, '|');
		if (key == "Name" && f.size () == 2) types[Lower (f[0])] = f[1];
		if (key != "Collection") continue;
		if (f.size () == 3) colls.push_back ({ f[0], f[1], Split (f[2], ';') });
	}
	colls.push_back ({ "More", "More missions", {} });

	std::vector<std::string> found;
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator (dir, fs::directory_options::follow_directory_symlink, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
		if (it->path ().extension () != ".scn") continue;
		std::string rel = it->path ().generic_string ().substr (dir.size ());
		rel.resize (rel.size () - 4);
		if (!Fit (hide, rel) && rel.find ("(Preview)") == std::string::npos) found.push_back (rel);
	}
	auto name = [](const std::string &rel) { return rel.substr (rel.find_last_of ('/') == std::string::npos ? 0 : rel.find_last_of ('/') + 1); };
	auto demo = [](const std::string &rel) { return rel.compare (0, 5, "Demo/") == 0; };
	// (the demo copies last, so that of two the other is kept)
	std::sort (found.begin (), found.end (), [&](const std::string &a, const std::string &b) { return demo (a) != demo (b) ? demo (b) : Lower (a) < Lower (b); });
	std::set<std::string> texts, names;
	std::map<std::string, bool> there; // (classes looked up)
	auto installed = [&](const std::string &cls) {
		auto it = there.find (cls);
		return it != there.end () ? it->second : there[cls] = Vessel::ClassExists (cls.c_str ());
	};
	for (const std::string &rel : found) {
		const std::vector<std::string> &classes = Info (rel).classes;
		if (!std::all_of (classes.begin (), classes.end (), installed)) continue; // (a ship of it is not installed)
		std::ifstream f (dir + rel + ".scn", std::ios::binary);
		std::string text ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
		if (!texts.insert (text).second) continue; // (the same file in two folders: once)
		if (!names.insert (Lower (name (rel))).second && demo (rel)) continue; // (the demo's cut of another one)
		size_t best = 0;
		int c = (int)colls.size () - 1;
		for (size_t i = 0; i < colls.size (); i++) if (size_t n = Fit (colls[i].what, rel); n > best) best = n, c = (int)i;
		std::string title = name (rel);
		if (title.compare (0, 2, "# ") == 0) title.erase (0, 2);
		list.push_back ({ rel, title, IsRecording (rel, dir + rel + ".scn"), c });
	}
	std::stable_sort (list.begin (), list.end (), [](const Mission &a, const Mission &b) { return a.coll != b.coll ? a.coll < b.coll : Lower (a.title) < Lower (b.title); });
	for (const Mission &m : list)
		if (std::find (tabs.begin (), tabs.end (), colls[m.coll].tab) == tabs.end ()) tabs.push_back (colls[m.coll].tab);
}

const PosixLaunchpad::ScenarioInfo &MissionsWindow::Info (const std::string &rel)
{
	auto it = infos.find (rel);
	return it != infos.end () ? it->second : infos[rel] = PosixLaunchpad::ReadInfo (dir + rel + ".scn");
}

/// what the mission's ship is (a class without a name: its own)
std::string MissionsWindow::Type (const PosixLaunchpad::ScenarioInfo &inf) const
{
	auto it = types.find (Lower (inf.cls));
	return it != types.end () ? it->second : inf.cls;
}

/// a mission's row: its picture, what it is, how it goes. True: chosen; open: opened (double click)
bool MissionsWindow::Row (const Mission &m, bool &open)
{
	const float rh = ui::Px (70), rw = ImGui::GetContentRegionAvail ().x;
	const ImVec2 p = ImGui::GetCursorScreenPos ();
	const bool hit = ImGui::InvisibleButton (("##m" + m.rel).c_str (), ImVec2 (rw, rh));
	open = ImGui::IsItemHovered () && ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left);
	const bool hov = ImGui::IsItemHovered () || ImGui::IsItemFocused ();
	if (!ImGui::IsItemVisible ()) return hit; // (pictures only of the ones in view)
	ui::ReportItem (m.title.c_str ());
	uianchor::SetItem (playerui::Anchor ("missions.item." + m.rel).c_str ());
	const ui::Fonts &f = ui::GetFonts ();
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const bool on = m.rel == sel;
	if (on || hov) dl->AddRectFilled (p, ImVec2 (p.x + rw, p.y + rh), on ? ui::Col32 (ui::ACCENT, 0.28f) : ui::Col32 (ui::TEXT, 0.05f), ui::Px (6));
	if (on) dl->AddRectFilled (p, ImVec2 (p.x + ui::Px (3), p.y + rh), ui::Col32 (ui::ACCENT), ui::Px (2));
	const ImVec2 next = ImGui::GetCursorScreenPos ();
	ImGui::SetCursorScreenPos (ImVec2 (p.x + ui::Px (9), p.y + ui::Px (7)));
	pics.Draw (dir + m.rel + ".jpg", ui::Px (100), ui::Px (56), ICON_LC_FLAG, ui::Px (5));
	const char *mark = m.recording ? "Watch" : colls[m.coll].tab == "Challenges" ? "Challenge" : "Fly";
	const float bw = ImGui::CalcTextSize (mark).x + ui::Px (22);
	ImGui::SetCursorScreenPos (ImVec2 (p.x + rw - bw, p.y + ui::Px (23)));
	ui::Badge (mark, on ? ui::TEXT : m.recording ? ui::TEXT_DIM : colls[m.coll].tab == "Challenges" ? ui::CAUTION : ui::ACCENT);
	ImGui::SetCursorScreenPos (next);
	ImGui::Dummy (ImVec2 (0, 0));
	const PosixLaunchpad::ScenarioInfo &inf = Info (m.rel);
	std::string sub = Type (inf);
	for (const std::string &t : { inf.situation.empty () || inf.situation == "In flight" ? inf.body : inf.situation }) if (!t.empty ()) sub += (sub.empty () ? "" : ", ") + t;
	dl->PushClipRect (p, ImVec2 (p.x + rw - bw - ui::Px (6), p.y + rh), true);
	ui::PushFont (f.medium, ui::SIZE_BODY);
	dl->AddText (ImVec2 (p.x + ui::Px (122), p.y + ui::Px (15)), ui::Col32 (ui::TEXT), m.title.c_str ());
	ui::PopFont ();
	ui::PushFont (f.body, ui::SIZE_SMALL + 0.5f);
	dl->AddText (ImVec2 (p.x + ui::Px (122), p.y + ui::Px (38)), ui::Col32 (on ? ui::TEXT : ui::TEXT_DIM), sub.c_str ());
	ui::PopFont ();
	dl->PopClipRect ();
	return hit;
}

MissionsWindow::Result MissionsWindow::Draw ()
{
	if (!scanned) Scan (), tab = std::min (tab, std::max (0, (int)tabs.size () - 1));
	Result res = NONE;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	const ui::Fonts &f = ui::GetFonts ();
	if (ui::ModalDim ("##missionsdim", 0.6f)) res = CLOSED;
	const float w = std::min (ui::Px (1320), vp->Size.x * 0.92f), h = std::min (ui::Px (820), vp->Size.y * 0.88f);
	playerui::Begin ("##missionswin", vp->Pos.x + (vp->Size.x - w) * 0.5f, vp->Pos.y + (vp->Size.y - h) * 0.5f, w, h, 1.0f);
	ui::BringToFront ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("Missions");
	ui::PopFont ();
	ImGui::SameLine (ImGui::GetContentRegionMax ().x - ImGui::GetFrameHeight ());
	if (ui::IconButton (ICON_LC_X, "Close (Esc)")) res = CLOSED;
	uianchor::SetItem ("missions.close");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	const float ch = ImGui::GetContentRegionAvail ().y;
	ImGui::BeginChild ("##mlist", ImVec2 (ui::Px (640), ch));
	std::vector<const char*> labels;
	for (const std::string &t : tabs) labels.push_back (t.c_str ());
	if (!labels.empty () && ui::Segmented ("##mtabs", labels.data (), (int)labels.size (), &tab)) filter[0] = 0, sel.clear ();
	uianchor::SetItem ("missions.tabs");
	ui::SearchField ("##mfilter", "Search", filter, sizeof (filter));
	uianchor::SetItem ("missions.search");
	ImGui::BeginChild (("##mrows" + std::to_string (tab)).c_str (), ImVec2 (0, 0));
	const std::string flt = Lower (filter);
	int coll = -1;
	std::string shown;   // (the first listed)
	bool chosen = false;
	for (const Mission &m : list) {
		if (flt.empty () ? tabs[tab] != colls[m.coll].tab : Lower (m.rel).find (flt) == std::string::npos) continue;
		if (shown.empty ()) shown = m.rel;
		if (m.coll != coll) ui::SectionHeader (colls[coll = m.coll].title.c_str ());
		bool open = false;
		if (Row (m, open)) sel = m.rel;
		if (open) sel = m.rel, res = FLY;
		chosen |= m.rel == sel;
	}
	if (!chosen) sel = shown; // (one of the listed is always chosen)
	if (coll < 0) ui::TextDim (list.empty () ? "No missions installed" : "No results");
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::EndChild ();
	ImGui::SameLine (0, ui::Px (24));
	ImGui::BeginChild ("##mdetail", ImVec2 (0, ch));
	if (!sel.empty ()) {
		if (described != sel) {
			described = sel, whole = deleting = false, error.clear ();
			desc = PosixLaunchpad::ReadDescription (dir + sel + ".scn", false);
			recording = IsRecording (sel, dir + sel + ".scn");
		}
		const float iw = ImGui::GetContentRegionAvail ().x, bh = ImGui::GetFrameHeight () * 1.5f;
		const bool mine = sel.compare (0, 12, "My missions/") == 0;
		ImGui::BeginChild ("##mtext", ImVec2 (0, -bh - ui::Px (12) - (error.empty () ? 0.0f : ImGui::GetTextLineHeightWithSpacing () * 2)));
		pics.Draw (dir + sel + ".jpg", iw, iw * 7.5f / 16, ICON_LC_FLAG, ui::Px (8));
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		ui::PushFont (f.strong, ui::SIZE_TITLE);
		ImGui::TextUnformatted (sel.substr (sel.find_last_of ('/') == std::string::npos ? 0 : sel.find_last_of ('/') + 1).c_str ());
		ui::PopFont ();
		const PosixLaunchpad::ScenarioInfo &info = Info (sel);
		std::string meta = Type (info);
		for (const std::string &m : { info.body, info.situation, info.date }) if (!m.empty ()) meta += (meta.empty () ? "" : "   ") + m;
		playerui::Wrapped (meta, ui::TEXT_DIM);
		if (recording) Wrapped ("Recorded flight", ui::ACCENT);
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		size_t shown = 0;
		for (const auto &b : desc) {
			// (a long text: its beginning, the rest asked for)
			if (!whole && shown > 0 && shown + b.text.size () > 420) {
				if (ui::SecondaryButton ("More")) whole = true;
				uianchor::SetItem ("missions.more");
				break;
			}
			if (b.type != PosixLaunchpad::TextBlock::HEADING) shown += b.text.size ();
			if (b.type == PosixLaunchpad::TextBlock::HEADING) ui::PushFont (f.strong, ui::SIZE_BODY);
			playerui::Wrapped ((b.type == PosixLaunchpad::TextBlock::ITEM ? "\xE2\x80\xA2 " : "") + b.text, ui::TEXT);
			if (b.type == PosixLaunchpad::TextBlock::HEADING) ui::PopFont ();
			ImGui::Dummy (ImVec2 (0, ui::Px (4)));
		}
		ui::ScrollFade ();
		ImGui::EndChild ();
		if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("missions.error");
		if (deleting) { // (asked first)
			ImGui::AlignTextToFramePadding ();
			ImGui::TextUnformatted ("Delete mission? This can't be undone.");
			ImGui::SameLine (ImGui::GetContentRegionMax ().x - ui::Px (288));
			if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Delete", ImVec2 (ui::Px (140), bh))) {
				std::error_code ec;
				fs::remove (dir + sel + ".scn", ec);
				if (ec) error = "Couldn't delete mission: " + ec.message ();
				else {
					pics.Release ();
					fs::remove (dir + sel + ".jpg", ec);
					sel.clear (), described.clear (), scanned = false;
				}
				deleting = false;
			}
			uianchor::SetItem ("missions.delete.ok");
			ImGui::SameLine (0, ui::Px (8));
			if (ui::PrimaryButton ("Cancel", ImVec2 (ui::Px (140), bh))) deleting = false;
			uianchor::SetItem ("missions.delete.cancel");
			ImGui::EndChild ();
			ImGui::End ();
			return res;
		}
		if (mine) {
			if (ui::SecondaryButton (ICON_LC_TRASH_2, ImVec2 (bh, bh))) deleting = true, error.clear ();
			uianchor::SetItem ("missions.delete");
			ImGui::SameLine ();
		}
		if (!recording) {
			ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - ui::Px (220 + 8 + 210));
			if (ui::SecondaryButton (ICON_LC_GLOBE "  Open as world", ImVec2 (ui::Px (210), bh))) {
				error.clear ();
				world = orbiter->WorldFromMission (dir + sel + ".scn", sel.substr (sel.find_last_of ('/') == std::string::npos ? 0 : sel.find_last_of ('/') + 1), error);
				if (!world.empty ()) res = WORLD;
			}
			uianchor::SetItem ("missions.world");
			ImGui::SameLine ();
		}
		ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - ui::Px (220));
		if (ui::PrimaryButton (recording ? ICON_LC_PLAY "  Watch" : ICON_LC_PLAY "  Fly mission", ImVec2 (ui::Px (220), bh))) res = FLY;
		uianchor::SetItem ("missions.fly");
	}
	ImGui::EndChild ();
	ImGui::End ();
	return res;
}
