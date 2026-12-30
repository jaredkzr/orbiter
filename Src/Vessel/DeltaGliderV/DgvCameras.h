// The DG-V's outside cameras: nose (through the docking tunnel), belly, cargo bay, tail, and approach (ahead and down). One picture at a time, taken
// only while a screen shows it: the EXTERNAL VIEWER on the Docking page, or the External Viewer page of a display.
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"

class DeltaGliderV;

class DgvCameras {
public:
	enum Id { OFF, NOSE, BELLY, BAY, TAIL, APPROACH, NCAM };
	static const int W = 960, H = 540;                  // [pixels] the picture

	explicit DgvCameras (DeltaGliderV &s): ship (s) {}
	~DgvCameras () { if (picture) oapiDestroySurface (picture); }
	void Zoom (double by);                              // 1 .. 10
	// the latest picture over a screen of w x h pixels, its middle if the screen is narrower, with the camera's name and
	// marks; asks for the next one
	void Draw (oapi::Sketchpad *skp, DgvFonts &fonts, int w, int h);

	int at = OFF;
	double zoom = 1;
	int asked = 0;                                      // pictures asked for (tests)
private:
	bool Ask ();
	void Path (DgvDraw &d, double high);                // the horizon, and the point the ship flies to
	DeltaGliderV &ship;
	SURFHANDLE picture = nullptr;
};

// The External Viewer page of the multifunction displays
class CameraMfd : public MFD2 {
public:
	CameraMfd (DWORD w, DWORD h, VESSEL *v);
	~CameraMfd ();
	bool Update (oapi::Sketchpad *skp) override;
	char *ButtonLabel (int bt) override;
	int ButtonMenu (const MFDBUTTONMENU **menu) const override;
	bool ConsumeKeyBuffered (DWORD key) override;
	bool ConsumeButton (int bt, int event) override;
	static int Register (VESSEL4 *v);
	static bool Open (const VESSEL *v);                 // on any display of this ship
	static void Step (const VESSEL *v);                 // moving pictures: 20 a second, not the displays' own rate
private:
	static OAPI_MSGTYPE MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam);
	DeltaGliderV *dg;
	DgvFonts fonts;
};
