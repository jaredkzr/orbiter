// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flightlog] Creator mode: the test-flight card (design 5, 5.2; mockup
// 06_test_flight.png without its pace marks): top right in a flight from
// the hangar, movable and collapsible. The goals as they are met or
// broken, a bar per stage with its fuel left (delta-v, or burn time for
// boosters), the next sequence step and its key, Start over and Back to
// the hangar. It never keeps the keyboard: a click on it hands the focus
// back, so Space still runs the sequence.
// =======================================================================

#include "FlightCard.h"
#include "FlightLog.h"
#include "FlightGoals.h"
#include "Creator.h"
#include "Orbiter.h"
#include "DlgMgr.h"
#include "DlgFlightMenu.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "VesselAPI.h" // [impl16] (the heading and pitch)
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

extern Orbiter *g_pOrbiter;

namespace creator {
namespace flightlog {

namespace {

class CardDlg : public ImGuiDialog {
public:
	CardDlg (): ImGuiDialog ("Test flight") { active = true; }
	void OnDraw () override {}
	void Display () override;
};

std::unique_ptr<CardDlg> &Card () { static std::unique_ptr<CardDlg> c; return c; }
bool collapsed = false;      // (kept from flight to flight)
ImVec2 placed (-1, -1);      // where the player moved it (-1: top right)

void RightText (const char *s, ui::Colour c, float right)
{
	float w = ImGui::CalcTextSize (s).x;
	ImGui::SameLine (std::max (ImGui::GetCursorPosX (), right - w));
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
	ImGui::TextUnformatted (s);
	ImGui::PopStyleColor ();
}

void CardDlg::Display ()
{
	// (not over the flight menu: it dims the view and has its own way back)
	if (DlgFlightMenu *m = g_pOrbiter->DlgMgr ()->EntryExists<DlgFlightMenu> ()) if (m->IsActive ()) return;
	const Live &L = Current ();
	const ui::Fonts &f = ui::GetFonts ();
	ImVec2 ds = ImGui::GetIO ().DisplaySize;
	float w = ui::Px (380);
	if (placed.x < 0) ImGui::SetNextWindowPos (ImVec2(ds.x - w - ui::Px (16), ui::Px (150)), ImGuiCond_Always);
	else ImGui::SetNextWindowPos (placed, ImGuiCond_Appearing);
	ImGui::SetNextWindowSizeConstraints (ImVec2(w, 0), ImVec2(w, FLT_MAX));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 0.92f));
	ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
	bool open = ImGui::Begin ("##testflight", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor (2);
	if (!open) { ImGui::End (); return; }
	ImVec2 pos = ImGui::GetWindowPos ();
	if (ImGui::IsWindowHovered () && ImGui::IsMouseDragging (ImGuiMouseButton_Left)) placed = pos; // (moved by the player)
	uianchor::Set ("flightcard", pos.x + w * 0.5f, pos.y + ui::Px (20));
	float right = ImGui::GetContentRegionAvail ().x + ImGui::GetCursorPosX ();
	bool clicked = false;

	// the header: TEST FLIGHT n, recording, collapse
	ui::PushFont (f.medium, ui::SIZE_SMALL);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
	char hdr[64];
	snprintf (hdr, sizeof(hdr), ICON_LC_FLASK_CONICAL "  TEST FLIGHT %d", L.number);
	ImGui::TextUnformatted (hdr);
	ImGui::PopStyleColor ();
	ImGui::SameLine ();
	const char *rec = "Recording";
	float rw = ImGui::CalcTextSize (rec).x;
	float cb = ImGui::GetFrameHeight ();
	float rx = right - cb - ui::Px (8) - rw;
	ImGui::SameLine (rx);
	ImVec2 dp = ImGui::GetCursorScreenPos ();
	ImGui::GetWindowDrawList ()->AddCircleFilled (ImVec2(dp.x - ui::Px (10), dp.y + ImGui::GetFontSize () * 0.5f + ui::Px (1)), ui::Px (4), ui::Col32 (ui::WARNING));
	ImGui::TextUnformatted (rec);
	ui::PopFont ();
	ImGui::SameLine (right - cb);
	ImGui::SetCursorPosY (ImGui::GetCursorPosY () - ui::Px (4));
	if (ui::IconButton (collapsed ? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_UP, collapsed ? "Show the card" : "Fold the card")) { collapsed = !collapsed; clicked = true; }
	uianchor::SetItem ("flightcard.fold");
	ui::PushFont (f.strong, ui::SIZE_LARGE);
	ImGui::TextUnformatted (L.title.c_str ());
	ui::PopFont ();
	if (L.fromRestart) ui::TextDim (ICON_LC_HISTORY "  From a restart point: %s", L.fromWhat.c_str ());
	if (VESSEL *fv = oapiGetFocusInterface ()) { // [impl16] where the nose points: heading (from north, east 090) and pitch above the horizon
		const double D = 180.0 / 3.14159265358979;
		double hd = std::fmod (fv->GetYaw () * D + 360.0, 360.0), pt = fv->GetPitch () * D;
		char hp[96];
		snprintf (hp, sizeof (hp), "Heading %03.0f   Pitch %+.0f", hd, pt);
		ui::PushFont (f.mono, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (hp);
		ImGui::PopStyleColor ();
		ui::PopFont ();
		uianchor::SetItem ("flightcard.attitude");
	}

	if (!collapsed) {
		// the goals
		if (!L.goals.empty ()) {
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
			ui::SectionHeader ("Goals");
			for (const auto &g : L.goals) {
				const char *icon = ICON_LC_CIRCLE;
				ui::Colour c = ui::TEXT_DIM;
				if (g.status == goals::MET) icon = ICON_LC_CIRCLE_CHECK, c = ui::SUCCESS;
				else if (g.status == goals::FAILED) icon = ICON_LC_CIRCLE_X, c = ui::WARNING;
				else if (g.status == goals::HOLDING) icon = ICON_LC_CIRCLE_CHECK, c = ui::SUCCESS;
				ui::PushFont (f.medium, ui::SIZE_BODY - 1);
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c, g.status == goals::HOLDING ? 0.55f : 1.0f));
				ImGui::TextUnformatted (icon);
				ImGui::PopStyleColor ();
				ImGui::SameLine (0, ui::Px (8));
				// (a long goal shortened to leave room for its value)
				ui::PushFont (f.mono, ui::SIZE_SMALL);
				float vw = ImGui::CalcTextSize (g.value.c_str ()).x + ui::Px (10);
				ui::PopFont ();
				std::string text = g.text;
				float room = right - ImGui::GetCursorPosX () - vw;
				if (ImGui::CalcTextSize (text.c_str ()).x > room) {
					while (!text.empty () && ImGui::CalcTextSize ((text + "\xE2\x80\xA6").c_str ()).x > room) {
						size_t n = text.size (); // (a whole UTF-8 character off the end)
						do n--; while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80);
						text.resize (n);
					}
					text += "\xE2\x80\xA6";
				}
				ImGui::TextUnformatted (text.c_str ());
				if (text != g.text && ImGui::IsItemHovered ()) ImGui::SetTooltip ("%s", g.text.c_str ());
				ui::PopFont ();
				ui::PushFont (f.mono, ui::SIZE_SMALL);
				RightText (g.value.c_str (), g.status == goals::FAILED ? ui::WARNING : ui::TEXT_DIM, right);
				ui::PopFont ();
			}
		}
		// a bar per stage
		if (!L.stages.empty ()) {
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
			ui::SectionHeader ("Stages");
			for (const auto &s : L.stages) {
				float a = s.gone ? 0.45f : 1.0f;
				ui::PushFont (f.medium, ui::SIZE_SMALL + 0.5f);
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT, a));
				ImGui::TextUnformatted (s.label.c_str ());
				ImGui::PopStyleColor ();
				if (s.burning && !s.gone) {
					ImGui::SameLine (0, ui::Px (8));
					ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::CAUTION));
					ImGui::TextUnformatted ("burning");
					ImGui::PopStyleColor ();
				}
				ui::PopFont ();
				ui::PushFont (f.mono, ui::SIZE_SMALL);
				RightText (s.value.c_str (), ui::TEXT_DIM, right);
				ui::PopFont ();
				ImVec2 p = ImGui::GetCursorScreenPos ();
				float bw = right - ImGui::GetCursorPosX (), bh = ui::Px (4);
				ImDrawList *dl = ImGui::GetWindowDrawList ();
				dl->AddRectFilled (p, ImVec2(p.x + bw, p.y + bh), ui::Col32 (ui::RAISED), bh * 0.5f);
				float fill = (float)std::clamp (s.fill, 0.0, 1.0);
				if (fill > 0) dl->AddRectFilled (p, ImVec2(p.x + bw * fill, p.y + bh),
					ImGui::GetColorU32 (ui::Srgb (s.rgb, a)), bh * 0.5f);
				ImGui::Dummy (ImVec2(bw, bh + ui::Px (6)));
			}
		}
		// the next step and its key
		if (L.hasSequence) {
			ImGui::Dummy (ImVec2(0, ui::Px (2)));
			if (!L.nextKey.empty () && L.next != "Sequence done") {
				ui::KeyCap (L.nextKey.c_str ());
				ImGui::SameLine (0, ui::Px (10));
			}
			ui::PushFont (f.medium, ui::SIZE_SMALL + 0.5f);
			std::string s = L.next == "Sequence done" ? L.next : "Next step: " + L.next;
			ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + (right - ImGui::GetCursorPosX ()));
			ImGui::TextUnformatted (s.c_str ());
			if (!L.nextHow.empty ()) {
				ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
				ImGui::TextUnformatted (L.nextHow.c_str ());
				ImGui::PopStyleColor ();
			}
			ImGui::PopTextWrapPos ();
			ui::PopFont ();
		}
	}
	// [impl13] actions armed, waiting for safe conditions (the parachute)
	for (const auto &a : L.armed) {
		ImGui::Dummy (ImVec2(0, ui::Px (2)));
		ui::PushFont (f.medium, ui::SIZE_SMALL + 0.5f);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::CAUTION));
		ImGui::PushTextWrapPos (right);
		ImGui::TextUnformatted ((std::string (ICON_LC_UMBRELLA "  ") + a).c_str ());
		ImGui::PopTextWrapPos ();
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	// Start over, Back to the hangar
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	float bw = (right - ImGui::GetCursorPosX () - ui::Px (10)) * 0.5f, bh = ImGui::GetFrameHeight () * 1.3f;
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (6));
	if (ui::SecondaryButton (ICON_LC_ROTATE_CCW "  Start over", ImVec2(bw, bh))) { StartOver (); clicked = true; }
	uianchor::SetItem ("flightcard.startover");
	ImGui::SameLine (0, ui::Px (10));
	if (ui::PrimaryButton (FlightFromHangar () ? ICON_LC_WAREHOUSE "  Back to the hangar" : ICON_LC_LOG_OUT "  End the flight", ImVec2(bw, bh))) { BackToHangar (); clicked = true; }
	uianchor::SetItem ("flightcard.hangar");
	ImGui::PopStyleVar ();
	ImGui::End ();
	if (clicked) ImGui::SetWindowFocus (nullptr); // (the keys stay the flight's: Space runs the sequence)
}

} // namespace

void ShowCard ()
{
	if (!g_pOrbiter || !g_pOrbiter->DlgMgr ()) return;
	if (!Card ()) Card ().reset (new CardDlg ());
	g_pOrbiter->DlgMgr ()->AddEntry (Card ().get ());
}

void HideCard ()
{
	if (!Card ()) return;
	if (g_pOrbiter && g_pOrbiter->DlgMgr ()) g_pOrbiter->DlgMgr ()->DelEntry (Card ().get ());
	Card ().reset ();
}

} // namespace flightlog
} // namespace creator
