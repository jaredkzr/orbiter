#include "DgvHint.h"
#include "DeltaGliderV.h"
#include "DgvCockpit.h"
#include "DgvUi.h"
#include <algorithm>

using namespace dgvui;

DgvHint::DgvHint (DeltaGliderV &s, DgvCockpit &c) : ImGuiDialog ((std::string ("Cabin: ") + s.GetName ()).c_str (), {8, 8}), ship (s), cockpit (c) {}

void DgvHint::Display ()
{
	const ImGuiIO &io = ImGui::GetIO ();
	if (io.DisplaySize.x > 1 && io.DisplaySize.y > 1) cockpit.PointerAt (2 * io.MousePos.x / io.DisplaySize.x - 1, 1 - 2 * io.MousePos.y / io.DisplaySize.y);
	if (oapiGetFocusObject () != ship.GetHandle () || !cockpit.Points () || !oapiCameraInternal ()) return;
	const ImVec2 size = io.DisplaySize;
	if (size.x < 1 || size.y < 1) return;
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	const float u = size.y / 1080, font = 17 * u;
	auto text = [&](ImVec2 c, const std::string &s, float a) {     // centred on c
		const ImVec2 t = ImGui::GetFont ()->CalcTextSizeA (font, 1e6f, 0, s.c_str ());
		const ImVec2 p (std::clamp (c.x - t.x / 2, 8 * u, size.x - t.x - 8 * u), c.y - t.y / 2);
		dl->AddRectFilled (ImVec2 (p.x - 9 * u, p.y - 5 * u), ImVec2 (p.x + t.x + 9 * u, p.y + t.y + 5 * u), Ink (PAPER, 0.72f * a), 5 * u);
		dl->AddText (ImGui::GetFont (), font, p, Ink (TEXT, a), s.c_str ());
	};
	const double t = cockpit.FreeFor ();
	if (cockpit.Free () && t < 9) text (ImVec2 (size.x / 2, size.y - 70 * u), std::string ("W A S D  move     ") + (cockpit.Walks () ? "E  climb   Q  get down" : "E  up   Q  down") + "     right button  look     click  use     Alt+W  back to the seat", (float)std::clamp (9 - t, 0.0, 1.0));
	const ImVec2 m = io.MousePos;
	if (io.WantCaptureMouse || io.MouseDown[1] || m.x < 0 || m.y < 0 || m.x >= size.x || m.y >= size.y) return;
	const std::string s = cockpit.Under (2 * m.x / size.x - 1, 1 - 2 * m.y / size.y);
	if (!s.empty ()) text (ImVec2 (m.x, m.y - 30 * u), s, 1);
}
