// The DG-V's cockpit panel as real parts (Meshes/DeltaGliderV/dgvp.msh, DgvPanel.h), shown in the virtual cockpit
// mode by a camera squarely in front of it: its switches, keys, levers and screens, and the clicks on them.
#pragma once
#include "Orbitersdk.h"
#include "DgvPanel.h"
#include <string>
#include <vector>

class DeltaGliderV;

class DgvCockpit {
public:
	explicit DgvCockpit (DeltaGliderV &ship);
	~DgvCockpit ();
	void Init (UINT mesh);                              // the panel's mesh index: its animations (clbkSetClassCaps)
	bool Load (int id);                                 // clbkLoadVC
	void Leave ();                                      // another view: the hull's own console again
	bool Mouse (int id, int event, const VECTOR3 &p);
	bool Redraw (int id, int event);
	void VisualCreated (VISHANDLE vis);
	void VisualDestroyed () { visual = nullptr; }
	void MfdMode (int mfd) { if (mfd == MFD_LEFT) labels = true; }
	bool Shown () const { return shown; }
	void CabinLight (double level) { cabin = level; }   // the cabin lamps, 0..1: here a lamp of the panel's own
	void Step (double dt);                              // the parts follow the ship's state

private:
	struct Part { int c = -1; UINT anim = 0; double pos = 0, want = 0, rate = 12; bool rot = false; };
	int Find (const char *name) const;                  // index into parts and dgvpanel::CONTROL
	bool Is (int i, const char *name) const;
	void Want (const char *name, double pos);
	void Lit (UINT group, bool on);                     // a lit part, shown or hidden
	void Group (UINT mesh, UINT group, bool show);
	void Hull (bool show);
	void Press (const std::string &name);
	void Lever (const std::string &name, double y, bool both);
	void Draw ();                                       // key legends and readouts

	DeltaGliderV &ship;
	UINT mesh = 0;
	bool shown = false, labels = true, fresh = true;
	std::vector<Part> parts;
	std::vector<int> lit;                               // by mesh group: -1 not set yet, 0 hidden, 1 shown
	std::string held;                                   // the key held down
	std::vector<MGROUP_TRANSFORM*> moves;
	VISHANDLE visual = nullptr;
	SURFHANDLE dyn = nullptr;
	oapi::Font *keyFont = nullptr, *readFont = nullptr;
	LightEmitter *flood[4] = {};                        // under the glare shield
	LightEmitter *fill = nullptr;                       // the cabin lamps' light, from behind the pilot
	double cabin = 0;
	double light = 0.4, lightShown = -1;                // the PANEL knob
	double vs = 0;                                      // [m/s] the vertical speed set
	bool holdVS = false, guard = false;
	double wheelAt = 0;
	std::string text[2];                                // the readouts as drawn
};
