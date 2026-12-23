// Words over the picture while the pilot is out of the seat: what a click on the thing under the pointer does, and for a moment the keys
#pragma once
#include "imgui.h"
#include "OrbiterAPI.h"
#include <string>
class DeltaGliderV;
class DgvCockpit;

class DgvHint : public ImGuiDialog {
public:
	DgvHint (DeltaGliderV &ship, DgvCockpit &cockpit);
	void Display () override;
	void OnDraw () override {}
private:
	DeltaGliderV &ship;
	DgvCockpit &cockpit;
};
