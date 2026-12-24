// What makes a payload of the bay a satellite: its own ship systems (the payload file's "systems"), wings that fold out
// and follow the sun, reaction wheels, a Systems MFD. In the bay the ship feeds it; its systems run while the ship it is
// aboard, or it itself, is the one flown. A minute after its release its computer folds the wings out.
#pragma once
#include "SystemsHost.h"
#include <memory>
#include <string>
#include <vector>

class DgvSatellite {
public:
	DgvSatellite (VESSEL4 &v, UINT mesh, const char *systems, double mass, double size);
	~DgvSatellite ();
	void Step (double simt, double simdt, OBJHANDLE ship);   // ship: the one it is aboard, or none
	void Created ();                                         // all state is read
	bool ParseLine (const char *line);
	void Save (FILEHANDLE scn) const;
	bool Playback (double simt, const char *type, const char *event) { return host.PlaybackEvent (simt, type, event); }
	int Generic (int msgid, void *context);                  // sys:... (SystemsHost.h); sat:wings (0 folded .. 1), sat:turn [rad]

private:
	void Wheels ();
	void Wings (double simdt, bool aboard);
	std::string Status () const;
	VESSEL4 &v;
	SystemsHost host;
	double mass, size;
	double out = 0, turn = 0;                                // the wings: folded .. out; the drives' angle / 2 pi
	VECTOR3 body = {0, 0, 0};                                // its moments of inertia with the wings folded
	double alone = 0;                                        // [s] since its release; < 0: the computer has done its part
	double facing = 0;                                       // the share of the sun the cells see: none with it along the wings
	bool sawLines = false, fresh = true;
	UINT unfold = 0, drive = 0;
	PROPELLANT_HANDLE spin = nullptr;                        // (the wheels: thrusters that use nothing, and work while this is not empty)
	std::vector<std::unique_ptr<MGROUP_TRANSFORM>> parts;
};
