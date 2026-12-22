// The DG-V's cockpit panel as real parts (Meshes/DeltaGliderV/dgvp.msh, DgvPanel.h), shown in the virtual cockpit
// mode by a camera squarely in front of it: its switches, keys, levers and screens, and the clicks on them.
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"
#include "DgvCameras.h"
#include <memory>
#include <set>
#include <string>
#include <vector>

class DeltaGliderV;

class DgvCockpit {
public:
	explicit DgvCockpit (DeltaGliderV &ship);
	~DgvCockpit ();
	// The pages, and the virtual cockpit positions they are: Systems above Main, Docking below, Reactors to the right
	enum PageId { MAIN, SYSTEMS, DOCKING, REACTORS, NPAGE };
	void Init (int page, UINT mesh);                    // a page's mesh index: its animations (clbkSetClassCaps)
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
	// a control as its page's header has it
	struct Part { const char *name; const VECTOR3 *quad; double travel; int stops; UINT anim = 0; double pos = 0, want = 0, rate = 12; };
	struct Glass { std::string name; int x0, y0, x1, y1; double scale; };   // a display: its rectangle, texels a page pixel
	struct Page {
		UINT mesh = 0, parts0 = 0, ink = 0, tex = 0;    // groups: any one of its own, the lettering; the displays' texture
		int W = 0, H = 0;
		std::vector<Part> parts;
		std::vector<Glass> glass;
		std::vector<std::pair<std::string, UINT>> lit;  // Lit.. and Lamp.. groups
		std::vector<int> shown;                         // each: -1 not set yet, 0 hidden, 1 shown
		SURFHANDLE dyn = nullptr;
	};
	Page page[NPAGE];
	int at = MAIN;
	template <class C, class D, class L> void Setup (Page &p, const C *c, int nc, const D *d, int nd, const L *l, int nl);
	int Find (const char *name) const;                  // index into the page's parts, -1: not on it
	bool Has (const std::string &name) const { return Find (name.c_str ()) >= 0; }
	void Want (const char *name, double pos);
	void Lit (const std::string &name, bool on);        // the lit part of a key (its bar) or a button (its lamp)
	void LetGo ();                                      // the hand off everything held
	int RxMode (int rx) const;                          // the rotary's position: off, cold standby, automatic, power, hot standby
	bool SetRxMode (int rx, int pos);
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
	// (DgvCockpitPages.cpp)
	void Window (DgvDraw &d, const char *text, bool on, DWORD col);
	void DrawReactors (const std::string &name, DgvDraw &d);
	void DrawRxGauges (int rx, DgvDraw &d);
	void DrawMasterSystems (DgvDraw &d);
	void DrawSystems (const std::string &name, DgvDraw &d);
	void DrawPropellant (DgvDraw &d);
	void DrawCaution (DgvDraw &d);
	void DrawStartUp (DgvDraw &d);
	void DrawDocking (const std::string &name, DgvDraw &d);
	void DrawProximity (DgvDraw &d);
	void DrawViewer ();                                 // the external viewer's screen
	void ViewerKey ();                                  // EXT VIEWER: its page on the right display, or what was there

	DeltaGliderV &ship;
	bool shown = false, fresh = true;
	std::string held;                                   // the key held down
	std::set<std::string> lifted;                       // the open guards
	bool scram[2] = {false, false};                     // the button pressed: held in until the reactor has scrammed
	double zoomAt = 0;
	SURFHANDLE viewer = nullptr;                        // the picture on its screen, with what is written over it
	bool viewerDark = true;
	int mfdBefore = -1;                                 // the right display's mode before EXT VIEWER
	std::vector<MGROUP_TRANSFORM*> moves;
	std::vector<std::unique_ptr<UINT[]>> groups;        // the moves' group lists
	VISHANDLE visual = nullptr;
	DgvFonts fonts;
	double drawnAt = -1;                                // [s] system time
	bool dark = false;                                  // drawn without power
	bool powered = true;                                // the avionics' power a step ago
	double upAt = -1e9;                                 // [s] system time it came on: all lamps lit, the screens' self-test
	double Awake () const { return oapiGetSysTime () - upAt; }
	bool AllLamps () const { return held == "KeyLampTest" || Awake () < 1.5; }
	LightEmitter *flood[4] = {};                        // under the glare shield
	LightEmitter *fill = nullptr;                       // the cabin lamps' light, from behind the pilot
	double cabin = 0;
	double light = 0.4, lightShown = -1, frostShown = -1;                // the PANEL knob
	double wheelAt = 0, trimAt = 0;
	std::vector<std::string> seen;                      // the alerts acknowledged
	bool lampWarn = false, lampCaution = false;
	VCHUDSPEC hud = {};
	double gLoad = 1;                                   // smoothed
};
