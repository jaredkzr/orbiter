// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Relativistic Travel MFD: the ideal drive (see RelTravel.h). Pages:
// Target (body or vessel, arrival at rest, in orbit or passing, altitude),
// Trip (acceleration, timing, the trip on both clocks, top speed, how far
// along it is; engage), Flight (speed, Lorentz factor, the drive and its
// g-load, what comes next, distance in both frames, the ship's clock, time
// warp; brake to rest, a manual drive), Cost
// (the rocket a real trip would need: photon rocket, other exhaust speeds).
// Drawn with the MFD widget toolkit (pointer input).
// =======================================================================

#ifndef __MFDRELTRAVEL_H
#define __MFDRELTRAVEL_H

#include "Mfd.h"
#include <string>
#include <vector>
#include "MFDUI.h"

namespace reltravel { class Controller; }
class InputBox;
class Body;

class Instrument_RelTravel: public Instrument {
public:
	// [accfixE] the session is over: its ship and bodies are gone (the next session's may sit at the same addresses)
	static void ForgetSession () { saveprm.usr = nullptr; }
	static const Vessel *SavedShip () { return saveprm.usr; } // [accfixE] (the ship its saved state names: creator.mfd_saved_gone)
	Instrument_RelTravel (Pane *_pane, INT_PTR _id, const Spec &spec, Vessel *_vessel);
	virtual ~Instrument_RelTravel ();
	int Type () const { return MFD_RELTRAVEL; }
	char ModeSelKey () const { return 'R'; }
	void UpdateDraw (oapi::Sketchpad *skp);
	bool Update (double upDTscale);
	bool KeyBuffered (DWORD key);
	bool ProcessButton (int bt, int event);
	const char *BtnLabel (int bt) const;
	int BtnMenu (const MFDBUTTONMENU **menu) const;

	enum Page { PG_TARGET, PG_TRIP, PG_FLIGHT, PG_COST, NPAGE };

protected:
	bool ReadParams (std::ifstream &ifs);
	void WriteParams (std::ostream &ofs) const;

private:
	struct Entry { std::string label; const Body *body; int star; mfdui::ListMark mark; }; // a target listed
	reltravel::Controller *Trip () const;
	void DrawTarget (const struct RLayout &L);
	void DrawTrip (const struct RLayout &L);
	void DrawFlight (const struct RLayout &L);
	void DrawCost (const struct RLayout &L);
	void ListTargets (int kind);
	void Pick (const Entry &e);
	std::string Status (DWORD &col); // the bottom line
	std::string Trouble () const;    // why no trip can be flown ("": it can)
	static bool ClbkFind (InputBox*, char *str, void *data);
	void CycleTarget (int dir);
	void Action (int what); // the buttons' and keys' functions

	int page;
	double exhaust = 0.1;  // Cost: the exhaust speed compared [c]
	double manualG = 1.0;  // Flight: the manual drive [g]
	bool manualRev = false;
	bool showManual = false;
	int targetKind = 0;    // Target: 0 the vessel's star system's bodies and vessels, 1 named stars
	const Body *shownTarget = nullptr; // (the target the tab was last set for)
	int shownStar = -1;
	int order = 0;         // (stars: nearest first, by name, by type)
	std::string find;      // (only targets with this in their names)
	std::vector<Entry> entries;        // the list shown,
	int listKind = -1;                 // of this tab,
	double listT = -1e10;              // made then

	static struct SavePrm {
		Vessel *usr = nullptr;
		int page = PG_TARGET;
	} saveprm;
};

#endif // !__MFDRELTRAVEL_H
