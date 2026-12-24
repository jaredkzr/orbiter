// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "MissionsWindow.h"
#include "Orbiter.h"
#include "Config.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

static std::string Lower (std::string s)
{
	for (char &c : s) c = (char)tolower ((unsigned char)c);
	return s;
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
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator (dir, fs::directory_options::follow_directory_symlink, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
		if (it->path ().extension () != ".scn") continue;
		std::string rel = it->path ().generic_string ().substr (dir.size ());
		rel.resize (rel.size () - 4);
		if (!Hidden (rel)) list.push_back (rel);
	}
	std::sort (list.begin (), list.end (), [](const std::string &a, const std::string &b) {
		bool ra = a.find ('/') == std::string::npos, rb = b.find ('/') == std::string::npos; // (single files last)
		return ra != rb ? rb : Lower (a) < Lower (b);
	});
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
	bool open = true;
	for (const std::string &s : list) {
		if (!flt.empty () && Lower (s).find (flt) == std::string::npos) continue;
		const size_t sl = s.find_last_of ('/');
		const std::string fo = sl == std::string::npos ? "Single flights" : s.substr (0, sl), name = s.substr (sl == std::string::npos ? 0 : sl + 1);
		if (fo != folder) {
			folder = fo;
			open = ImGui::CollapsingHeader ((fo + (flt.empty () ? "" : "##f")).c_str (), flt.empty () ? 0 : ImGuiTreeNodeFlags_DefaultOpen);
		}
		if (!open) continue;
		bool act = false;
		if (ui::ListRow (("##m" + s).c_str (), ICON_LC_FLAG, name.c_str (), "", s == sel, &act)) sel = s;
		if (act) res = FLY;
	}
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
		if (ui::PrimaryButton (ICON_LC_PLAY "  Open the mission", ImVec2 (ui::Px (220), bh))) res = FLY;
		uianchor::SetItem ("missions.fly");
	}
	ImGui::EndChild ();
	ImGui::End ();
	return res;
}
