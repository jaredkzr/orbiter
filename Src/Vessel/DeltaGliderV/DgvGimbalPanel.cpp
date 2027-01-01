// The gimbal panel (DgvGimbalPanel.h).
#include "DgvGimbalPanel.h"
#include "DgvCockpit.h"
#include "DeltaGliderV.h"
#include "DgvUi.h"
#include <cstdio>

using namespace dgvui;

DgvGimbalPanel::DgvGimbalPanel (DeltaGliderV &s) : ImGuiDialog ((std::string ("Engine gimbal: ") + s.GetName ()).c_str (), {236, 226}), ship (s) {}

void DgvGimbalPanel::Display ()
{
	if (oapiGetFocusObject () != ship.GetHandle ()) return;
	// the tag belongs to the head-up display; the open panel stays, whatever the view
	const int view = ship.CockpitView ();
	const bool hud = oapiCameraInternal () && oapiGetHUDMode () != HUD_NONE && (view < 0 || view == DgvCockpit::SEAT);
	if (!open && !hud) return;
	const ImVec2 screen = ImGui::GetIO ().DisplaySize;
	const float u = screen.y / 1080;                         // (Unit () is known only in the window)
	// (the tag has a window of its own, always in its place: in the glass cockpit under the engine gauges)
	if (open) ImGui::SetNextWindowPos (ImVec2 (10 * u, 84 * u), ImGuiCond_FirstUseEver);
	else ImGui::SetNextWindowPos (ImVec2 (10 * u, (view < 0 ? 236 : 84) * u));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, open ? ImVec2 (10 * u, 8 * u) : ImVec2 (0, 0));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowMinSize, ImVec2 (8, 8));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, Colour (PAPER, open ? 0.82f : 0.55f));
	const bool draw = ImGui::Begin ((open ? Name () : Name () + " tag").c_str (), nullptr, (open ? 0 : ImGuiWindowFlags_NoSavedSettings) | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize
		| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNavFocus);
	ImGui::PopStyleColor ();
	ImGui::PopStyleVar (2);
	if (draw) {
		if (open) Panel ();
		else {
			const bool aut = ship.GimbalAuto ();
			ImGui::PushStyleColor (ImGuiCol_Button, ImVec4 (0, 0, 0, 0));
			ImGui::PushStyleColor (ImGuiCol_Text, Colour (!ship.GimbalPower () ? CAUTION : aut ? GOOD : TEXT));
			if (ImGui::Button (aut ? "GIMBAL AUTO###gimbal" : "GIMBAL MAN###gimbal")) open = true;
			ImGui::PopStyleColor (2);
			if (ImGui::IsItemHovered ()) { const char *k = oapiFunctionKey ("gimbals"); ImGui::SetTooltip (*k ? "Main engine gimbals (%s)" : "Main engine gimbals", k); }
		}
	}
	ImGui::End ();
}

// an engine's dial: the ring is the gimbal's travel, the dot where the thrust pushes the nose, the small circle where
// it would pass through the centre of mass
void DgvGimbalPanel::Dial (int engine, float size, bool manual)
{
	const float u = Unit (), r = size / 2 - 3 * u;
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const ImVec2 o = ImGui::GetCursorScreenPos (), c (o.x + size / 2, o.y + size / 2);
	const float k = r / (float)DeltaGliderV::GIMBAL_MAX;
	auto at = [&](const DeltaGliderV::Gimbal &g) { return ImVec2 (c.x + (float)g.yaw * k, c.y - (float)g.pitch * k); };
	ImGui::InvisibleButton (engine ? "Right engine" : "Left engine", ImVec2 (size, size));
	if (manual && ImGui::IsItemActive ()) {
		const ImVec2 m = ImGui::GetMousePos ();
		const DeltaGliderV::Gimbal to {(c.y - m.y) / k, (m.x - c.x) / k};
		ship.HandGimbal (engine, to);
	}
	const bool hot = manual && (ImGui::IsItemHovered () || ImGui::IsItemActive ());
	dl->AddCircleFilled (c, r, Ink (0x0A0E16, 0.8f));
	dl->AddCircle (c, r, Ink (hot ? ACCENT : FAINT), 0, 1.5f * u);
	dl->AddCircle (c, r / 3, Ink (FAINT, 0.5f), 0, u);
	dl->AddCircle (c, r * 2 / 3, Ink (FAINT, 0.5f), 0, u);
	dl->AddLine (ImVec2 (c.x - r, c.y), ImVec2 (c.x + r, c.y), Ink (FAINT, 0.5f), u);
	dl->AddLine (ImVec2 (c.x, c.y - r), ImVec2 (c.x, c.y + r), Ink (FAINT, 0.5f), u);
	dl->AddCircle (at (ship.GimbalTrue ()), 6 * u, Ink (GOOD), 0, 1.5f * u);
	if (manual) dl->AddCircle (at (ship.GimbalSet (engine)), 4 * u, Ink (ACCENT, 0.8f), 0, 1.5f * u);
	dl->AddCircleFilled (at (ship.GimbalAt (engine)), 3.2f * u, Ink (manual ? ACCENT : GOOD));
}

void DgvGimbalPanel::Panel ()
{
	const float u = Unit (), dial = 100 * u, gap = 12 * u, width = 2 * dial + gap;
	const bool aut = ship.GimbalAuto (), power = ship.GimbalPower ();
	const float x = ImGui::GetCursorPosX ();
	ImGui::AlignTextToFramePadding ();
	// (hard over at full thrust it turns fast enough within seconds to tear the wings off)
	VECTOR3 w;
	ship.GetAngularVel (w);
	const double rate = length (w) * DEG;
	if (!power) ImGui::TextColored (Colour (CAUTION), "Gimbal: no hydraulics");
	else if (!aut && rate > 30) ImGui::TextColored (Colour (rate > 90 ? WARNING : CAUTION), "Turning %.0f deg/s", rate);
	else ImGui::TextColored (Colour (DIM), "Engine gimbal");
	const float b = ImGui::GetFrameHeight ();
	ImGui::SameLine (x + width - b);
	if (ImGui::Button ("x##shut", ImVec2 (b, 0))) open = false;

	const float half = (width - 6 * u) / 2;
	auto choice = [&](const char *name, bool on) {
		if (on) { ImGui::PushStyleColor (ImGuiCol_Button, Colour (ACCENT)); ImGui::PushStyleColor (ImGuiCol_ButtonHovered, Colour (ACCENT)); ImGui::PushStyleColor (ImGuiCol_Text, Colour (0x04131F)); }
		const bool click = ImGui::Button (name, ImVec2 (half, 0));
		if (on) ImGui::PopStyleColor (3);
		return click && !on;
	};
	if (choice ("Auto", aut)) ship.SetGimbalAuto (true);
	if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The thrust passes through the centre of mass");
	ImGui::SameLine (0, 6 * u);
	if (choice ("Manual", !aut)) ship.SetGimbalAuto (false);
	if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Drag the dots: the nose is pushed towards them");

	Dial (0, dial, !aut);
	ImGui::SameLine (0, gap);
	Dial (1, dial, !aut);
	const ImVec2 o = ImGui::GetCursorScreenPos ();
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const float px = 12 * u;
	for (int i = 0; i < 2; i++) {
		char s[48];
		const DeltaGliderV::Gimbal &g = ship.GimbalAt (i);
		auto part = [](double v, const char *plus, const char *minus) { return std::fabs (v) < 0.05 ? "" : v > 0 ? plus : minus; };
		std::snprintf (s, sizeof s, "%.1f%s  %.1f%s", std::fabs (g.pitch), part (g.pitch, " up", " dn"), std::fabs (g.yaw), part (g.yaw, " R", " L"));
		const float w = ImGui::GetFont ()->CalcTextSizeA (px, FLT_MAX, 0, s).x;
		dl->AddText (ImGui::GetFont (), px, ImVec2 (o.x + i * (dial + gap) + (dial - w) / 2, o.y), Ink (TEXT), s);
	}
	ImGui::Dummy (ImVec2 (width, px + 2 * u));
	if (aut) {
		bool on = ship.Vectoring ();
		if (ImGui::Checkbox ("Thrust vectoring", &on)) ship.SetVectoring (on);
		if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The stick also steers with the main engines");
		return;
	}
	ImGui::Checkbox ("Both together", &ship.gimbalLink);
	ImGui::SameLine (x + width - 70 * u);
	if (ImGui::Button ("Centre", ImVec2 (70 * u, 0))) for (int i = 0; i < 2; i++) ship.SetGimbal (i, {});
}
