// The payload window: the bay drawn to scale from above and from the side, with what is in it; on the ground, stopped,
// with the bay doors open the load is changed here (a copy, until Apply). In flight it only shows.
#pragma once
#include "Orbitersdk.h"
#include "PayloadBay.h"
#include "imgui.h"
#include <string>

class DeltaGliderV;

class DgvPayloadWindow : public ImGuiDialog {
public:
	explicit DgvPayloadWindow (DeltaGliderV &ship);
	void OnDraw () override;
private:
	void Reset ();
	void Drawing (bool above, float s, bool open);
	void Payloads (bool above, ImDrawList *dl, ImVec2 o, float s);
	void AddList (bool open);
	void Sums ();
	void WarpDrive ();
	void WarpTrip ();
	DeltaGliderV &ship;
	osys::PayloadBay draft;
	int selected = -1;                                          // its section
	bool dragging = false;
	int shownAt = 0;                                            // [ImGui's frames]
	float grip = 0;                                             // [m] from the payload's section to the pointer that holds it
	std::string ghost, ghostNext;                               // the payload pointed at in the list: where it would go
};
