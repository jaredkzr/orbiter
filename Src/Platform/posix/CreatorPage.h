// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode's page of the launchpad ("Create", beside the scenario
// builder): the ships defined by data (Vessels/<Class>/vessel.def), a new
// ship from a mesh, duplicating a ship, a flight with one, and the way
// into the hangar (Src/Orbiter/Creator), where a ship is edited.
//
// A new ship: its folder Vessels/<Class>/ with the mesh copied in (and the
// mesh's textures, the copy's texture names pointing at them), a starter
// vessel.def (creator::Starter: the mass estimated from the hull volume,
// touchdown points under the mesh, a cockpit camera), then the hangar.
// =======================================================================

#ifndef __CREATORPAGE_H
#define __CREATORPAGE_H

#include "OrbiterAPI.h"
#include <string>
#include <vector>

class Orbiter;

class CreatorPage {
public:
	enum Result { NONE, HANGAR, FLY };

	explicit CreatorPage (Orbiter *orbiter);
	~CreatorPage ();

	/// Draw the page in the rectangle given (within the launchpad's window).
	/// HANGAR: the hangar was asked for (creator::RequestHangar); FLY: a
	/// flight with the selected ship, the scenario Flight()
	Result Draw (float x, float y, float w, float h);

	/// The flight's scenario (relative to the scenario folder, without extension)
	const std::string &Flight () const { return flight; }

	/// Scan again (after a session: a ship may have been saved)
	void Refresh () { scanned = false; }
	/// Release the picture (before a session starts)
	void ReleaseResources ();

	struct Ship {
		std::string cls, dir, title, description, thumbnail; // (dir: its folder, Vessels/<cls>)
		bool example = false;
		int errors = 0, warnings = 0;
		bool draft = false;             // [impl17] unsaved changes autosaved beside it (the hangar offers them back)
		double full = 0, fuel = 0, dv = 0, twr = 0;
		int ntanks = 0, nmain = 0, nhover = 0, nrcs = 0, nthrusters = 0, ndocks = 0, nattach = 0;
	};

private:
	void Scan ();
	void ScanMeshes ();
	void DrawList (Result &res);
	void DrawPreview (Result &res);
	void DrawNewShip (Result &res);
	void DrawDuplicate ();
	void DrawImage (float w, const Ship &s);
	bool CreateShip (std::string &err);
	bool Duplicate (const std::string &from, const std::string &to, std::string &err);
	void SelectMesh (const std::string &name);

	Orbiter *orbiter;
	std::vector<Ship> ships;
	bool scanned = false;
	int sel = 0;
	char filter[64] = "";
	std::string flight;
	std::string status;
	bool statusError = false;
	int flyWhere = 0;

	// the selected ship's picture
	SURFHANDLE image = NULL;
	std::string imageFor;
	DWORD imageW = 0, imageH = 0;

	// the new ship's dialog
	bool newShip = false;
	int newFrom = 0;                // [build] 0 from parts (Build), 1 from a mesh
	int newKind = 1;                // [r19] from parts: 0 a spaceplane, 1 a rocket (design 19, 7.6)
	int newTech = 0;                // [r19] from parts: 0 Real, 1 Future (design 19, 9: creator.tech)
	bool techAuto = true;           // [r19] (the tech level follows the kind until it is picked: a spaceplane Future, a rocket Real)
	std::vector<std::string> meshes; // (relative to Meshes/, without .msh)
	bool meshesScanned = false;
	std::string meshSel;           // the chosen mesh (a name in Meshes/, or a file)
	char meshFilter[64] = "";
	char meshPath[256] = "";       // a file elsewhere
	std::string infoFor;           // the mesh the info is for
	bool infoOk = false;
	double infoLo[3] = {}, infoHi[3] = {}, infoVolume = 0;
	size_t infoTriangles = 0;
	float mass = 0;                // [kg] (estimated, editable)
	char className[64] = "";
	char title[64] = "";
	bool titleAuto = true;         // (the title follows the class until typed)
	int hangarEnv = 0;
	bool copyMesh = true;
	std::string newError;

	// duplicating
	bool dupOpen = false;
	char dupName[64] = "";
	std::string dupError;
};

#endif // !__CREATORPAGE_H
