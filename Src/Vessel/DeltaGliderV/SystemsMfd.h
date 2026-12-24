// The DeltaGlider V's Systems MFD: pages POWER, HEAT, AIR, ALERTS; a cursor
// over the POWER page's switches with a toggle button; QS = quick start; the
// master caution/warning on every page.
#pragma once
#include "Orbitersdk.h"
#include <string>
#include <vector>

class DeltaGliderV;

class SystemsMfd : public MFD2 {
public:
	SystemsMfd (DWORD w, DWORD h, VESSEL *v);
	bool Update (oapi::Sketchpad *skp) override;
	char *ButtonLabel (int bt) override;
	int ButtonMenu (const MFDBUTTONMENU **menu) const override;
	bool ConsumeKeyBuffered (DWORD key) override;
	bool ConsumeButton (int bt, int event) override;
	static OAPI_MSGTYPE MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam);
	static int Register (VESSEL4 *v);

	// The switches the cursor walks (every control the pilot may set: not the ship's derived ones).
	static std::vector<std::string> Switches (const DeltaGliderV *dg);

private:
	DeltaGliderV *dg;
	int page = 0, cursor = 0;
	void Line (oapi::Sketchpad *skp, int row, const char *text, DWORD col = 0);
};
