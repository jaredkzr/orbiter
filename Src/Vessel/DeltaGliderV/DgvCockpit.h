// The DG-V's cockpit panel as real parts (Meshes/DeltaGliderV/dgvp.msh, DgvPanel.h), shown in the virtual cockpit
// mode by a camera squarely in front of it: its switches, keys, levers and screens, and the clicks on them.
#pragma once
#include "Orbitersdk.h"
#include "DgvPanel.h"
#include "DgvDraw.h"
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
	void KeysChanged () { if (shown && oapiGetPause ()) Draw (); }   // new legends on the displays' keys (Step sees them, but not in a pause)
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
	bool Power (const char *load) const;
	double Sw (const char *control) const;              // a systems control's value (0 without systems)
	void Alarms ();                                     // the master warning and caution: lit until pressed, again by a new alert
	void Draw ();                                       // everything on black glass
	void DrawDisplay (const std::string &name, DgvDraw &d);
	void DrawAttitude (DgvDraw &d);
	void DrawTape (DgvDraw &d, double value, double step, const std::string &text);
	void DrawCompass (DgvDraw &d);
	void DrawEngines (DgvDraw &d);
	void DrawSurfaces (DgvDraw &d);

	DeltaGliderV &ship;
	UINT mesh = 0;
	bool shown = false, fresh = true;
	std::vector<Part> parts;
	std::vector<int> lit;                               // by mesh group: -1 not set yet, 0 hidden, 1 shown
	std::string held;                                   // the key held down
	std::vector<MGROUP_TRANSFORM*> moves;
	VISHANDLE visual = nullptr;
	SURFHANDLE dyn = nullptr;
	DgvFonts fonts;
	double drawnAt = -1;                                // [s] system time
	bool dark = false;                                  // drawn without power
	LightEmitter *flood[4] = {};                        // under the glare shield
	LightEmitter *fill = nullptr;                       // the cabin lamps' light, from behind the pilot
	double cabin = 0;
	double light = 0.4, lightShown = -1;                // the PANEL knob
	double wheelAt = 0, trimAt = 0;
	std::vector<std::string> seen;                      // the alerts acknowledged
	bool lampWarn = false, lampCaution = false;
	VCHUDSPEC hud = {};
	double gLoad = 1;                                   // smoothed
};
