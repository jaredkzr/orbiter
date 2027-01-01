// Words over the picture: out of the seat, what the use key does to the thing under the pointer or straight ahead; seated,
// a control's name and key once the pointer rests on it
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
	void Trip (ImVec2 size);    // on the warp drive: where to, how far, how long, how fast
	DeltaGliderV &ship;
	DgvCockpit &cockpit;
	const char *on = nullptr;   // the control the pointer rests on, and since when
	double since = 0;
};
