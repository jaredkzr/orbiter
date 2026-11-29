// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [panels] Vessel definitions, design 5 M9: the cockpit's seat views and
// its 2D instrument panels (Doc/VesselDef.md, "Cockpit: views and panels").
//
// cockpit.views: seat cameras (id, part, pos, dir, name); the first is the
// cockpit camera (cockpit.camera, format 1, is read as the first view when
// there are no views).
// cockpit.panels: plates of a physical size (panel units, mmPerUnit) with
// widgets drawn from their settings: screens (mfd, attitude), gauges
// (dial, tape, bar, number, lamp, warnings) bound to channel expressions,
// controls (switch, guarded, button, knob, lever) bound to actions or to
// settable channels, and plate marks (label, frame).
//
// Pure data, as VesselDef.h: no Orbiter dependency (the validator, the
// tool and the unit tests use it as well as the runtime, GenericPanel.cpp).
// The "views" and "panels" keys stay in cockpit's extra bag, as written;
// they are read from there.
// =======================================================================

#ifndef __VESSELDEFCOCKPIT_H
#define __VESSELDEFCOCKPIT_H

#include "VesselDef.h"
#include <optional>
#include <string>
#include <vector>

namespace vdef {
namespace cockpit {

struct View {
	std::string id;
	std::string name;                // shown when the view is chosen (default the id)
	std::string part;                // pos and dir in this part's frame ("" the design frame)
	Vec3 pos{0, 0, 0};
	Vec3 dir{0, 0, 1};
	bool hasPos = false, hasDir = false;
};

// One cell of a warning grid
struct Cell {
	std::string label;
	std::string when;                // lit while this holds
	std::string colour = "amber";
};

struct Widget {
	std::string id, type;            // type: one of TYPES
	double x = 0, y = 0;             // "at": its top left corner [panel units]
	double w = 0, h = 0;             // "size": a number (square; a label's text height) or [w, h]; else the type's default
	std::string label;               // its name on the plate
	std::string text;                // a label widget's text (default its label)
	std::string style;               // a look of its type (see STYLES)
	// gauges
	std::string value;               // an expression: what it shows
	double lo = 0, hi = 1;           // "range"
	std::string unit;
	std::optional<double> amberBelow, redBelow, amberAbove, redAbove; // zones, on the range's scale
	int ticks = 5;                   // a dial's or bar's scale: intervals between the numbered marks
	double span = 0;                 // a tape's window [range units] (0: a quarter of the range)
	int decimals = 0;                // a number's decimals
	int digits = 0;                  // a number's width in digits (0: as the range needs)
	std::string when;                // a lamp: lit while this holds
	std::string colour;              // a lamp's, a number's, a button's legend light colour
	std::vector<Cell> cells;         // a warning grid's lamps
	int columns = 0;                 // a warning grid's columns (0: 4)
	// screens
	std::string slot;                // an MFD: left, right, user1 .. user10
	// controls
	std::string action;              // the action it runs
	std::string sets;                // or the settable channel it sets
	std::vector<double> values;      // the channel's value at each position (switch, guarded, knob; button: [v])
	std::vector<std::string> labels; // the positions' names (switch: top to bottom; knob: in order)
	int positions = 2;               // a switch's: 2 or 3
	std::string shows;               // the expression its drawn position follows (default: the channel it sets, or the action's)
	bool invert = false;             // a switch drawn down when on
	std::string lit;                 // a button's legend is lit while this holds
	std::string enabledWhen;         // it does nothing while this does not hold
	double step = 0;                 // a knob over a range: the step of a click (0: a tenth)
	json extra = json::object();     // unknown keys (kept)

	bool IsControl () const;
	bool IsGauge () const;
};

struct Panel {
	std::string id, title;
	double w = 0, h = 0;             // "size" [panel units]
	double mmPerUnit = 0.5;          // the plate's physical size: mm per panel unit
	std::string below, above;        // the view it is shown with: below (at the screen's foot) or above (overhead)
	std::string backlight;           // an expression: the plate's legends are lit while it holds
	std::string style = "grey";      // the plate: grey | dark
	std::vector<Widget> widgets;
	const Widget *Find (const std::string &id) const;
};

struct Cockpit {
	std::vector<View> views;         // the seat views (cockpit.camera as "pilot" when there are none)
	std::vector<Panel> panels;
	bool Empty () const { return views.empty() && panels.empty(); }
	const View *FindView (const std::string &id) const;
};

// The widget types and the styles of each (nullptr-terminated)
extern const char *const TYPES[];
bool IsType (const std::string &type);
std::vector<std::string> Styles (const std::string &type); // the first is the default ({} : none)

// The type's size when "size" is not given [panel units]
void DefaultSize (const std::string &type, double &w, double &h);

// MFD slot names: left 0, right 1, user1 .. user10 2 .. 11 (-1: none)
int MfdSlot (const std::string &slot);

// Settable channels (the controls' "sets"): anim:, switch:, state:,
// thruster:, group:, tank:, nav:<mode>, rcsmode
bool Settable (const std::string &channel);

// The navigation modes nav:<mode> names, in Orbiter's order from
// NAVMODE_KILLROT (1): killrot, hlevel, prograde, retrograde, normal,
// antinormal, holdalt (nullptr-terminated)
extern const char *const NAV_MODES[];
int NavMode (const std::string &name); // 1..7, 0: none

// The definition's views and panels, read from cockpit's extra bag (type
// errors in findings, by path). With no views, cockpit.camera makes a view
// "pilot". True if it has panels or views.
bool Read (const VesselDef &def, Cockpit &c, std::vector<Finding> *findings = nullptr);

// The checks of VesselDef's Validate: ids, types, sizes on the plate,
// expressions and channels, actions, MFD slots, views and their parts
void Validate (const VesselDef &def, std::vector<Finding> &findings);

// A view placed in the design frame (its part's frame applied)
void Place (const VesselDef &def, const View &v, Vec3 &pos, Vec3 &dir);

// The expression a control's drawn position follows: "shows", else the
// channel it sets, else the channel its action toggles or sets first ("" none)
std::string Shows (const VesselDef &def, const Widget &w);

} // namespace cockpit
} // namespace vdef

#endif // !__VESSELDEFCOCKPIT_H
