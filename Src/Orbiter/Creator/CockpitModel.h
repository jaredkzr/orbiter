// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [cockpit] Creator mode: the Cockpit workbench's model (design 5, 6.4;
// M10). Pure: edits of a definition's cockpit.panels and cockpit.views
// (kept in cockpit's extra bag as written: VesselDefCockpit.h) and what the
// workbench lists - the widgets' bindings, the channels a gauge can show in
// plain words, the actions and settable channels a control can use.
// The workbench itself: CockpitUI.cpp.
// =======================================================================

#ifndef __CREATOR_COCKPITMODEL_H
#define __CREATOR_COCKPITMODEL_H

#include "VesselDef.h"
#include "VesselDefCockpit.h"
#include <string>
#include <vector>

namespace creator {
namespace cockpit {

	using vdef::json;

	/// The panels' list, made if there is none
	json &PanelsJson (vdef::VesselDef &def);
	/// A panel's JSON (nullptr: no such index)
	json *PanelJson (vdef::VesselDef &def, int panel);
	/// A widget's JSON by id on a panel (nullptr: none)
	json *WidgetJson (vdef::VesselDef &def, int panel, const std::string &id);

	/// A new panel (its index): 1600 x 640 at 0.5 mm a unit, under the first
	/// view, the classic plate, backlit by a switch "panel_lights" if the ship has one
	int AddPanel (vdef::VesselDef &def, const std::string &title);
	void RemovePanel (vdef::VesselDef &def, int panel);

	/// A new widget of a type, its top left corner at (x, y) [panel units]:
	/// its id ("dial", "dial2", ...), its type's default size and face, no
	/// binding (an MFD takes the first free slot). "": not a widget type
	std::string AddWidget (vdef::VesselDef &def, int panel, const std::string &type, double x, double y);
	/// Moved, sized (kept on the plate; a size at least 10 units)
	void Place (vdef::VesselDef &def, int panel, const std::string &id, double x, double y, double w, double h);
	void RemoveWidgets (vdef::VesselDef &def, int panel, const std::vector<std::string> &ids);
	/// Copies, offset by 20 units (their ids)
	std::vector<std::string> Duplicate (vdef::VesselDef &def, int panel, const std::vector<std::string> &ids);
	/// Line the widgets up by the first's edge or centre: left, right, top, bottom, hcentre, vcentre
	void Align (vdef::VesselDef &def, int panel, const std::vector<std::string> &ids, const std::string &how);
	/// The same gaps between them, across (horizontal) or down
	void Space (vdef::VesselDef &def, int panel, const std::vector<std::string> &ids, bool horizontal);
	/// x rounded to the grid
	double Snap (double x, double grid);

	/// A panel the kit made (it has "from") becomes the author's when edited: "from" dropped
	void Own (vdef::VesselDef &def, int panel);

	// ---- bindings -----------------------------------------------------------

	/// A value a gauge can show: the expression, its words, its range and unit
	struct Choice {
		std::string expr, words, unit;
		double lo = 0, hi = 1;
		std::string group;           // Propellant, Engines, Flight, Orbit, Moving parts, Switches, Ship state, Navigation
	};
	/// What gauges can show on this ship (tanks in %, engines' throttle, the flight values, ...)
	std::vector<Choice> GaugeChoices (const vdef::VesselDef &def);
	/// Conditions a lamp can light for (tanks low, landed, gear down, nav modes, ...)
	std::vector<Choice> LampChoices (const vdef::VesselDef &def);
	/// What a control can do: its actions ("action" in expr) and the channels it can set
	struct Doing {
		std::string action, sets, words;
		std::vector<double> values;  // a knob's or switch's positions (empty: as the type does)
		std::vector<std::string> labels;
	};
	std::vector<Doing> ControlChoices (const vdef::VesselDef &def);
	/// The words for an expression (a choice's, else the expression)
	std::string Words (const vdef::VesselDef &def, const std::string &expr);

	/// One row of the bindings table
	struct Binding {
		int panel = 0;
		std::string id, type, label;
		std::string what;            // the expression or action ("" nothing yet)
		bool bound = true;           // false: a gauge or control tied to nothing yet
	};
	std::vector<Binding> Bindings (const vdef::VesselDef &def);

	// ---- views --------------------------------------------------------------

	/// The views as a list (the format-1 camera becomes the first view, "pilot");
	/// after this the definition has cockpit.views and no camera
	json &ViewsJson (vdef::VesselDef &def);
	/// A new view (its index), at the first view's place, looking aft if it looks ahead
	int AddView (vdef::VesselDef &def, const std::string &name);
	void RemoveView (vdef::VesselDef &def, int view);

	// ---- the kit's default panels (design 5, 6.1: kit pods bring one) ------

	/// A default layout (the kit's "panelLayouts", Parts/<Kit>/panels.json)
	/// made into a panel for a mount rectangle w x h [m] (its mm a unit from
	/// the width), under the view "pilot", "from" the part
	json DefaultPanel (const json &layout, const std::string &id, double mountW, const std::string &fromPart);

} // namespace cockpit
} // namespace creator

#endif // !__CREATOR_COCKPITMODEL_H
