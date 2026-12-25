// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldsWindow.h"
#include "WorldStart.h"
#include "Orbiter.h"
#include "Config.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;

// ---- shared bits ----------------------------------------------------------

namespace playerui {

std::string When (std::time_t t)
{
	char buf[48];
	std::tm tm = *std::localtime (&t);
	strftime (buf, sizeof (buf), "%e %b, %H:%M", &tm);
	return buf[0] == ' ' ? buf + 1 : buf;
}

/// a time as world.cfg has it ("2026-12-24 23:06", UTC), on the player's clock
static std::string When (const std::string &utc)
{
	std::tm tm {};
	if (sscanf (utc.c_str (), "%d-%d-%d %d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min) != 5) return utc;
	tm.tm_year -= 1900, tm.tm_mon--;
	return When (timegm (&tm));
}

const char *SaveLabel (const std::string &kind)
{
	return kind == "quick" ? "Saved by you" : kind == "autosave" ? "Autosave" : kind == "start" ? "The start" : "Save";
}

std::string SavePicture (const std::string &save)
{
	return save.size () > 4 ? save.substr (0, save.size () - 4) + ".jpg" : std::string ();
}

bool Begin (const char *id, float x, float y, float w, float h, float alpha)
{
	ImGui::SetNextWindowPos (ImVec2 (x, y));
	ImGui::SetNextWindowSize (ImVec2 (w, h));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, alpha));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2 (ui::Px (18), ui::Px (16)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
	bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | (h <= 0.0f ? ImGuiWindowFlags_AlwaysAutoResize : 0)
		| (alpha <= 0.0f ? ImGuiWindowFlags_NoBackground : 0));
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	return r;
}

float Spaced (const char *text, float spacing, ImU32 col, float size, ImVec2 p)
{
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	ui::PushFont (ui::GetFonts ().strong, size);
	float x = p.x;
	for (const char *c = text; *c; c++) {
		char ch[2] = { *c, 0 };
		dl->AddText (ImVec2 (x, p.y), col, ch);
		x += ImGui::CalcTextSize (ch).x + spacing;
	}
	ui::PopFont ();
	return x - spacing - p.x;
}

void Wrapped (const std::string &s, int c)
{
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col ((ui::Colour)c));
	ImGui::PushTextWrapPos (0.0f);
	ImGui::TextUnformatted (s.c_str ());
	ImGui::PopTextWrapPos ();
	ImGui::PopStyleColor ();
}

void Cover (const std::string &title, const char *kicker)
{
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (vp->Pos);
	ImGui::SetNextWindowSize (vp->Size);
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::BACKDROP, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar (ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::Begin ("##cover", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	ui::BringToFront ();
	const float m = ui::Px (56), y = vp->Pos.y + vp->Size.y - m;
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	Spaced (kicker, ui::Px (3), ui::Col32 (ui::ACCENT), ui::SIZE_SMALL, ImVec2 (vp->Pos.x + m, y - ui::Px (72)));
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_DISPLAY);
	dl->AddText (ImVec2 (vp->Pos.x + m, y - ui::Px (48)), ui::Col32 (ui::TEXT), title.c_str ());
	ui::PopFont ();
	dl->AddRectFilled (ImVec2 (vp->Pos.x + m, y + ui::Px (6)), ImVec2 (vp->Pos.x + m + ui::Px (72), y + ui::Px (9)), ui::Col32 (ui::ACCENT), ui::Px (2));
	ImGui::End ();
}

} // namespace playerui

using namespace playerui;

void PictureCache::Release ()
{
	if (auto *gc = orbiter->GetGraphicsClient ())
		for (auto &p : pics) if (p.second.s) gc->clbkReleaseSurface (p.second.s);
	pics.clear ();
}

void PictureCache::Draw (const std::string &file, float w, float h, const char *icon, float rounding)
{
	auto *gc = orbiter->GetGraphicsClient ();
	Pic *p = nullptr;
	if (gc && !file.empty ()) {
		p = &pics[file];
		if (!p->s && --p->retry < 0) { // (a save's picture is written a moment after it)
			std::error_code ec;
			p->retry = 30;
			auto n = fs::file_size (file, ec);
			if (!ec && n > 0) p->s = gc->clbkLoadSurface (file.c_str (), OAPISURFACE_TEXTURE, true);
			if (p->s) gc->clbkGetSurfaceSize (p->s, &p->w, &p->h);
		}
	}
	ImVec2 p0 = ImGui::GetCursorScreenPos (), p1 (p0.x + w, p0.y + h);
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	ImTextureID id = p && p->s && p->w && p->h ? (ImTextureID)gc->clbkImGuiSurfaceTexture (p->s) : ImTextureID ();
	if (id) {
		float ia = (float)p->w / p->h, fa = w / h;
		ImVec2 a (0, 0), b (1, 1);
		if (ia > fa) a.x = (1.0f - fa / ia) * 0.5f, b.x = 1.0f - a.x;
		else a.y = (1.0f - ia / fa) * 0.5f, b.y = 1.0f - a.y;
		dl->AddImageRounded (ImTextureRef (id), p0, p1, a, b, IM_COL32_WHITE, rounding);
	} else {
		dl->AddRectFilled (p0, p1, ui::Col32 (ui::RAISED), rounding);
		ui::PushFont (ui::GetFonts ().body, h / ui::Scale () * 0.35f);
		ImVec2 is = ImGui::CalcTextSize (icon);
		dl->AddText (ImVec2 ((p0.x + p1.x - is.x) * 0.5f, (p0.y + p1.y - is.y) * 0.5f), ui::Col32 (ui::TEXT_FAINT), icon);
		ui::PopFont ();
	}
	ImGui::Dummy (ImVec2 (w, h));
}

// ---- the window -----------------------------------------------------------

namespace {

std::string Folder (const worlds::WorldInfo &w) { return fs::path (w.dir).filename ().string (); }

/// a small window over the worlds window; false: closed by a click beside it
bool BeginQuestion (const char *id, float w)
{
	bool keep = !ui::ModalDim ((std::string (id) + "dim").c_str ());
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (ImVec2 (vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.42f), 0, ImVec2 (0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2 (ui::Px (w), 0));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2 (ui::Px (24), ui::Px (20)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::BringToFront ();
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor ();
	return keep;
}

void Title (const std::string &s)
{
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_TITLE);
	ImGui::PushTextWrapPos (0.0f);
	ImGui::TextUnformatted (s.c_str ());
	ImGui::PopTextWrapPos ();
	ui::PopFont ();
}

} // namespace

WorldsWindow::WorldsWindow (Orbiter *o): orbiter (o), root (worlds::Root ()), pics (o)
{
}

bool WorldsWindow::IsOpen (const worlds::WorldInfo &w) const
{
	std::error_code ec;
	return orbiter->World ().Active () && fs::equivalent (w.dir, orbiter->World ().Dir (), ec);
}

void WorldsWindow::Show (bool make)
{
	making = make, deleting = false, ask = NO;
	note.clear (), error.clear (), selSave.clear (), sel.clear ();
	if (ships.empty ()) {
		std::string cfg (orbiter->Cfg ()->CfgDirPrm.ConfigDir);
		std::replace (cfg.begin (), cfg.end (), '\\', '/');
		while (!cfg.empty () && cfg.back () == '/') cfg.pop_back ();
		ships = shiplist::Load (cfg);
	}
	Scan ();
	if (making) snprintf (name, sizeof (name), "%s", worlds::FreeName (root, "My world").c_str ()), focusName = true;
}

void WorldsWindow::Scan ()
{
	list = worlds::List (root);
	if (!sel.empty () && !Selected ()) sel.clear ();
	if (sel.empty ()) {
		for (const auto &w : list) if (IsOpen (w)) sel = Folder (w);
		if (sel.empty () && !list.empty ()) sel = Folder (list[0]);
	}
	saves.clear (), good.clear ();
	if (const worlds::WorldInfo *w = Selected ()) saves = worlds::Saves (w->dir);
	std::string err;
	for (const worlds::SaveInfo &s : saves) good.push_back (worlds::CheckSave (s.path, err));
	if (std::none_of (saves.begin (), saves.end (), [this](const worlds::SaveInfo &s) { return s.stem == selSave; })) selSave.clear ();
}

const worlds::WorldInfo *WorldsWindow::Selected () const
{
	for (const worlds::WorldInfo &w : list) if (Folder (w) == sel) return &w;
	return nullptr;
}

bool WorldsWindow::Back ()
{
	if (ask != NO) { ask = NO; error.clear (); return true; }
	if (deleting) { deleting = false; return true; }
	if (making && !list.empty ()) { making = false; error.clear (); return true; }
	return false;
}

void WorldsWindow::Open (const std::string &save, Result &res)
{
	std::string err;
	if (!worlds::CheckSave (save, err)) { error = err + " Choose another save below."; return; }
	std::error_code ec;
	path = fs::absolute (save, ec).string ();
	res = OPEN;
}

WorldsWindow::Result WorldsWindow::Draw ()
{
	Result res = NONE;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	if (ui::ModalDim ("##worldsdim", 0.6f) && ask == NO && !deleting) res = CLOSED;
	const float w = std::min (ui::Px (1180), vp->Size.x * 0.92f), h = std::min (ui::Px (760), vp->Size.y * 0.86f);
	Begin ("##worldswin", vp->Pos.x + (vp->Size.x - w) * 0.5f, vp->Pos.y + (vp->Size.y - h) * 0.5f, w, h, 1.0f);
	ui::BringToFront ();
	const float ch = ImGui::GetContentRegionAvail ().y, lw = ui::Px (340);
	ImGui::BeginChild ("##wwlist", ImVec2 (lw, ch));
	DrawList ();
	ImGui::EndChild ();
	ImGui::SameLine (0, ui::Px (24));
	ImGui::BeginChild ("##wwdetail", ImVec2 (0, ch));
	{
		ImVec2 c = ImGui::GetCursorPos ();
		ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - ImGui::GetFrameHeight ());
		if (ui::IconButton (ICON_LC_X, "Close (Esc)")) res = CLOSED;
		uianchor::SetItem ("worlds.close");
		ImGui::SetCursorPos (c);
	}
	if (making) DrawNew (res);
	else DrawWorld (res);
	ImGui::EndChild ();
	ImGui::End ();
	if (ask != NO) DrawName ();
	if (deleting) DrawDelete (res);
	return res;
}

void WorldsWindow::DrawList ()
{
	Title ("Worlds");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	if (ui::PrimaryButton (ICON_LC_PLUS "  New world", ImVec2 (-FLT_MIN, ImGui::GetFrameHeight () * 1.4f))) {
		making = true, focusName = true;
		error.clear (), note.clear ();
		snprintf (name, sizeof (name), "%s", worlds::FreeName (root, "My world").c_str ());
	}
	uianchor::SetItem ("worlds.new");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	char rule[400], every[64] = "";
	const double min = orbiter->Cfg ()->CfgLogicPrm.WorldAutosaveMin;
	if (min > 0.0) snprintf (every, sizeof (every), "every %g minutes of flight, ", min);
	snprintf (rule, sizeof (rule), "A world saves itself: %swhen you leave a ship for the map, and before anything else opens. "
		"The last five of these are kept. \xE2\x80\x9CSave\xE2\x80\x9D (Ctrl+S) makes one that stays.", every);
	const float ruleH = ImGui::CalcTextSize (rule, nullptr, false, ImGui::GetContentRegionAvail ().x).y + ui::Px (4) + 3.0f * ImGui::GetStyle ().ItemSpacing.y;
	ImGui::BeginChild ("##wwl", ImVec2 (0, -ruleH));
	for (const worlds::WorldInfo &wi : list) {
		const std::string f = Folder (wi);
		const std::string when = When (wi.lastPlayed);
		bool hit = ui::ListRow (("##w" + f).c_str (), ICON_LC_GLOBE, wi.name.c_str (), IsOpen (wi) ? "open" : when.c_str (), f == sel && !making, nullptr,
			IsOpen (wi) ? ui::ACCENT : ui::TEXT_DIM);
		uianchor::SetItem (playerui::Anchor ("worlds.item." + f).c_str ());
		if (hit) {
			sel = f, making = false, selSave.clear (), error.clear (), note.clear ();
			Scan ();
			break; // (the list was read again)
		}
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	Wrapped (rule, ui::TEXT_DIM);
}

void WorldsWindow::DrawWorld (Result &res)
{
	const worlds::WorldInfo *wi = Selected ();
	if (!wi) { Title ("No worlds yet"); ui::TextDim ("Make one with New world."); return; }
	const bool open = IsOpen (*wi);
	int si = -1;
	for (size_t i = 0; i < saves.size (); i++) if (saves[i].stem == selSave) si = (int)i;
	for (size_t i = 0; i < saves.size () && si < 0; i++) if (good[i]) si = (int)i;
	if (si < 0 && !saves.empty ()) si = 0;
	const worlds::SaveInfo *save = si >= 0 ? &saves[si] : nullptr;

	Title (wi->name);
	ui::TextDim ("%sMade %s, last played %s", open ? "Open now. " : "", When (wi->created).c_str (), When (wi->lastPlayed).c_str ());
	ImGui::Dummy (ImVec2 (0, ui::Px (8)));
	const float iw = ui::Px (320), bh = ImGui::GetFrameHeight () * 1.35f;
	ImVec2 top = ImGui::GetCursorPos ();
	pics.Draw (save ? SavePicture (save->path) : "", iw, iw * 9 / 16, ICON_LC_GLOBE, ui::Px (8));
	const float bottom = ImGui::GetCursorPosY ();
	ImGui::SetCursorPos (ImVec2 (top.x + iw + ui::Px (18), top.y));
	ImGui::BeginGroup ();
	const float gap = ImGui::GetStyle ().ItemSpacing.x, full = ImGui::GetContentRegionAvail ().x, half = (full - gap) * 0.5f;
	bool rescan = false;
	ImGui::BeginDisabled (!save || !good[si]);
	std::string lbl = std::string (ICON_LC_PLAY) + (open ? "  Go back to this save" : si == 0 ? "  Open" : "  Open this save");
	if (ui::PrimaryButton (lbl.c_str (), ImVec2 (full, bh * 1.15f)) && save) Open (save->path, res);
	uianchor::SetItem ("worlds.open");
	ImGui::EndDisabled ();
	if (open) {
		if (ui::SecondaryButton (ICON_LC_SAVE "  Save", ImVec2 (half, bh))) {
			if (orbiter->SaveWorld ("quick").empty ()) error = "Not saved: " + orbiter->World ().SaveError ();
			else note = "Saved.", error.clear (), selSave.clear ();
			rescan = true;
		}
		uianchor::SetItem ("worlds.save");
		ImGui::SameLine ();
		if (ui::SecondaryButton (ICON_LC_SAVE "  Save as\xE2\x80\xA6", ImVec2 (half, bh))) {
			ask = SAVEAS, focusName = true, error.clear ();
			snprintf (askName, sizeof (askName), "%s", worlds::FreeName (root, wi->name).c_str ());
		}
		uianchor::SetItem ("worlds.saveas");
	}
	if (ui::SecondaryButton (ICON_LC_PENCIL "  Rename", ImVec2 (half, bh))) {
		ask = RENAME, focusName = true, error.clear ();
		snprintf (askName, sizeof (askName), "%s", wi->name.c_str ());
	}
	uianchor::SetItem ("worlds.rename");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_COPY "  Duplicate", ImVec2 (half, bh))) {
		ask = DUPLICATE, focusName = true, error.clear ();
		snprintf (askName, sizeof (askName), "%s", worlds::FreeName (root, wi->name).c_str ());
	}
	uianchor::SetItem ("worlds.duplicate");
	if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Delete\xE2\x80\xA6", ImVec2 (half, bh))) deleting = true, error.clear ();
	uianchor::SetItem ("worlds.delete");
	ImGui::EndGroup ();
	ImGui::SetCursorPosY (std::max (bottom, ImGui::GetCursorPosY ()) + ui::Px (8));
	if (!error.empty () && ask == NO) Wrapped (error, ui::WARNING), uianchor::SetItem ("worlds.error");
	else if (!note.empty ()) Wrapped (note, ui::SUCCESS), uianchor::SetItem ("worlds.note");

	ui::SectionHeader ("Saves");
	ImGui::BeginChild ("##wwsaves", ImVec2 (0, 0));
	for (size_t i = 0; i < saves.size (); i++) {
		const worlds::SaveInfo &s = saves[i];
		std::string label = std::string (SaveLabel (s.kind)) + (good[i] ? "" : "  (damaged)");
		bool act = false;
		if (ui::ListRow (("##s" + s.stem).c_str (), !good[i] ? ICON_LC_TRIANGLE_ALERT : s.kind == "quick" ? ICON_LC_SAVE : ICON_LC_HISTORY, label.c_str (),
				When (s.when).c_str (), si == (int)i, &act, good[i] ? ui::TEXT_DIM : ui::CAUTION)) selSave = s.stem, error.clear ();
		uianchor::SetItem (playerui::Anchor ("worlds.save." + s.stem).c_str ());
		if (act && good[i]) Open (s.path, res);
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
	if (rescan) Scan ();
}

void WorldsWindow::DrawNew (Result &res)
{
	const std::vector<worldstart::Place> &places = worldstart::Places ();
	Title ("New world");
	ui::TextDim ("Its time, ships and bases go on from here. You can go anywhere later.");
	ImGui::Dummy (ImVec2 (0, ui::Px (8)));
	ui::TextDim ("Name");
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (focusName) ImGui::SetKeyboardFocusHere (), focusName = false;
	bool enter = ImGui::InputText ("##wwname", name, sizeof (name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
	uianchor::SetItem ("worlds.new.name");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));

	const float footer = ImGui::GetFrameHeight () * 1.5f + ui::Px (44), colw = (ImGui::GetContentRegionAvail ().x - ui::Px (20)) * 0.5f;
	ImGui::BeginChild ("##wwplace", ImVec2 (colw, -footer));
	ui::SectionHeader ("Where it begins");
	for (int i = 0; i < (int)places.size (); i++) {
		if (ui::ListRow (("##p" + places[i].id).c_str (), places[i].where & shiplist::ORBIT ? ICON_LC_ORBIT : ICON_LC_MAP_PIN, places[i].title.c_str (),
				places[i].line.c_str (), place == i)) place = i;
		uianchor::SetItem (playerui::Anchor ("worlds.new.place." + places[i].id).c_str ());
	}
	ImGui::EndChild ();
	ImGui::SameLine (0, ui::Px (20));
	ImGui::BeginChild ("##wwship", ImVec2 (0, -footer));
	ui::SectionHeader ("Your first ship");
	auto fits = [&](const shiplist::Ship &s) { return (s.where & places[place].where) != 0; };
	if (ship >= (int)ships.size () || !fits (ships[ship]))
		for (ship = 0; ship < (int)ships.size () && !fits (ships[ship]);) ship++;
	for (int i = 0; i < (int)ships.size (); i++) {
		if (!fits (ships[i])) continue;
		if (ui::ListRow (("##k" + ships[i].cls).c_str (), ICON_LC_ROCKET, ships[i].title.c_str (), "", ship == i)) ship = i;
		if (ImGui::IsItemHovered (ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip ("%s", ships[i].line.c_str ());
		uianchor::SetItem (playerui::Anchor ("worlds.new.ship." + ships[i].cls).c_str ());
	}
	ui::ScrollFade ();
	ImGui::EndChild ();

	if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("worlds.new.error");
	const float bh = ImGui::GetFrameHeight () * 1.4f, bw = ui::Px (190);
	const int nb = list.empty () ? 1 : 2;
	ImGui::SetCursorPos (ImVec2 (ImGui::GetContentRegionMax ().x - bw * nb - (nb - 1) * ImGui::GetStyle ().ItemSpacing.x, ImGui::GetContentRegionMax ().y - bh));
	if (nb == 2) {
		if (ui::SecondaryButton ("Cancel", ImVec2 (bw, bh))) making = false, error.clear ();
		uianchor::SetItem ("worlds.new.cancel");
		ImGui::SameLine ();
	}
	ImGui::BeginDisabled (ship >= (int)ships.size ());
	if ((ui::PrimaryButton (ICON_LC_PLUS "  Make this world", ImVec2 (bw, bh)) || enter) && ship < (int)ships.size ()) {
		const double now = (double)std::time (nullptr) / 86400.0 + 40587.0; // (today: the clock as MJD)
		worlds::WorldInfo made;
		error.clear ();
		if (worlds::Create (root, name, "fresh", worldstart::Text (places[place], ships[ship].cls, worldstart::ShipName (ships[ship].prefix, {}),
				worldstart::DayTime (places[place], now), ships[ship].ground), made, error))
			Open ((fs::path (made.dir) / "Saves" / "start.scn").string (), res);
	}
	uianchor::SetItem ("worlds.new.create");
	ImGui::EndDisabled ();
}

void WorldsWindow::DrawName ()
{
	const worlds::WorldInfo *wi = Selected ();
	if (!wi) { ask = NO; return; }
	const Ask what = ask;
	if (!BeginQuestion ("##wwask", 520)) ask = NO;
	Title (what == RENAME ? "Rename " + wi->name : what == DUPLICATE ? "Duplicate " + wi->name : "Save as a new world");
	Wrapped (what == RENAME ? "Its saves stay with it." : what == DUPLICATE ? "A copy with all its saves. From here on the two go their own ways."
		: "The new world starts from this moment, and you go on in it. This one stays as it is.", ui::TEXT_DIM);
	ImGui::Dummy (ImVec2 (0, ui::Px (8)));
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (focusName) ImGui::SetKeyboardFocusHere (), focusName = false;
	bool ok = ImGui::InputText ("##wwaskname", askName, sizeof (askName), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
	uianchor::SetItem ("worlds.ask.name");
	if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("worlds.ask.error");
	ImGui::Dummy (ImVec2 (0, ui::Px (10)));
	const float bw = ui::Px (150), bh = ImGui::GetFrameHeight () * 1.35f;
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - 2 * bw - ImGui::GetStyle ().ItemSpacing.x);
	if (ui::SecondaryButton ("Cancel", ImVec2 (bw, bh))) ask = NO, error.clear ();
	uianchor::SetItem ("worlds.ask.cancel");
	ImGui::SameLine ();
	ok |= ui::PrimaryButton (what == RENAME ? "Rename" : what == DUPLICATE ? "Duplicate" : "Save as", ImVec2 (bw, bh));
	uianchor::SetItem ("worlds.ask.ok");
	if (ok && ask != NO) {
		const std::string from = Folder (*wi);
		worlds::WorldInfo made;
		error.clear ();
		bool done = what == SAVEAS ? orbiter->SaveWorldAs (askName, error)
			: what == DUPLICATE ? worlds::Duplicate (root, from, askName, made, error)
			: IsOpen (*wi) ? orbiter->RenameWorld (askName, error) : worlds::Rename (root, from, askName, error);
		if (done) {
			note = what == SAVEAS ? "Saved as a new world. You are in it now." : what == RENAME ? "Renamed." : "Duplicated.";
			std::string n (askName);
			n.erase (0, n.find_first_not_of (" \t"));
			n.erase (n.find_last_not_of (" \t") + 1);
			sel = n, selSave.clear (), ask = NO;
			pics.Release ();
			Scan ();
		}
	}
	ImGui::End ();
}

void WorldsWindow::DrawDelete (Result &res)
{
	const worlds::WorldInfo *wi = Selected ();
	if (!wi) { deleting = false; return; }
	const bool open = IsOpen (*wi);
	if (!BeginQuestion ("##wwdel", 520)) deleting = false;
	Title ("Delete " + wi->name + "?");
	char n[200];
	snprintf (n, sizeof (n), "The world, its ships and bases and its %d save%s are removed for good.%s", (int)saves.size (), saves.size () == 1 ? "" : "s",
		open ? " You are in it now: another world opens." : "");
	Wrapped (n, ui::TEXT_DIM);
	if (!error.empty ()) Wrapped (error, ui::WARNING);
	ImGui::Dummy (ImVec2 (0, ui::Px (10)));
	const float bw = ui::Px (150), bh = ImGui::GetFrameHeight () * 1.35f;
	ImGui::SetCursorPosX (ImGui::GetContentRegionMax ().x - 2 * bw - ImGui::GetStyle ().ItemSpacing.x);
	if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Delete", ImVec2 (bw, bh))) {
		if (open) deleting = false, res = LEAVE;
		else if (worlds::Remove (root, Folder (*wi), error)) {
			deleting = false, note = "Deleted.", error.clear ();
			pics.Release ();
			Scan ();
			if (list.empty ()) making = true;
		}
	}
	uianchor::SetItem ("worlds.delete.ok");
	ImGui::SameLine ();
	if (ui::PrimaryButton ("Keep it", ImVec2 (bw, bh))) deleting = false;
	uianchor::SetItem ("worlds.delete.cancel");
	ImGui::End ();
}
