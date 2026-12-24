// A Systems MFD for any vessel with a SystemsHost: pages POWER, HEAT and ALERTS, written from the ship's description
// (no names of its own); on POWER a cursor over the switches. (The DeltaGlider V has its own: SystemsMfd.)
#pragma once
#include "SystemsHost.h"
#include <functional>
#include <string>
#include <vector>

class SystemsHostMfd : public MFD2 {
public:
	struct Of {
		SystemsHost *host = nullptr;
		std::vector<std::string> derived;               // controls the vessel sets itself: shown, not switched
		std::function<std::string ()> status;           // a line of the vessel's own, on POWER
	};
	static int Register (VESSEL4 *v, const Of &of);
	static void Forget (VESSEL4 *v);                    // (the vessel goes)

	SystemsHostMfd (DWORD w, DWORD h, VESSEL *v): MFD2 (w, h, v), v (v) {}
	bool Update (oapi::Sketchpad *skp) override;
	char *ButtonLabel (int bt) override;
	int ButtonMenu (const MFDBUTTONMENU **menu) const override;
	bool ConsumeKeyBuffered (DWORD key) override;
	bool ConsumeButton (int bt, int event) override;

private:
	static OAPI_MSGTYPE MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam);
	std::vector<std::string> Switches (const Of &of) const;
	void Line (oapi::Sketchpad *skp, int row, const char *text, DWORD col);
	VESSEL *v;
	int page = 0, cursor = 0;
};
