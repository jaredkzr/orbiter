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
	// how it is shown: not at all; on its arm by the seat; before the camera of a page of the panel (eye, its directions)
	enum How { HIDDEN, ARM, PAGE };
	void Show (How how, const VECTOR3 &eye, const VECTOR3 &right, const VECTOR3 &up, const VECTOR3 &dir);
	void VisualCreated (VISHANDLE vis) { visual = vis, set = false; }
	void VisualDestroyed () { visual = nullptr; }
	void Toggle ();                                     // out, at the list this moment of the flight calls for; or stowed
	bool Open () const { return open; }
	bool Usable () const { return how != HIDDEN && out > 0.9; }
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
	bool open = false, set = false;                     // set: the page's texture is on the mesh
	double out = 0;                                     // 0 stowed .. 1 before the pilot
	How how = HIDDEN;
	VECTOR3 pos = {0, 0, 0}, X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};   // the board
	VECTOR3 eye = {0, 0, 0}, right = {1, 0, 0}, up = {0, 1, 0}, dir = {0, 0, 1};
	UINT mesh = 0, link[2] = {};
	VISHANDLE visual = nullptr;
	SURFHANDLE page = nullptr;
	std::string drawn;                                  // what the page shows
};
