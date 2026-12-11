// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [panels] A definition vessel's 2D instrument panels (design 5 M9;
// Doc/VesselDef.md, "Cockpit: views and panels"): the generic panel.
//
// Each panel of cockpit.panels is built on Orbiter's 2D panel support: a
// plate texture the size of the panel (drawn here, from the widgets'
// settings: no bitmaps), a billboard mesh with a group per MFD screen
// (so an MFD on a panel is a real MFD), a mouse area per control and per
// MFD button column, and one area that redraws the widgets whose values
// changed each frame. Gauges read channel expressions through the
// vessel's Behaviour; controls run its actions or set its channels.
//
// The seat views: the first is the cockpit camera; a panel shows the view
// it is below (or above).
//
// Input tests aim at the widgets by name: while a panel is shown, its
// widgets are published as UI anchors "panel.<widget>" (the centre) and,
// for controls, "panel.<widget>.up" / ".down" (a switch's halves),
// ".prev" / ".next" (a knob's), ".top" / ".bottom" (a lever's ends),
// "panel.<widget>.btn<k>" (an MFD's buttons, 0-11; 12-14 PWR, SEL, MNU).
// =======================================================================

#ifndef __GENERICPANEL_H
#define __GENERICPANEL_H

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "OrbiterAPI.h"
#include "VesselAPI.h"
#include "DrawAPI.h" // [relight] (oapi::SpriteLight)
#include "VesselDefCockpit.h"

namespace generic_vessel {

class Behaviour;
struct SpriteAtlas;

// [cockpit] What a widget reads now: the panels fill it in from the vessel's
// channels, the editor's bench (CockpitUI) from the held ship's
struct Reading {
	double value = 0;                // a gauge's value; a control's shown channel
	bool hasShows = false;           // (a control: it follows a channel)
	bool when = false;               // a lamp is lit
	bool lit = false;                // a button's legend is lit
	bool enabled = true;
	std::vector<bool> cells;         // a warning grid's lamps
	bool cover = false, pressed = false; // a guarded switch's cover open; a button held
	VECTOR3 up = {0, 1, 0};          // the attitude ball: the local vertical in the vessel frame
	double pitch = 0, heading = 0;   // [deg]
	bool preview = false;            // the editor's bench: an MFD's screen drawn as its place
};

// What a click on a control does: an action to run, or a channel to set
struct Click {
	std::string action;
	std::string channel;
	double value = 0;
};
int SwitchPositions (const vdef::cockpit::Widget &w);      // 2 or 3
int SwitchPosition (const vdef::cockpit::Widget &w, const Reading &r); // its drawn position (0: top)
double PositionValue (const vdef::cockpit::Widget &w, int pos, int n);
// A mouse event (PANEL_MOUSE_*) at (mx, my) [panel units, in the widget] on
// a control: what it does (c), its cover and pressed state changed in r;
// false: nothing
bool ControlClick (const vdef::cockpit::Widget &w, int event, double mx, double my, Reading &r, Click &c);

// [cockpit] A panel drawn whole into a surface of its own (the editor's
// bench): its widgets as read, at s pixels a panel unit
class PanelCanvas {
public:
	PanelCanvas ();
	~PanelCanvas ();
	// surf: at least p.w * s by p.h * s; read gives each widget's reading;
	// lit: the backlight on; night: in the dark (only what lights itself shows)
	void Draw (SURFHANDLE surf, double s, const vdef::cockpit::Panel &p,
		const std::function<Reading (const vdef::cockpit::Widget &)> &read, bool lit, bool night = false);
private:
	std::map<std::pair<int, int>, oapi::Font*> fonts;
	std::unique_ptr<SpriteAtlas> atlas;
};

class Panels {
public:
	// def: the runtime's definition (part frames resolved for its elements;
	// the views are placed here); cg: the design frame's centre of gravity
	Panels (VESSEL4 *v, const vdef::VesselDef &def, Behaviour *b, const vdef::Vec3 &cg);
	~Panels ();

	bool HasViews () const { return !ck.views.empty(); }
	bool HasPanels () const { return !ck.panels.empty(); }

	// The cockpit camera: the first view (false: no views)
	bool ApplyFirstView ();

	// VESSEL3 callbacks
	bool Load (int id, PANELHANDLE hPanel, DWORD viewW, DWORD viewH);
	bool Mouse (int id, int event, int mx, int my, void *context);
	bool Redraw (int id, int event, SURFHANDLE surf, void *context);

private:
	struct Area { int widget; int part; }; // part: 0 the widget, 1/2/3 an MFD's left, right, bottom buttons
	struct WState {
		int value = -1, shows = -1, lit = -1, enabled = -1, when = -1; // watches (-1: none)
		std::vector<int> cells;
		std::vector<double> sig;     // what it showed when last drawn
		bool pressed = false;        // a button held down
		bool cover = false;          // a guarded switch's cover is open
	};
	struct PState {
		const vdef::cockpit::Panel *p = nullptr;
		SURFHANDLE tex = nullptr;
		MESHHANDLE mesh = nullptr;
		double s = 1.0;              // texture pixels per panel unit
		int backlight = -1;          // watch
		double lit = -1;             // the backlight when last drawn
		oapi::SpriteLight light{};   // [relight] the light it was drawn in (the classic set lit live)
		bool lightSet = false;
		std::vector<WState> ws;
	};

	void Build (PState &ps, DWORD viewW);
	bool Enabled (const WState &st) const;
	double Val (int watch) const;
	Reading Read (const vdef::cockpit::Widget &w, const WState &st) const;
	void Apply (const vdef::cockpit::Widget &w, const Click &c);
	void PublishAnchors (const PState &ps) const;

	VESSEL4 *v;
	const vdef::VesselDef &def;
	Behaviour *b;
	vdef::Vec3 cg;
	vdef::cockpit::Cockpit ck;
	std::vector<PState> ps;
	std::deque<Area> areas;          // the mouse areas' contexts (stable addresses)
	int cur = -1;                    // the panel shown
	std::map<std::pair<int, int>, oapi::Font*> fonts; // (pixel height, bold | mono << 1)
	std::unique_ptr<SpriteAtlas> atlas; // the classic set's sprites (loaded with the first classic panel)
};

} // namespace generic_vessel

#endif // !__GENERICPANEL_H
