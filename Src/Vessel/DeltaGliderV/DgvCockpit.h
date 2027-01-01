// The DG-V's cockpit panel as real parts (Meshes/DeltaGliderV/dgvp.msh, DgvPanel.h), shown in the virtual cockpit
// mode: its switches, keys, levers and screens, and the clicks on them. Its pages - each a mesh, all modelled in Main's place -
// stand round the pilot's seat.
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"
#include "DgvCameras.h"
#include "DgvRoam.h"
#include "DgvLoose.h"
#include "DgvFit.h"
#include "DgvKnee.h"
#include "DgvComfort.h"
#include "DgvSafety.h"
#include <memory>
#include <set>
#include <string>
#include <vector>

class DeltaGliderV;

class DgvCockpit {
public:
	explicit DgvCockpit (DeltaGliderV &ship);
	~DgvCockpit ();
	// The pages: Main ahead, Systems below it, Docking to the left, Reactors to the right; BAR: the trim under Main, without controls.
	// Then the virtual cockpit positions. SEAT: the pilot's (also for a page's number: old flights and scripts);
	// PASSENGER: a passenger's, to its left: to look, nothing there is in reach; MODULE: standing in the living
	// module, if it is aboard, further on; FREE: out of the seat, in the cabin. From both the pilot moves about (DgvRoam)
	enum PageId { MAIN, SYSTEMS, DOCKING, REACTORS, BAR, NPAGE, SEAT = NPAGE, PASSENGER, MODULE, FREE };
	static const int BOARD = BAR;                        // to look at: the kneeboard (the trim has nothing to look at)
	void Init (int page, UINT mesh);                    // a page's mesh index: its animations (clbkSetClassCaps)
	void InitSeat (UINT mesh) { seat = mesh, fit.Create (mesh), knee.Create (), comfort.Create (); }   // the cabin's shell: seat, housings
	bool Load (int id);                                 // clbkLoadVC
	void Leave ();                                      // another view: the hull's own console again
	bool Mouse (int id, int event, const VECTOR3 &p);
	bool Redraw (int id, int event);
	void VisualCreated (VISHANDLE vis);
	void VisualDestroyed () { visual = nullptr; fit.VisualDestroyed (), knee.VisualDestroyed (), comfort.VisualDestroyed (), safety.VisualDestroyed (); }
	void KeysChanged () { if (shown && oapiGetPause ()) Draw (); }   // new legends on the displays' keys (Step sees them, but not in a pause)
	bool Shown () const { return shown; }
	int Touched () const { return touched; }            // tests: which control a click reached ...
	void TouchOnly (bool on) { touchOnly = on; }        // ... without working it
	int View () const { return view; }
	void CabinLight (double level) { cabin = level; }   // the cabin lamps, 0..1: here a lamp of the panel's own
	void Step (double dt);                              // the parts follow the ship's state
	bool Free () const { return shown && view >= MODULE; }   // out of the seats
	bool Keys (char *state);                            // held keys: the way to go
	bool PanelKey (int dir);                            // Alt and an arrow in the seat: the head turns to the console there (false: on to the next seat)
	bool Checklist ();                                  // the kneeboard out or away
	void GetUp ();                                      // out of the seat, or back into it
	// what the pointer is over [the view: -1..1, up +]: what a click does there (empty: nothing); help: how long ago it got up [s]
	std::string Under (double x, double y);
	// the panel's control under the pointer that has a key too: its name and its functions (Config/Controls/Functions.cfg)
	struct Keyed { const char *name = nullptr, *function[2] = {}; };
	Keyed ControlUnder (double x, double y) const;
	// out of the seat: work what the pointer is on, or what is straight ahead (x, y: where that is); false: nothing there
	bool InFront (double &x, double &y);
	bool UseInFront ();
	void PointerAt (double x, double y) { pointX = x, pointY = y; }   // where it is [as above], each frame
	DgvLoose &Loose () { return loose; }
	DgvFit &Fit () { return fit; }
	DgvKnee &Knee () { return knee; }
	DgvComfort &Comfort () { return comfort; }
	DgvSafety &Safety () { return safety; }
	bool Points () const { return shown; }   // things to click on
	double FreeFor () const { return oapiGetSysTime () - freeAt; }
	bool Walks () const { return roam.Walks (); }
	OBJHANDLE LivingModule () const { return roam.Module (); }
	VECTOR3 Head () const { return EyeAt (); }          // the eye of this view (the ship's frame)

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
	int view = SEAT;                                    // the cockpit position
	int at = MAIN;                                      // the page being worked on
	UINT seat = 0;
	VECTOR3 InPlace (int p, const VECTOR3 &q) const;    // a point of a page's mesh, where the mesh stands
	void Place (int p) const;                           // the page's mesh to its place
	void Look (int p);                                  // the head turns to a page
	void Turn (const VECTOR3 &to, int p);
	bool AtBoard (int page) const;                      // the pilot looks at the kneeboard rather than at that page
	int LookedAt () const;                              // the page the head is turned to, -1: none
	int lookedAt = -1, turnsTo = MAIN;
	double turning = 0, turnFrom[2] = {0, 0}, turnTo[2] = {0, 0};   // [1 .. 0] what is left of that turn; yaw (right), pitch (up) [rad]
	void Lean ();                                       // seated, looking back: the head goes round its own headrest
	VECTOR3 EyeAt () const;                      // the eye of this view, before it leans
	bool HasModule () const;
	double leant = 0;                                   // [m] to the right
	DgvRoam roam;
	DgvLoose loose;
	DgvFit fit;
	DgvKnee knee;
	DgvComfort comfort;
	DgvSafety safety;
	void Fittings (double own);                         // shades, visors, the seat, the kneeboard: a step on
	int pax = 0;                                        // the passenger's seat: front left, front right, the two behind
	double freeAt = -1e9;
	VECTOR3 camera = {0, 0, 0}, put = {0, 0, 0}, from = {0, 0, 0};       // the eye now; where it came from, on the way to a new place
	double glide = 1;
	struct Sight { VECTOR3 eye, right, up, dir; double tx, ty; };
	Sight Camera () const;                              // the camera in the ship's frame
	Sight sight = {};                                   // as the pointer's area was last laid out
	int gripPage = -1, grip = -1;                       // the control under the hand
	void PutCamera (double dt);
	static bool TwoButtons (const char *name);          // a control on which the right button does something of its own
	bool InReach (int p, int i, double u, double v);    // out of the seat: near enough, and nothing before it
	void Pointer ();                                    // out of the seat: an area over the whole view, for the pointer's ray
	struct Pick { DgvRoam::Seen seen; int page = -1, part = -1, loose = -1, fit = -1, drop = -1, key = -1, safe = -1; bool knee = false, held = false; double u = 0, v = 0; };   // (loose: one of the small things; held: the one in the hand; key: of an audio panel; drop: of water; safe: DgvSafety's)
	Pick At (double x, double y);
	static bool Rack (const Pick &q) { return (q.seen.part == dgvcabin::RACK || q.seen.part == dgvcabin::COMFORT || q.seen.part == dgvcabin::SAFE) && q.seen.dist < 1.3; }
	bool OnQuad (int p, int i, const VECTOR3 &eye, const VECTOR3 &dir, double &u, double &v, double &dist) const;
	bool Use (const std::string &thing);
	void Small (double own);                            // the loose things and the overhead pod, a step on
	void PodAreas ();                                   // in the pilot's seat: areas over the pod's lamps and outlets, and the mascot
	int grab = -1;                                      // the pod's lamp under the hand (0, 1): it follows the pointer
	double grabbed = 0;                                 // [s] for so long
	bool throws = false;                                // the button is down with something in the hand
	double pointX = 0, pointY = 0;
	LightEmitter *podLight[2] = {};
	int podShown = -1, hiss = 0;
	double hissNow = 0;
	bool Work (int p, int i, int event, const VECTOR3 &m);   // a control of a page
	void Top () const;                                  // the area that keeps the menu bar out of the view
	void StepPage (double dt, bool power);
	void DrawPage ();
	void Letters (double lamp);
	void Ice ();
	bool lensShown = false;                             // the cabin lamps' lenses (seen from the seat)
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
	void DrawGimbals (DgvDraw &d);
	void DrawSystems (const std::string &name, DgvDraw &d);
	void DrawPropellant (DgvDraw &d);
	void DrawCaution (DgvDraw &d);
	void DrawLegend (const std::string &name, DgvDraw &d);   // WarnRx1 ...: what is wrong, over the displays
	void DrawDocking (const std::string &name, DgvDraw &d);
	void DrawPayload (DgvDraw &d);
	void DrawProximity (DgvDraw &d);
	double Larger (const Glass &q) const;
	void DrawViewer ();                                 // the external viewer's screen
	void ApproachKey ();                                // APPROACH CAMERA: the same page, on that camera
	void ViewerKey ();                                  // EXT VIEWER: its page on the right display, or what was there

	DeltaGliderV &ship;
	bool shown = false, fresh = true, seated = false;   // seated: a position just taken
	double look[2] = {0, 0};                            // where one looks on taking it
	bool drawing = false;                               // the dock release is being drawn out, and has not undocked yet
	double drawSpeed = 0;                               // [ways/s] its speed
	UINT strutTurn = 0, strutDraw = 0;                  // the animations of its gas strut
	std::string held;                                   // the key held down
	std::set<std::string> lifted;                       // the open guards
	bool scram[2] = {false, false};                     // the button pressed: held in until the reactor has scrammed
	double zoomAt = 0;
	bool touchOnly = false;
	int touched = -1;                                      // the control last taken hold of: page x 1000 + its place on it
	SURFHANDLE viewer = nullptr;                        // the picture on its screen, with what is written over it
	bool viewerDark = true;
	int mfdBefore = -1;                                 // the right display's mode before EXT VIEWER
	std::vector<MGROUP_TRANSFORM*> moves;
	std::vector<std::unique_ptr<UINT[]>> groups;        // the moves' group lists
	VISHANDLE visual = nullptr;
	DgvFonts fonts;
	double drawnAt = -1;                                // [s] system time
	int nextPage = NPAGE;                               // the pages' pictures: drawn one a frame, from here on (NPAGE: all drawn)
	bool dark = false;                                  // drawn without power
	bool powered = true;                                // the avionics' power a step ago
	double upAt = -1e9;                                 // [s] system time it came on: all lamps lit, the screens' self-test
	double Awake () const { return oapiGetSysTime () - upAt; }
	bool AllLamps () const { return held == "KeyLampTest" || Awake () < 1.5; }
	LightEmitter *flood[4] = {};                        // under the glare shield
	LightEmitter *fill = nullptr;                       // the cabin lamps' light, from behind the pilot
	LightEmitter *emer[2] = {};                         // its emergency lamps
	LightEmitter *room[2] = {};                         // the living module's lamps
	LightEmitter *read[4] = {}, *wash = nullptr, *suit[2] = {};   // the module's reading lamps; the washroom's; the suit lockers'
	LightEmitter *lens[6] = {};                         // the two in the ceiling, the airlock's and the nose airlock's, the footwell's, the airlock's floor's
	double cabin = 0;
	double light = 0.4, lightShown = -1, frostShown = -1;                // the PANEL knob
	double wheelAt = 0, trimAt = 0;
	std::vector<std::string> seen;                      // the alerts acknowledged
	bool lampWarn = false, lampCaution = false;
	VCHUDSPEC hud = {};
	double gLoad = 1;                                   // smoothed
};
