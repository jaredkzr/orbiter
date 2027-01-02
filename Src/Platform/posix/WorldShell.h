// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The player's world seen from outside: where the program opens,
// and where a player goes between flights (Esc menu, Ctrl+Q). The session
// of the world runs under it, held; the map is the scene itself with a
// camera of its own:
// - the globe of a body, its bases and ships as pins; a click chooses one,
//   or a place on the ground;
// - another star system, its stars and planets; a star, or a ship by one or
//   in deep space, seen from outside;
// - a base (or a place) from nearby: its pads and runways, clicked in the
//   scene or in the list, and the prebuilt ships to put there.
// - a ship chosen can be changed ("Change", also in the flight menu): put
//   elsewhere by the same clicks, on an orbit or at a state, turned, its
//   tanks filled, removed (ShipEdit.h). The world is saved before the first
//   change of a visit, and the changes but the removal can be undone.
// Ships are put, boarded and left without loading anything; only another
// world, another save or a mission is a new session.
//
// The camera the player had is kept as text (Camera::Write) and goes into
// the saves made meanwhile, and back to the player with "Resume".
// =======================================================================

#ifndef __WORLDSHELL_H
#define __WORLDSHELL_H

#include "OrbiterAPI.h"
#include "ShipEdit.h"
#include "ShipList.h"
#include "WorldsWindow.h"
#include "Vecmat.h"
#include "Camera.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class Orbiter;
class Body;
class CelestialBody;
class Planet;
class Base;
class Vessel;
class SettingsUI;
class MissionsWindow;

class WorldShell: public ImGuiDialog {
public:
	explicit WorldShell (Orbiter *orbiter);
	~WorldShell ();

	/// The map asked for (opened between frames). atStart: the session has
	/// just been made (covered until the scene is there)
	void Open (bool atStart = false);
	/// The same, at the world's saves
	void OpenSaves () { Open (); openSaves = true; }
	/// The same, at a ship, to change it
	void OpenShip (const std::string &name) { Open (); openShip = name; }
	/// Between frames (the session loop): opening, holding the time, leaving
	void Step ();
	void Display () override;
	void OnDraw () override {}

	/// It has the view (also while a base is built from it)
	bool IsOn () const { return on; }
	/// A key's function while the map is on (Controls/Functions.cfg): save, settings, map
	void Do (const std::string &function);
	void Load (const std::string &save);          ///< open a save of a world
	/// It takes the keys and the mouse
	bool TakesInput () const { return on && !building; }
	/// The camera to save: the player's, not the map's
	std::string PlayerCamera () const;
	/// A save was made while it is on: the picture beside it
	void KeepPicture (const std::string &save) const;
	/// the gamepad's A (the main button) and B (back)
	void PadPrimary () { padPrimary = true; }
	void PadBack () { padBack = true; }
	/// Release graphics resources (before the session ends)
	void ReleaseResources ();
	/// The world has another folder now (renamed, saved as another)
	void WorldMoved ();
	/// Something to tell when the map opens (a save that could not be opened, ...)
	void Tell (const std::string &text, bool bad = false);

private:
	enum Page { MAP, WORLDS, SETTINGS, MISSIONS };
	enum Card { CONTINUE, BASE, PLACE, SHIP, ORBIT, WHERE, EDIT, DATE, SYSTEM, WORLD };

	void TurnOn ();
	void TurnOff (); ///< the camera given back is the caller's
	void StepIn (Vessel *v, bool asLeft);
	void TakeSeat ();
	void Leave (const std::string &save); ///< cover, then the other session

	// the camera
	void PlaceCamera ();
	void MouseCamera ();
	void ShowBody (const Planet *pl, bool jump);
	void ShowFar (const ::Body *b); ///< a star, a black hole or a ship far from any planet
	void ShowSystem (const CelestialBody *root);
	void ShowBase (const Base *b);
	void ShowPlace (double lng, double lat);
	void When (const Planet *pl, double lng, double lat, std::function<void ()> f);
	void WhenAt (const Vessel *v, std::function<void ()> f);
	void Ahead () const;
	void ToBase (const Base *b); ///< ShowBase, once its ground is there
	void ToGlobe ();
	bool Project (const Vector &gp, ImVec2 &s) const;
	bool PickGround (const ImVec2 &m, double &lng, double &lat) const;
	Planet *Body () const;       ///< (none: a star or a ship is shown)
	const ::Body *Far () const;
	const CelestialBody *System () const; ///< the star system shown, by its first root
	const Base *TheBase () const;
	double Height (const Planet *pl, double lng, double lat) const;
	/// Why nothing can be put on the ground there ("" it can): in a system far
	/// from the one flown in places are metres coarse (Orbiter::UpdateOrigin)
	std::string Remote (const CelestialBody *b) const;

	// the picture
	void DrawHeader ();
	void DrawLeft ();
	void DrawSystems ();
	void DrawSystemCard ();
	void DrawWorldCard (); ///< the body shown (WorldCard.h), the chosen ship's hover margin there
	void DrawBaseList (const Base *b);
	void DrawRight ();
	void DrawDock ();
	void DrawPins ();
	void DrawSites ();
	void DrawContinue ();
	void DrawShipCard ();
	void DrawPut (); ///< the ships to put at the chosen place, and the buttons
	void DrawOrbitForm ();
	void DrawWhere ();
	void DrawBases (float h);
	void DrawToast ();

	// a ship changed (WorldShellEdit.cpp)
	void DrawEdit ();
	void DrawMove (Vessel *v);
	bool DrawByShip (Vessel *v);  ///< beside another ship, or docked to it; false: not possible as chosen
	const CelestialBody *TurnBody (const Vessel *v) const;
	void DrawSpin (Vessel *v);
	void DrawTurn (Vessel *v);
	void DrawFuel (Vessel *v);
	void ReadState (const Vessel *v, const Planet *pl); ///< (edit.pos, edit.vel in edit.frame)
	void TurnTo (const Vessel *v);
	void BeginEdit (const Vessel *v);
	void EndEdit ();              ///< back to the ship's card
	void SeeShip (const Vessel *v); ///< the map at it: from nearby on the ground, else the globe turned to it
	bool EditField (const char *label, const char *id, const char *anchor, double *v, const char *fmt, double lo = -1e300, double hi = 1e300);
	/// The world saved before the first change of this visit, the ship kept for Undo.
	/// False: it could not be saved (error says so), nothing is to be changed
	bool BeforeEdit (const Vessel *v, shipedit::Before::What what, const Vessel *mate = nullptr);
	void Edited (const std::string &err); ///< a change made ("") or refused
	void MoveHere ();
	void Undo ();

	// the time (WorldShellTime.cpp)
	void RunTime (bool run);      ///< the world's time runs while the map is open, or stands
	void Warp (double w);
	void StepTime ();
	void DrawClock (float y, float h);
	void OpenDate ();
	void ReadDate (double mjd);
	void DrawDate ();
	void ToDate (double mjd);

	void Remove ();
	void Back ();

	// what is chosen
	struct Site { enum Kind { NONE, PAD, RUNWAY, GROUND, ORBIT } kind = NONE; int index = 0, end = 0; double lng = 0, lat = 0; } site;
	std::string SiteRefusal (const Site &s, const std::string &cls, const Vessel *self = nullptr) const;
	std::string SiteName (const Site &s) const;
	void ChooseFirstFree (const Base *b);
	void Put (bool getIn);
	void BuildBase ();
	const CelestialBody *BodyOf (const Vessel *v) const; ///< the body it is on or about (none: in deep space)
	std::string Where (const Vessel *v) const; ///< "Cape Canaveral", "Moon", "Earth orbit"
	const Base *BaseOf (const Vessel *v) const;
	std::vector<Vessel*> Ships () const;
	std::vector<Vessel*> Stations () const; ///< on orbits, to dock to: nobody flies them

	Orbiter *orbiter;
	std::string openShip;      // (OpenShip)
	bool on = false, wantOn = false, openSaves = false, atStart = false, building = false;
	int cover = 0, settle = 0, frames = 0;
	std::string boarding;      // the ship to step into as soon as it is whole
	std::string seated;        // the ship whose cockpit is ready for it (TakeSeat)
	int boardFrames = 0;        // (its frames on the map so far)
	int unseen = 0;             // (its frames on the map without its graphics)
	std::string leaving;       // the save (or mission) to open next, once the cover has been shown
	std::string coverTitle;
	const char *coverKicker = "OPENING";

	Page page = MAP;
	Card card = CONTINUE;
	std::string body, base;    // by name (an edited base is a new object)
	std::string far;           // the star or (farShip) ship shown instead of a body
	bool farShip = false, pickSystem = false; // (the list of the star systems is open)
	bool ground = false;       // from nearby, not the globe
	std::string ship;          // the ship chosen
	std::string lastShip;      // (the last one: what the world card weighs)
	int shipSel = 0;           // the class to put
	double altKm = 300.0, incDeg = 28.5;
	std::string error, toast;
	bool toastBad = false;
	double toastUntil = 0.0;
	double lostAt = 0.0; // the last ship lost: when it was seen (0 none is, -1 the map has come for it)
	bool primary = false, padPrimary = false, padBack = false; // (the main button's key pressed)

	// the camera rigs: the globe's direction and distance [body radii]; the
	// ground's pivot, distance [m], azimuth and elevation. t: where it goes
	double phi = 0, theta = 0, dist = 2.7, tphi = 0, ttheta = 0, tdist = 2.7;
	double pivLng = 0, pivLat = 0, gdist = 400, az = 0, elev = 0.6, tgdist = 400;
	ImVec2 press;
	bool dragged = false, pressed = false;
	float W = 0, H = 0;
	std::string camText, camShip; // the player's camera, the ship it was at
	ExtCamMode camMode = CAMERA_AUTO; // its outside mode (not in the text of a cockpit)
	double camAperture = 0;
	std::vector<ImVec4> panels, panelsNext; // where the panels are (the marks keep off them)
	bool Covered (const ImVec2 &p) const;
	void KeepPanel ();
	bool first = false;        // a new world, nothing done in it yet

	struct {
		std::string ship;      // the one being changed ("" none)
		int tab = 0;           // move, turn, fuel
		enum To { PLACE, ORBIT, SHIP, EXACT };
		int to = PLACE;
		std::string mate;      // (SHIP) the other one
		int how = 0, side = 0; // beside it (shipedit::Side, as drawn), docked
		double gap = 100.0;    // [m]
		int port = -1, theirs = -1;
		bool more = false;     // all of the orbit's numbers
		bool asked = false;    // remove it? asked
		int sliding = -1;      // (the tank whose slider is held, 1000 all of them)
		bool fresh = true;     // (the numbers are to be read from the ship)
		std::string body;      // (the body they are about)
		launch::OrbitRequest orbit;
		int frame = shipedit::ECLIPTIC;
		Vector pos, vel;       // [km], [m/s]
		shipedit::Attitude att; // [deg]
		Vector spin;           // [deg/s]
	} edit;
	bool running = false;      // (the time: at warp; stands: warp is what it will run at)
	double warp = 1.0;
	struct { double day = 1, year = 2000, hour = 0, minute = 0; int month = 0; } when; // (the date asked for)
	std::vector<shipedit::Before> undo; // (this visit's)
	bool editSaved = false;    // (the world saved before this visit's first change)

	std::vector<shiplist::Ship> ships;
	std::string picture;       // of the last flight ("" none)
	PictureCache pics;
	std::unique_ptr<WorldsWindow> worldsWin;
	std::unique_ptr<SettingsUI> settings;
	std::unique_ptr<MissionsWindow> missions;
};

#endif // !__WORLDSHELL_H
