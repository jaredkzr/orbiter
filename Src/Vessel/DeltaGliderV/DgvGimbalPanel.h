// The main engines' gimbal panel on the head-up display: a small tag (GIMBAL AUTO) that opens into the panel at a
// click or with Alt+G. Auto points the thrust through the centre of mass; in manual the pilot drags each engine's dot.
#pragma once
#include "Orbitersdk.h"
#include "imgui.h"

class DeltaGliderV;

class DgvGimbalPanel : public ImGuiDialog {
public:
	explicit DgvGimbalPanel (DeltaGliderV &ship);
	void Display () override;                                   // (its own window: no title bar, not closed by Esc)
	void OnDraw () override {}
	bool Open () const { return open; }
	void Toggle () { open = !open; }
private:
	void Dial (int engine, float size, bool manual);
	void Panel ();
	DeltaGliderV &ship;
	bool open = false, link = true;
};
