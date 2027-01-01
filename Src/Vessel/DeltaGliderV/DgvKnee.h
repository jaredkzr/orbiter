// The pilot's kneeboard (dgvp_knee.msh): an electronic page on a jointed arm beside the seat, with the ship's checklists. An item
// the ship can sense ticks itself; the others are the pilot's to tick, with a click.
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"
#include "DgvFitMesh.h"
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

class DeltaGliderV;
class DgvFit;
class DgvLoose;

class DgvKnee {
public:
	DgvKnee (DeltaGliderV &ship, const DgvFit &fit, const DgvLoose &loose);
	~DgvKnee ();
	void Create ();                                     // its meshes (clbkSetClassCaps)
	void Show (bool on) { shown = on; }                 // on its arm by the seat
	void VisualCreated (VISHANDLE vis) { visual = vis, set = false; }
	void VisualDestroyed () { visual = nullptr; }
	void Toggle ();                                     // out, at the list this moment of the flight calls for; or stowed
	bool Open () const { return open; }
	VECTOR3 Middle (bool settled = false) const;        // of the board; settled: where it is going
	bool Stows (double u, double v) const;              // its STOW key
	bool Stowed () const { return shown && !open && out <= 0; }
	bool Usable () const { return shown && out > 0.9; }
	void Step (double dt);
	void Draw (DgvFonts &fonts, bool power);            // its page, if anything on it has changed
	void Quad (VECTOR3 q[4]) const;                     // the page, as seen: top left, top right, bottom left, bottom right
	void Click (double u, double v);                    // on the page, 0..1 from its top left
	bool Get (const std::string &name, double &v) const;   // open, list, items, done, tick:3
	bool Set (const std::string &name, double v);
	void Save (FILEHANDLE scn) const;                   // KNEE: open, the list, each list's ticks
	bool ParseLine (const char *line);

private:
	// a line: what, its state when done; ship: whether it is so now (none: the pilot ticks it); once: it stays ticked
	struct Item { const char *what, *state; std::function<bool ()> ship; bool once = false; };
	struct List { const char *title; std::vector<Item> items; unsigned ticks = 0; };
	int Fitting () const;
	bool Done (const List &l, int i) const { return l.items[i].ship && !l.items[i].once ? l.items[i].ship () : (l.ticks >> i & 1) != 0; }
	DeltaGliderV &ship;
	const DgvFit &fit;
	const DgvLoose &loose;
	std::vector<List> list;
	int at = 0;
	bool pick = false;                                  // the list this moment calls for is still to be found (KNEE without one)
	bool open = false, set = false;                     // set: the page's texture is on the mesh
	double out = 0;                                     // 0 stowed .. 1 before the pilot
	bool shown = false;
	VECTOR3 pos = {0, 0, 0}, X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};   // the board
	UINT mesh = 0, link[2] = {};
	VISHANDLE visual = nullptr;
	SURFHANDLE page = nullptr;
	std::string drawn;                                  // what the page shows
};
