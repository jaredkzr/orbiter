// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "MissionsWindow.h"
#include "Orbiter.h"
#include "Config.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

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

bool MissionsWindow::Hidden (const std::string &rel)
{
	static const char *folders[] = { "Tests/", "VkTest/", "Quicksave/", "Bench/", "Scratch/", "Creator/", "Custom/" };
	for (const char *f : folders) if (rel.compare (0, strlen (f), f) == 0) return true;
	return rel == "(Current state)" || rel.find ("(Preview)") != std::string::npos;
}

void MissionsWindow::Scan ()
{
	scanned = true;
	list.clear ();
	dir = orbiter->Cfg ()->CfgDirPrm.ScnDir;
	std::replace (dir.begin (), dir.end (), '\\', '/');
	if (!dir.empty () && dir.back () != '/') dir += '/';
	std::vector<std::string> found;
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator (dir, fs::directory_options::follow_directory_symlink, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
		if (it->path ().extension () != ".scn") continue;
		std::string rel = it->path ().generic_string ().substr (dir.size ());
		rel.resize (rel.size () - 4);
		if (!Hidden (rel)) found.push_back (rel);
	}
	std::sort (found.begin (), found.end (), [](const std::string &a, const std::string &b) {
		bool ra = a.find ('/') == std::string::npos, rb = b.find ('/') == std::string::npos; // (single files last)
		return ra != rb ? rb : Lower (a) < Lower (b);
	});
	// the same file in two folders: shown once, where it is not a demo
	std::map<std::string, size_t> seen; // (text -> place in the list)
	for (const std::string &rel : found) {
		std::ifstream f (dir + rel + ".scn", std::ios::binary);
		std::string text ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
		auto it = seen.find (text);
		if (it != seen.end ()) {
			if (list[it->second].rel.compare (0, 5, "Demo/") == 0) list[it->second].rel = rel;
			continue;
		}
		seen[text] = list.size ();
		list.push_back ({ rel, IsRecording (rel, dir + rel + ".scn") });
	}
	auto folder = [](const std::string &r) { size_t p = r.find_last_of ('/'); return p == std::string::npos ? std::string ("\xff") : Lower (r.substr (0, p)); };
	std::stable_sort (list.begin (), list.end (), [&](const Mission &a, const Mission &b) { return folder (a.rel) < folder (b.rel); });
}

MissionsWindow::Result MissionsWindow::Draw ()
{
	if (!scanned) Scan ();
	Result res = NONE;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	const ui::Fonts &f = ui::GetFonts ();
	if (ui::ModalDim ("##missionsdim", 0.6f)) res = CLOSED;
	const float w = std::min (ui::Px (1180), vp->Size.x * 0.92f), h = std::min (ui::Px (800), vp->Size.y * 0.88f);
	playerui::Begin ("##missionswin", vp->Pos.x + (vp->Size.x - w) * 0.5f, vp->Pos.y + (vp->Size.y - h) * 0.5f, w, h, 1.0f);
	ui::BringToFront ();
	ui::PushFont (f.strong, ui::SIZE_TITLE);
	ImGui::TextUnformatted ("Missions");
	ui::PopFont ();
	ImGui::SameLine (ImGui::GetContentRegionMax ().x - ImGui::GetFrameHeight ());
	if (ui::IconButton (ICON_LC_X, "Close (Esc)")) res = CLOSED;
	uianchor::SetItem ("missions.close");
	ui::TextDim ("Ready-made flights of their own. Your world is saved first and waits for you.");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	const float ch = ImGui::GetContentRegionAvail ().y;
	ImGui::BeginChild ("##mlist", ImVec2 (ui::Px (470), ch));
	ui::SearchField ("##mfilter", "Search missions", filter, sizeof (filter));
	uianchor::SetItem ("missions.search");
	ImGui::BeginChild ("##mrows", ImVec2 (0, 0));
	const std::string flt = Lower (filter);
	std::string folder;
	bool open = true, any = false;
	for (const Mission &m : list) {
		const std::string &s = m.rel;
		if (!flt.empty () && Lower (s).find (flt) == std::string::npos) continue;
		any = true;
		const size_t sl = s.find_last_of ('/');
		const std::string fo = sl == std::string::npos ? "Single flights" : s.substr (0, sl), name = s.substr (sl == std::string::npos ? 0 : sl + 1);
		if (fo != folder) {
			folder = fo;
			ImGui::PushStyleColor (ImGuiCol_Header, ui::Col (ui::RAISED));
			open = ImGui::CollapsingHeader ((fo + (flt.empty () ? "" : "##f")).c_str (), flt.empty () ? 0 : ImGuiTreeNodeFlags_DefaultOpen);
			ImGui::PopStyleColor ();
		}
		if (!open) continue;
		bool act = false;
		if (ui::ListRow (("##m" + s).c_str (), m.recording ? ICON_LC_PLAY : ICON_LC_FLAG, name.c_str (), m.recording ? "Recording" : "", s == sel, &act)) sel = s;
		if (act) res = FLY;
	}
	if (!any) ui::TextDim (list.empty () ? "No missions are installed." : "No mission of that name.");
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::EndChild ();
	ImGui::SameLine (0, ui::Px (24));
	ImGui::BeginChild ("##mdetail", ImVec2 (0, ch));
	if (sel.empty ()) ui::TextDim ("Choose a mission on the left.");
	else {
		if (described != sel) {
			described = sel;
			desc = PosixLaunchpad::ReadDescription (dir + sel + ".scn", false);
			info = PosixLaunchpad::ReadInfo (dir + sel + ".scn");
			missing.clear ();
			for (const std::string &c : info.classes) if (!Vessel::ClassExists (c.c_str ())) missing += (missing.empty () ? "" : ", ") + c;
			recording = IsRecording (sel, dir + sel + ".scn");
		}
		const float iw = ImGui::GetContentRegionAvail ().x, bh = ImGui::GetFrameHeight () * 1.5f;
		ImGui::BeginChild ("##mtext", ImVec2 (0, -bh - ui::Px (12)));
		pics.Draw (dir + sel + ".jpg", iw, iw * 7.5f / 16, ICON_LC_FLAG, ui::Px (8));
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		ui::PushFont (f.strong, ui::SIZE_TITLE);
		ImGui::TextUnformatted (sel.substr (sel.find_last_of ('/') == std::string::npos ? 0 : sel.find_last_of ('/') + 1).c_str ());
		ui::PopFont ();
		std::string meta = info.vessel;
		for (const std::string &m : { info.body, info.situation, info.date }) if (!m.empty ()) meta += (meta.empty () ? "" : "   ") + m;
		playerui::Wrapped (meta, ui::TEXT_DIM);
		if (recording) Wrapped ("A recording: it flies by itself, and you watch.", ui::ACCENT);
		if (!missing.empty ()) Wrapped ("This mission needs a ship that is not installed: " + missing + ". Something plain would stand in for it.", ui::WARNING), uianchor::SetItem ("missions.missing");
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		for (const auto &b : desc) {
			if (b.type == PosixLaunchpad::TextBlock::HEADING) ui::PushFont (f.strong, ui::SIZE_BODY);
			playerui::Wrapped ((b.type == PosixLaunchpad::TextBlock::ITEM ? "\xE2\x80\xA2 " : "") + b.text, ui::TEXT);
			if (b.type == PosixLaunchpad::TextBlock::HEADING) ui::PopFont ();
			ImGui::Dummy (ImVec2 (0, ui::Px (4)));
		}
		ui::ScrollFade ();
		ImGui::EndChild ();
		ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - ui::Px (220));
		if (ui::PrimaryButton (recording ? ICON_LC_PLAY "  Watch" : ICON_LC_PLAY "  Fly this mission", ImVec2 (ui::Px (220), bh))) res = FLY;
		uianchor::SetItem ("missions.fly");
	}
	ImGui::EndChild ();
	ImGui::End ();
	return res;
}
