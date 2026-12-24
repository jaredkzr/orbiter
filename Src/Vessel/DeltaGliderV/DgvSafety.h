// What can go wrong in the DG-V's cabin, and what is there for it. Cabin faults are simulated only while the control `faults`
// is on (off as delivered): now and then a blown fuse, something that smoulders behind an access panel, a small hole in the
// wall. For them: the fuse panel over the airlock with its spares, the access panels, the extinguisher, the tape, oxygen
// masks. A fault never harms the ship itself. The things' models: DgvSafetyMesh.h, dgv_safety.py; what they do to the
// air and the power: systems.json (fuses, fires, links, masks).
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"
#include "DgvLoose.h"
#include "DgvMove.h"
#include <string>
#include <vector>

class DeltaGliderV;

class DgvSafety {
public:
	DgvSafety (DeltaGliderV &ship, DgvLoose &loose);
	void Create ();                                     // meshes, animations, the flame's light (clbkSetClassCaps)
	void VisualCreated (VISHANDLE v) { visual = v, set_ = false, look = ~0u; }
	void VisualDestroyed () { visual = nullptr; }
	void Show (bool seated);                            // in the 3D cockpit
	void Ship (double simdt, double own);               // every step: the faults themselves
	struct Eye { VECTOR3 at, right, up, dir; double tx, ty; };   // tx, ty: half the view, its tangents
	void Step (const person::Space &rooms, const Eye &eye, const VECTOR3 &aim, OBJHANDLE module, bool floats, double own);   // aim: where the pointer points
	void Quiet ();                                      // no longer in the cabin: its sounds end

	// ---- what a ray met: a thing to use (-1: none), its words, and the click
	enum Thing { DOOR = 0, FUSE = 10, SPARES = 20, HOLE = 21, PATCH = 22, MASK = 30, BOXES = 40, WORN = 41 };
	int MaskAt (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const;   // a mask that hangs there
	int At (int part, const VECTOR3 &at) const;         // part: DgvCabin.h's
	std::string Words (int thing) const;
	bool Click (int thing);
	bool Worn () const { return Mask () > 0; }
	VECTOR3 MaskPlace (int i) const { const person::Vec &p = mask[i].pose.t; return _V(p.x, p.y, p.z); }
	bool MaskOut (int i) const { return out && Mask () != i + 1; }

	// ---- the extinguisher
	bool Extinguisher () const { return loose.Held () == ext; }
	void Spray (bool on) { spray = on && Extinguisher (); }
	bool Spraying () const { return spray; }
	bool Fights (int thing) const;                      // with the extinguisher in hand a click there sprays, whatever else it could do
	VECTOR3 Push () const { return push; }              // [m/s] what the jet has done to the one who holds it, since the last call of Step
	double Charge () const { return charge; }           // 0..1

	double Open (int door) const { return door < 5 ? doors.At (door) : modDoor.At (door - 5); }
	bool Fault (int kind);                              // now: 1 a fuse, 2 smoke, 3 a leak, 0 any of them (false: not here, not now)
	bool Simulated () const { return On ("faults"); }
	void Masks ();                                      // the button: down, on, stowed
	void Draw (DgvDraw &d) const;                       // the display's page
	bool Get (const std::string &name, double &v) const;   // dgv:safety:<..>: fire, fire_level, leak, charge, spares, smoke, mask, masks, <door's id>
	bool Set (const std::string &name, double v);
	void Save (FILEHANDLE scn) const;                   // SAFETY, OPEN lines
	bool ParseLine (const char *line);

private:
	struct Puff { VECTOR3 at, v; double age = 0, life = 1, size = 0.1, strong = 1, turn = 0, grow = 0; int look = 0; };
	double Sw (const char *control) const;
	bool On (const char *control) const { return Sw (control) != 0; }
	void Put (const std::string &control, double v);
	int Mask () const { return (int)Sw ("masks"); }
	int Fire () const { return (int)Sw ("fire_at"); }
	double Smoke (bool module) const;
	double Random ();                                   // 0..1
	double Feed () const;                               // the oxygen's share at the fire: 1 plenty, 0 it goes out
	void Out ();                                        // the fire is out; its fuse has blown
	int Nearest () const;                               // the mask nearest to the eye
	void Hang (int i);                                  // out of its box
	bool Site (const person::Space &rooms, int i, VECTOR3 &at, VECTOR3 &normal) const;
	void Things (OBJHANDLE module);
	void MasksStep (const person::Space &rooms, const Eye &eye, double own);
	void Jet (const person::Space &rooms, const Eye &eye, const VECTOR3 &aim, bool floats, double own);
	void Clouds (const person::Space &rooms, const Eye &eye, double own);
	void Billboards (unsigned group, int first, std::vector<Puff> &p, const Eye &eye, double haze);
	void Sounds (const Eye &eye, double own);
	void Loop (int &handle, const char *file, double loud, double pan);
	void Group (UINT mesh, unsigned group, bool show);
	void Lay (UINT mesh, const VECTOR3 &at, const VECTOR3 &x, const VECTOR3 &y, const VECTOR3 &z, double scale = 1);
	void Hose (int i, const VECTOR3 &to, const VECTOR3 &side);
	DeltaGliderV &ship;
	DgvLoose &loose;
	const int ext, tape;
	UINT panels = 0, panelMod = 0, clouds = 0, rim = 0, hole = 0;
	std::vector<UINT> maskMesh, hoseMesh, patchMesh;
	DgvMoves doors, modDoor;
	VISHANDLE visual = nullptr;
	bool shown = false, cloudy = false;
	OBJHANDLE room = nullptr;                           // the living module, a step ago
	VECTOR3 head = {0, 1.2, 5.2};

	double level = 0, burning = 0, quench = 0;          // how strongly it burns, 0..1; for how long [s]; sprayed for [s]
	double wait = -1;                                   // [s] of the pilot's time until the next fault
	unsigned seed = 0;
	int spares = 4;
	bool dropped = false;                               // the masks have come down by themselves, for this trouble
	bool told = false;

	person::Loose mask[5];
	bool out = false;                                   // the masks hang out of their boxes
	double charge = 1;
	bool spray = false;
	VECTOR3 push = {0, 0, 0};
	std::vector<Puff> smoke, haze, mist;
	double emit = 0, emitMist = 0, emitLeak = 0, flicker = 0, now = 0;
	VECTOR3 leakAt = {0, 0, 0}, leakN = {0, 0, 1};
	int leakShown = 0;
	int taped = -1;                                     // the patches shown
	bool drawn = false, set_ = false;
	unsigned look = ~0u;                                // which groups of the panel show
	VISHANDLE lookAt = nullptr;
	LightEmitter *flame = nullptr;
	int hiss = 0, jet = 0, crackle = 0, breath = 0;
	double jetNow = 0;
};
