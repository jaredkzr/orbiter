// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode's page of the launchpad ("Create", beside the scenario
// builder): the ships defined by data (Vessels/<Class>/vessel.def), a new
// ship from a mesh, and the way into the hangar, where a ship is edited.
//
// (Stage 4, phase A: a design mockup - the layout with placeholder
// content, for the user's approval before it is built out.)
// =======================================================================

#ifndef __CREATORPAGE_H
#define __CREATORPAGE_H

#include <string>
#include <vector>

class Orbiter;

class CreatorPage {
public:
	enum Result { NONE, HANGAR, FLY };

	explicit CreatorPage (Orbiter *orbiter);

	/// Draw the page in the rectangle given (within the launchpad's window)
	Result Draw (float x, float y, float w, float h);

private:
	struct Ship {
		std::string cls, title, detail;
		int warnings = 0, errors = 0;
	};
	void Scan ();
	void DrawList (float w, float h);
	void DrawPreview (float w, float h);
	void DrawNewShip ();

	Orbiter *orbiter;
	std::vector<Ship> ships;
	bool scanned = false;
	int sel = 0;
	char filter[64] = "";
	bool newShip = false;     // the "New ship" dialog is open
	int meshSel = 2;
	char meshFilter[64] = "";
	char meshPath[256] = "";
	char className[64] = "Kestrel";
	char title[64] = "Kestrel";
	int hangarEnv = 0;
	bool copyMesh = true;
};

#endif // !__CREATORPAGE_H
