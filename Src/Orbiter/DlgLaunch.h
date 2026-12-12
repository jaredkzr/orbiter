// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] M6 The launch dialog (docs/superpowers/specs/
// 2026-12-08-base-builder-design.md, section 5): a new ship, of any
// class, on a base's free pad or at a runway's start, or on an orbit
// about any planet or moon, in focus (LaunchSpawn.h). From the flight
// menu ("Launch a ship"), the map dialog (a base's rocket button), and
// by itself when the world's last ship is lost.
// =======================================================================

#ifndef __DLGLAUNCH_H
#define __DLGLAUNCH_H

#include "OrbiterAPI.h"
#include "VesselClasses.h"
#include <string>
#include <vector>

class Base;
class Planet;

class DlgLaunch : public ImGuiDialog {
public:
	DlgLaunch ();
	void Display () override; // (no narrower or lower than its two columns need)
	void OnDraw () override;
	/// the base mode with the base (and its body) chosen
	void Preset (const Base *b);
	/// what it shows (Lua oapi.launch_state): 0 on a base, 1 into orbit; the
	/// mode's body; the base chosen ("" none); the last refusal ("" none)
	int Mode () const { return mode; }
	const std::string &BodyName () const { return mode == 0 ? body : orbitBody; }
	const std::string &BaseName () const { return base; }
	const std::string &Error () const { return err; }

private:
	void DrawBase ();
	void DrawOrbit ();
	void DrawShip ();
	void Launch ();
	Planet *BodyOf (const std::string &name) const;

	int mode = 0;                // 0 on a base, 1 into orbit
	std::string body, base;      // the base mode's body and base
	int site = -1;               // pads (0..npad-1), then each runway's two ends
	bool presetShow = false;     // (after Preset: scroll its base into sight, choose its first free site)
	std::string orbitBody;
	int orbitBy = 0;             // 0 an altitude, 1 apoapsis and periapsis
	double alt = 300, ap = 400, pe = 200, inc = 0, lan = 0; // [km], [deg]
	char filter[64] = "";
	std::string cls;             // the class chosen
	char name[64] = "";          // (empty: automatic)
	std::string err;
	std::vector<vesselclasses::Class> classes;
	bool classesRead = false;
};

#endif // !__DLGLAUNCH_H
