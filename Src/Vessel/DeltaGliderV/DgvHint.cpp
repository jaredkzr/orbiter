#include "DgvHint.h"
#include "DeltaGliderV.h"
#include "DgvCockpit.h"
#include "DgvUi.h"
#include <algorithm>

using namespace dgvui;

DgvHint::DgvHint (DeltaGliderV &s, DgvCockpit &c) : ImGuiDialog ((std::string ("Cabin: ") + s.GetName ()).c_str (), {8, 8}), ship (s), cockpit (c) {}

void DgvHint::Trip (ImVec2 size)
{
	const WARPSTATE &t = ship.WarpTrip ();
	if (size.x < 1 || size.y < 1) return;
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	ImFont *f = ImGui::GetFont ();
	const float u = size.y / 1080, big = 20 * u, small = 13 * u, col = 150 * u, w = 4 * col, h = 62 * u;
	const ImVec2 o ((size.x - w) / 2, 92 * u);      // (under the menu bar)
	dl->AddRectFilled (o, ImVec2 (o.x + w, o.y + h), Ink (PAPER, 0.85f), 6 * u);
	const char *label[] = {"Target", "Distance", "Time left", "Speed"}, *what[] = {"target", "distance", "left", "speed"};
	for (int i = 0; i < 4; i++) {
		const std::string s = i == 3 && t.phase == 1 ? "Turning" : ship.WarpText (what[i]);
		const float x = o.x + (i + 0.5f) * col;
		dl->AddText (f, small, ImVec2 (x - f->CalcTextSizeA (small, 1e6f, 0, label[i]).x / 2, o.y + 8 * u), Ink (DIM), label[i]);
		dl->AddText (f, big, ImVec2 (x - f->CalcTextSizeA (big, 1e6f, 0, s.c_str ()).x / 2, o.y + 26 * u), Ink (TEXT), s.c_str ());
	}
	dl->AddRectFilled (ImVec2 (o.x + 6 * u, o.y + h - 5 * u), ImVec2 (o.x + w - 6 * u, o.y + h - 3 * u), Ink (TEXT, 0.15f));
	dl->AddRectFilled (ImVec2 (o.x + 6 * u, o.y + h - 5 * u), ImVec2 (o.x + 6 * u + (w - 12 * u) * (float)std::clamp (t.progress, 0.0, 1.0), o.y + h - 3 * u), Ink (ACCENT, 0.9f));
}

void DgvHint::Display ()
{
	const ImGuiIO &io = ImGui::GetIO ();
	if (io.DisplaySize.x > 1 && io.DisplaySize.y > 1) cockpit.PointerAt (2 * io.MousePos.x / io.DisplaySize.x - 1, 1 - 2 * io.MousePos.y / io.DisplaySize.y);
	if (oapiGetFocusObject () == ship.GetHandle () && ship.WarpTrip ().phase) Trip (io.DisplaySize);
	if (oapiGetFocusObject () != ship.GetHandle () || !cockpit.Shown () || !oapiCameraInternal ()) return;
	const ImVec2 size = io.DisplaySize;
	if (size.x < 1 || size.y < 1) return;
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	const float u = size.y / 1080, font = 17 * u;
	// the words, and the keys behind them; above c, or (below) under it
	auto text = [&](ImVec2 c, const std::string &s, std::initializer_list<const char*> functions) {
		std::vector<std::string> keys;
		for (const char *f : functions) if (f) if (const char *k = oapiFunctionKey (f); *k) keys.push_back (k);
		const float small = 14 * u;
		ImVec2 t = ImGui::GetFont ()->CalcTextSizeA (font, 1e6f, 0, s.c_str ());
		float w = t.x;
		for (auto &k : keys) w += ImGui::GetFont ()->CalcTextSizeA (small, 1e6f, 0, k.c_str ()).x + 24 * u;
		const ImVec2 p (std::clamp (c.x - w / 2, 12 * u, std::max (12 * u, size.x - w - 12 * u)), std::clamp (c.y - t.y / 2, 8 * u, size.y - t.y - 8 * u));
		dl->AddRectFilled (ImVec2 (p.x - 11 * u, p.y - 7 * u), ImVec2 (p.x + w + 9 * u, p.y + t.y + 7 * u), Ink (PAPER, 0.85f), 5 * u);
		dl->AddText (ImGui::GetFont (), font, p, Ink (TEXT, 1), s.c_str ());
		float x = p.x + t.x + 12 * u;
		for (auto &k : keys) {
			const ImVec2 ks = ImGui::GetFont ()->CalcTextSizeA (small, 1e6f, 0, k.c_str ());
			const ImVec2 a (x, p.y + (t.y - ks.y) / 2 - 3 * u), b (x + ks.x + 14 * u, p.y + (t.y + ks.y) / 2 + 3 * u);
			dl->AddRect (a, b, Ink (TEXT, 0.45f), 4 * u);
			dl->AddText (ImGui::GetFont (), small, ImVec2 (x + 7 * u, p.y + (t.y - ks.y) / 2), Ink (TEXT, 1), k.c_str ());
			x = b.x + 6 * u;
		}
	};
	const ImVec2 m = io.MousePos;
	const bool pointer = !io.WantCaptureMouse && m.x >= 0 && m.y >= 0 && m.x < size.x && m.y < size.y;
	if (io.MouseDown[1]) return;                                  // (looking round)
	if (cockpit.Free ()) {                                        // what the use key would work: under the pointer, or straight ahead
		double x, y;
		if (!cockpit.InFront (x, y)) return;
		const std::string s = cockpit.Under (x, y);
		const bool centre = !x && !y;
		if (centre || pointer) text (ImVec2 ((float)(x + 1) / 2 * size.x, (float)(1 - y) / 2 * size.y + (centre ? 44 : -34) * u), s, {"use"});
		return;
	}
	if (!pointer) return;
	const double x = 2 * m.x / size.x - 1, y = 1 - 2 * m.y / size.y;
	std::string s = cockpit.Under (x, y);
	if (!s.empty ()) { text (ImVec2 (m.x, m.y - 34 * u), s, {}); return; }
	// a control with a key too, once the pointer rests on it
	const DgvCockpit::Keyed k = cockpit.ControlUnder (x, y);
	if (k.name != on) on = k.name, since = ImGui::GetTime ();
	if (!on || ImGui::GetTime () - since < 0.4 || io.MouseDown[0]) return;
	for (const char *f : k.function) if (f && *oapiFunctionKey (f)) { text (ImVec2 (m.x, m.y + 44 * u), k.name, {k.function[0], k.function[1]}); return; }
}
