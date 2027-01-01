// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "DlgKeyHelp.h"
#include "Orbiter.h"
#include "ControlsUI.h"
#include "UiTheme.h"
#include "IconsLucide.h"
#include "imgui.h"
#include "Vessel.h"
#include "Config.h"
#include "Platform.h"
#include <fstream>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

extern Orbiter *g_pOrbiter;
extern HELPCONTEXT DefHelpContext;
extern Vessel *g_focusobj;

namespace {

	const char *IconOf (const std::string &group)
	{
		static const std::pair<const char*, const char*> ICONS[] = {
			{"Attitude", ICON_LC_ROTATE_3D}, {"Fine attitude", ICON_LC_ROTATE_3D}, {"Engines", ICON_LC_FLAME}, {"Autopilots", ICON_LC_NAVIGATION},
			{"Camera", ICON_LC_CAMERA}, {"Time and flight", ICON_LC_CLOCK}, {"Cockpit and HUD", ICON_LC_GAUGE}, {"Map", ICON_LC_MAP}, {"Base builder", ICON_LC_HAMMER},
		};
		for (const auto &i : ICONS) if (group == i.first) return i.second;
		return ICON_LC_COMMAND;
	}

	std::string Lower (const char *s)
	{
		std::string r (s);
		for (auto &c : r) c = (char)tolower ((unsigned char)c);
		return r;
	}

	/// A key cap
	void Cap (ImDrawList *dl, ImVec2 p, const char *text, const char *end)
	{
		ImVec2 ts = ImGui::CalcTextSize (text, end);
		ImVec2 pad (ui::Px (6), ui::Px (2));
		dl->AddRectFilled (p, ImVec2(p.x + ts.x + 2 * pad.x, p.y + ts.y + 2 * pad.y), ui::Col32 (ui::RAISED), ui::Px (4));
		dl->AddRect (p, ImVec2(p.x + ts.x + 2 * pad.x, p.y + ts.y + 2 * pad.y), ui::Col32 (ui::LINE), ui::Px (4));
		dl->AddText (ImVec2(p.x + pad.x, p.y + pad.y), ui::Col32 (ui::TEXT), text, end);
	}

	float CapsWidth (const std::string &keys)
	{
		float w = 0, pad = ui::Px (6), gap = ui::Px (4);
		size_t a = 0;
		while (a < keys.size()) {
			size_t b = keys.find ("  ", a);
			if (b == std::string::npos) b = keys.size();
			w += ImGui::CalcTextSize (keys.c_str() + a, keys.c_str() + b).x + 2 * pad + gap;
			a = b + 2;
		}
		return w - gap;
	}

	/// The focus vessel's own keys: Config/Vessels/<class>.keys, lines
	/// "<label> | <keys>" (keys apart by two spaces; ';' a comment)
	const std::vector<std::pair<std::string,std::string>> &VesselKeys (const char *classname)
	{
		static std::string cls;
		static std::vector<std::pair<std::string,std::string>> rows;
		if (!classname) classname = "";
		if (cls == classname) return rows;
		cls = classname;
		rows.clear ();
		if (!*classname) return rows;
		std::string name = std::string ("Vessels/") + classname;
		char path[512];
		snprintf (path, sizeof (path), "%s", g_pOrbiter->Cfg()->ConfigPath (name.c_str()));
		std::string sp (path);
		if (sp.size() > 4 && sp.compare (sp.size() - 4, 4, ".cfg") == 0) sp.resize (sp.size() - 4);
		std::ifstream ifs (orbiter::platform::ResolvePath ((sp + ".keys").c_str())); // (the file's case as it is)
		std::string line;
		auto trim = [](std::string t) {
			size_t a = t.find_first_not_of (" \t\r"), b = t.find_last_not_of (" \t\r");
			return a == std::string::npos ? std::string () : t.substr (a, b - a + 1);
		};
		while (std::getline (ifs, line)) {
			size_t c = line.find (';');
			if (c != std::string::npos) line.erase (c);
			size_t bar = line.find ('|');
			if (bar == std::string::npos) continue;
			std::string label = trim (line.substr (0, bar)), keys = trim (line.substr (bar + 1));
			if (!label.empty () && !keys.empty ()) rows.push_back ({label, keys});
		}
		return rows;
	}

	/// A row: the action, and its keys as caps at the right
	void DrawRow (const char *label, const std::string &keys, float width)
	{
		const ui::Fonts &f = ui::GetFonts ();
		ImVec2 p = ImGui::GetCursorScreenPos ();
		float h = ImGui::GetTextLineHeight () + ui::Px (7);
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		dl->AddText (ImVec2(p.x, p.y + (h - ImGui::GetTextLineHeight ()) * 0.5f), ui::Col32 (ui::TEXT, 0.9f), label);
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		float x = p.x + width - CapsWidth (keys);
		float ch = ImGui::GetTextLineHeight () + ui::Px (4);
		size_t a = 0;
		while (a < keys.size()) {
			size_t b = keys.find ("  ", a);
			if (b == std::string::npos) b = keys.size();
			Cap (dl, ImVec2(x, p.y + (h - ch) * 0.5f), keys.c_str() + a, keys.c_str() + b);
			x += ImGui::CalcTextSize (keys.c_str() + a, keys.c_str() + b).x + ui::Px (12) + ui::Px (4);
			a = b + 2;
		}
		ui::PopFont ();
		ImGui::Dummy (ImVec2(width, h));
	}

}

DlgKeyHelp::DlgKeyHelp (): ImGuiDialog ("Keyboard shortcuts")
{
}

void DlgKeyHelp::Toggle ()
{
	if (active) {
		Close ();
		return;
	}
	active = true;
	openFrame = ImGui::GetFrameCount ();
	filter[0] = '\0';
}

void DlgKeyHelp::Close ()
{
	active = false;
}

void DlgKeyHelp::Display ()
{
	if (!active) return;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	const ui::Fonts &f = ui::GetFonts ();

	bool close = ui::ModalDim ("##keyhelpdim", 0.6f); // (a click outside closes the sheet)
	float w = std::min (vp->Size.x - ui::Px (80), ui::Px (1080));
	float h = std::min (vp->Size.y - ui::Px (80), ui::Px (900));
	ImGui::SetNextWindowPos (ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2(w, h), ImGuiCond_Always);
	if (ImGui::GetFrameCount () <= openFrame + 1) ImGui::SetNextWindowFocus ();
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::SetNextWindowBgAlpha (1.0f); // (opaque: the blend is linear, other windows would show)
	bool open = ImGui::Begin ("##keyhelp", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar (2);
	ui::BringToFront ();
	if (!open) {
		ImGui::End ();
		return;
	}

	// title, search, close
	ui::PushFont (f.strong, ui::SIZE_TITLE - 2.0f);
	ImGui::TextUnformatted (ICON_LC_KEYBOARD "  Keyboard shortcuts");
	ui::PopFont ();
	float right = ImGui::GetWindowContentRegionMax ().x;
	ImGui::SameLine (right - ui::Px (300));
	ImGui::SetCursorPosY (ImGui::GetCursorPosY () + ui::Px (2));
	ImGui::BeginGroup ();
	ImGui::PushItemWidth (ui::Px (300) - ImGui::GetFrameHeight () - ui::Px (8));
	ImGui::BeginChild ("##search", ImVec2(ui::Px (300) - ImGui::GetFrameHeight () - ui::Px (8), ImGui::GetFrameHeight () + ui::Px (4)), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
	if (ImGui::GetFrameCount () <= openFrame + 2) ImGui::SetKeyboardFocusHere ();
	ui::SearchField ("##filter", "Search", filter, sizeof(filter));
	ImGui::EndChild ();
	ImGui::PopItemWidth ();
	ImGui::SameLine (0, ui::Px (8));
	close |= ui::IconButton (ICON_LC_X, "Close (Esc)");
	ImGui::EndGroup ();
	ImGui::Dummy (ImVec2(0, ui::Px (6)));

	// the groups in three columns (each group whole, the shortest column next)
	std::string flt = Lower (filter);
	while (!flt.empty() && flt.back() == ' ') flt.pop_back();
	const int ncol = w > ui::Px (900) ? 3 : 2;
	ImGui::BeginChild ("##body", ImVec2(0, 0), 0);
	float gap = ui::Px (28);
	float cw = (ImGui::GetContentRegionAvail().x - gap * (ncol - 1)) / ncol;
	ImVec2 origin = ImGui::GetCursorScreenPos ();
	std::vector<float> colY (ncol, origin.y);
	int shown = 0;
	// (the focus vessel's own keys first, then those of every ship)
	struct Shown { std::string title; const char *icon; std::vector<std::pair<std::string,std::string>> rows; };
	std::vector<Shown> all;
	Vessel *v = g_focusobj && !g_focusobj->Destroyed () ? g_focusobj : nullptr;
	if (v && !g_pOrbiter->Controls ().Of (v).player) { // (a ship nobody has described: what its .keys file says)
		const auto &vk = VesselKeys (v->ClassName ());
		if (!vk.empty ()) all.push_back ({v->Name (), ICON_LC_ROCKET, vk});
	}
	for (const auto &sec : controlsui::Sheet (g_pOrbiter, v)) {
		Shown sh {sec.title, v && sec.title == v->Name () ? ICON_LC_ROCKET : IconOf (sec.title), {}};
		for (const auto &r : sec.rows) sh.rows.push_back ({r.label, controlsui::KeysOf (g_pOrbiter, r)});
		all.push_back (std::move (sh));
	}
	for (auto &g : all) {
		std::vector<std::pair<std::string, std::string>> rows;
		bool titleMatch = !flt.empty() && Lower (g.title.c_str()).find (flt) != std::string::npos;
		for (auto &r : g.rows)
			if (flt.empty() || titleMatch || Lower (r.first.c_str()).find (flt) != std::string::npos || Lower (r.second.c_str()).find (flt) != std::string::npos)
				rows.push_back (r);
		if (rows.empty()) continue;
		int c = (int)(std::min_element (colY.begin(), colY.end()) - colY.begin());
		ImGui::SetCursorScreenPos (ImVec2(origin.x + c * (cw + gap), colY[c]));
		ImGui::BeginGroup ();
		{
			// the heading: icon, spaced capitals, a line
			ImVec2 hp = ImGui::GetCursorScreenPos ();
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			ui::PushFont (f.medium, ui::SIZE_SMALL);
			float lh = ImGui::GetTextLineHeight ();
			dl->AddText (hp, ui::Col32 (ui::ACCENT), g.icon);
			std::string t;
			for (const char *p = g.title.c_str(); *p; p++) { t += (char)toupper ((unsigned char)*p); if (p[1]) t += ' '; }
			dl->AddText (ImVec2(hp.x + ui::Px (22), hp.y), ui::Col32 (ui::TEXT_DIM), t.c_str());
			ui::PopFont ();
			float ly = hp.y + lh + ui::Px (5);
			dl->AddLine (ImVec2(hp.x, ly), ImVec2(hp.x + cw, ly), ui::Col32 (ui::DIVIDER), std::max (1.0f, ui::Scale ()));
			ImGui::Dummy (ImVec2(cw, lh + ui::Px (8)));
		}
		for (auto &r : rows) DrawRow (r.first.c_str(), r.second, cw);
		ImGui::EndGroup ();
		colY[c] = ImGui::GetItemRectMax ().y + ui::Px (14);
		shown++;
	}
	if (!shown) {
		ImGui::SetCursorScreenPos (ImVec2(origin.x, origin.y + ui::Px (30)));
		ui::TextDim ("No results");
	} else {
		ImGui::SetCursorScreenPos (ImVec2(origin.x, *std::max_element (colY.begin(), colY.end())));
		ImGui::Dummy (ImVec2(0, 0));
	}
	ImGui::EndChild ();

	if (ImGui::GetFrameCount () > openFrame + 1 && ImGui::IsKeyPressed (ImGuiKey_Escape, false)) {
		if (filter[0] && ImGui::GetIO ().WantTextInput) filter[0] = '\0';
		else close = true;
	}
	ImGui::End ();
	if (close) Close ();
}
