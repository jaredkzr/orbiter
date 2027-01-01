// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [edit] The map's clock (WorldShell.h): the world's time held, running on at
// any speed while the map is open, or set to another date

#include "WorldShell.h"
#include "Orbiter.h"
#include "Psys.h"
#include "Astro.h"
#include "Log.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <ctime>

using playerui::Big;
using playerui::Capital;
using playerui::Title;
using playerui::Wrapped;

extern TimeData td;

namespace {
const double WARP_MOST = 1e5; // (Orbiter's own limit)
const char *const MONTHS[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

int DaysIn (int month, int year) // (month from 1)
{
	static const int n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
	return month == 2 && leap ? 29 : n[month - 1];
}
}

// ---- running --------------------------------------------------------------

void WorldShell::RunTime (bool r)
{
	if (r == running) return;
	if (r) {
		if (!on || cover || !boarding.empty ()) return;
		if (!edit.ship.empty ()) EndEdit (); // (a ship is changed while it stands still)
		undo.clear (), editSaved = false;    // (what comes next is a new visit: saved before its first change)
		running = true;
		if (!settle) orbiter->Pause (false), orbiter->SetWarpFactor (warp, true);
		return;
	}
	running = false;
	orbiter->SetWarpFactor (1.0, true); // (the few steps run after a change are of the usual length)
	if (!settle) orbiter->Pause (true);
}

void WorldShell::Warp (double w)
{
	warp = std::clamp (w, 1.0, WARP_MOST);
	if (!running || settle) return;
	orbiter->SetWarpFactor (warp); // (slower while something flies in the air)
	warp = std::max (1.0, td.Warp ());
}

/// once a frame: the time stands, runs, or runs for a few steps for what has just been put
void WorldShell::StepTime ()
{
	if (settle > 0) {
		if (!orbiter->IsRunning ()) orbiter->Pause (false);
		if (--settle == 0) {
			if (running) orbiter->SetWarpFactor (warp, true);
			else orbiter->Pause (true);
		}
	} else if (running) {
		if (!orbiter->IsRunning ()) orbiter->Pause (false);
		warp = std::max (1.0, td.Warp ()); // (the simulation may have slowed down)
		orbiter->World ().SetChanged ();
	}
}

void WorldShell::DrawClock (float y, float h)
{
	char date[64], speed[32];
	struct tm t = *mjddate (td.MJD1);
	t.tm_mon--; // (mjddate counts the months from 1)
	strftime (date, sizeof (date), "%d %b %Y  %H:%M UTC", &t);
	if (warp < 999.5) snprintf (speed, sizeof (speed), "%.0fx", warp);
	else snprintf (speed, sizeof (speed), "%.0f,000x", warp * 1e-3);
	const ui::Fonts &f = ui::GetFonts ();
	ui::PushFont (f.mono, ui::SIZE_BODY + 1.0f);
	const float dw = ImGui::CalcTextSize (date).x + ui::Px (28), sw = ImGui::CalcTextSize ("100,000x").x, ib = ImGui::GetFrameHeight (), gap = ui::Px (6);
	float x = W * 0.5f - (dw + 3 * ib + sw + 4 * gap) * 0.5f;
	ImGui::SetCursorScreenPos (ImVec2 (x, y));
	if (ui::SecondaryButton (date, ImVec2 (dw, h))) {
		if (page == MAP && card == DATE) card = CONTINUE;
		else OpenDate ();
	}
	ui::PopFont ();
	uianchor::SetItem ("shell.date");
	x += dw + gap;
	const float by = y + (h - ib) * 0.5f;
	ImGui::SetCursorScreenPos (ImVec2 (x, by));
	if (ui::IconButton (running ? ICON_LC_PAUSE : ICON_LC_PLAY, running ? "Pause" : "Let the time run", !running)) RunTime (!running);
	uianchor::SetItem ("shell.time.run");
	x += ib + gap;
	ImGui::SetCursorScreenPos (ImVec2 (x, by));
	ImGui::BeginDisabled (warp <= 1.0);
	if (ui::IconButton (ICON_LC_CHEVRONS_LEFT, "Slower")) Warp (std::pow (10.0, std::ceil (std::log10 (warp) - 1e-6) - 1.0));
	ImGui::EndDisabled ();
	uianchor::SetItem ("shell.time.slower");
	x += ib + gap;
	ui::PushFont (f.mono, ui::SIZE_BODY + 1.0f);
	const ImVec2 ts = ImGui::CalcTextSize (speed);
	ImGui::GetWindowDrawList ()->AddText (ImVec2 (x + (sw - ts.x) * 0.5f, y + (h - ts.y) * 0.5f), ui::Col32 (running ? ui::ACCENT : ui::TEXT_DIM), speed);
	ui::PopFont ();
	x += sw + gap;
	ImGui::SetCursorScreenPos (ImVec2 (x, by));
	ImGui::BeginDisabled (warp >= WARP_MOST);
	if (ui::IconButton (ICON_LC_CHEVRONS_RIGHT, "Faster")) Warp (std::pow (10.0, std::floor (std::log10 (warp) + 1e-6) + 1.0));
	ImGui::EndDisabled ();
	uianchor::SetItem ("shell.time.faster");
	const float end = ImGui::GetItemRectMax ().x;
	if (!running) {
		ImGui::SetCursorScreenPos (ImVec2 (end + ui::Px (12), y + ui::Px (9)));
		ui::Badge ("Paused", ui::CAUTION);
	}
}

// ---- another date ---------------------------------------------------------

void WorldShell::OpenDate ()
{
	RunTime (false);
	if (!edit.ship.empty ()) EndEdit ();
	page = MAP, card = DATE;
	site = Site (), ship.clear (), error.clear ();
	ReadDate (td.MJD1);
}

void WorldShell::ReadDate (double mjd)
{
	const struct tm t = *mjddate (mjd);
	when.day = t.tm_mday, when.month = t.tm_mon - 1, when.year = t.tm_year + 1900, when.hour = t.tm_hour, when.minute = t.tm_min;
}

void WorldShell::DrawDate ()
{
	Title ("Date");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	EditField ("Day", "##dday", "shell.date.day", &when.day, "%.0f", 1, 31);
	ImGui::AlignTextToFramePadding ();
	ImGui::TextUnformatted ("Month");
	ImGui::SameLine (ui::Px (140));
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ui::BeginCombo ("##dmonth", MONTHS[when.month])) {
		for (int i = 0; i < 12; i++) {
			if (ImGui::Selectable (MONTHS[i], i == when.month)) when.month = i, error.clear ();
			uianchor::SetItem (("shell.date.month." + std::to_string (i + 1)).c_str ());
		}
		ImGui::EndCombo ();
	}
	uianchor::SetItem ("shell.date.month");
	EditField ("Year", "##dyear", "shell.date.year", &when.year, "%.0f", 1600, 2999);
	EditField ("Hour (UTC)", "##dhour", "shell.date.hour", &when.hour, "%.0f", 0, 23);
	EditField ("Minute", "##dmin", "shell.date.minute", &when.minute, "%.0f", 0, 59);
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	if (ui::SecondaryButton ("Today", ImVec2 (ui::Px (110), 0))) ReadDate (40587.0 + time (nullptr) / 86400.0), error.clear ();
	uianchor::SetItem ("shell.date.today");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	const bool go = Big (ICON_LC_CALENDAR_CLOCK "   Go to this date") || primary;
	uianchor::SetItem ("shell.date.go");
	if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("shell.date.error");
	if (!go) return;
	const int year = (int)std::lround (when.year);
	if (when.day > DaysIn (when.month + 1, year)) {
		error = std::string (MONTHS[when.month]) + " has " + std::to_string (DaysIn (when.month + 1, year)) + " days.";
		return;
	}
	struct tm t {};
	t.tm_mday = (int)std::lround (when.day), t.tm_mon = when.month + 1, t.tm_year = year - 1900, t.tm_hour = (int)std::lround (when.hour), t.tm_min = (int)std::lround (when.minute);
	ToDate (date2mjd (&t) + 0.5 / 86400.0); // (half a second in: read back as the same minute)
}

/// The world at another date: saved as it is, its ships carried there, saved
/// again and opened from that save. (Everything that counts time - the ships'
/// modules, trails, the recorder - starts anew, also for a date before)
void WorldShell::ToDate (double mjd)
{
	const std::string no = shipedit::DateRefusal ();
	if (!no.empty ()) { error = Capital (no) + "."; return; }
	if (orbiter->SaveWorld ("change").empty ()) {
		error = "Nothing changed, the world could not be saved: " + orbiter->World ().SaveError ();
		return;
	}
	const double was = td.MJD1;
	shipedit::ToDate (mjd);
	const std::string save = orbiter->SaveWorld ("autosave");
	if (save.empty ()) {
		error = "The world could not be saved: " + orbiter->World ().SaveError ();
		shipedit::ToDate (was);
		return;
	}
	LOGOUT ("World map: from MJD %.5f to %.5f", was, mjd);
	Leave (save);
}
