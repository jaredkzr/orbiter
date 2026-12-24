// Living in the DG-V: the hand camera and its photographs, meals, drops of water, music and the call to the cabin. The things
// themselves fly and are held as the others do (DgvLoose); their models: DgvLooseMesh.h. The Cabin page of the multifunction
// displays works the music and the call from any seat.
#pragma once
#include "Orbitersdk.h"
#include "DgvDraw.h"
#include "DgvLoose.h"
#include <deque>
#include <string>
#include <vector>

class DeltaGliderV;

class DgvComfort {
public:
	DgvComfort (DeltaGliderV &ship, DgvLoose &loose);
	~DgvComfort ();
	void Create ();                                     // its meshes (clbkSetClassCaps)
	void VisualCreated (VISHANDLE v) { visual = v, set = false; }
	void VisualDestroyed () { visual = nullptr; }
	void Show (bool seated);                            // in the 3D cockpit
	struct Eye { VECTOR3 at, right, up, dir; double aperture; };   // aperture: half the view's height [rad]
	// each frame; module: the living module's vessel, joined to the cabin (null: none). own: the pilot's time [s]
	void Step (const person::Space *rooms, const Eye &eye, OBJHANDLE module, double own);

	// ---- the audio panels: previous, play, next, softer, louder, call
	enum Key { PREV, PLAY, NEXT, SOFTER, LOUDER, CALL, NKEY };
	void Press (int key, int panel = 0);                // panel 0: the cabin's, 1: the module's (its speaker plays then)
	int KeyAt (const VECTOR3 &p) const;                 // panel * NKEY + key; -1: none there
	const char *KeyWords (int k) const;
	static const int NTRACK = 4;
	bool Playing () const { return playing; }
	int Track () const { return track; }
	int Volume () const { return volume; }              // 0 .. 6
	const char *Title () const;
	double At () const;                                 // [s] into it
	std::string Calling () const { return oapiGetSysTime () < callUntil ? callText : ""; }

	// ---- the thing in the hand: what a click on it does (empty: nothing), and does it
	std::string HeldWords () const;
	bool UseHeld ();
	bool CameraHeld () const;
	void Shoot ();                                      // a photograph of what the camera sees
	std::string Name (int thing) const;                 // for "Take the ..": an empty packet is one
	void Returned (int thing);                          // back in its rack: a pouch is filled, an empty packet changed for a full one

	// ---- places in the module: the warmer, the food locker, the tap. seen: the point the ray met
	std::string PlaceWords (const VECTOR3 &seen) const;
	bool UsePlace (const VECTOR3 &seen);

	// ---- water
	int DropAt (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const;
	std::string DropWords (int i) const;
	void TouchDrop (int i, const VECTOR3 &dir);

	void DrawPhotos (oapi::Sketchpad *skp, int w, int h, int back);   // the last but `back` in full (the display's page)
	int Photos () const { return (int)photo.size (); }
	bool Get (const std::string &name, double &v) const;   // dgv:cabin:<..>: playing, track, volume, call, photos, drops, meal1:bites, meal1:temp, meal1:warmer, drink
	bool Set (const std::string &name, double v);
	void Save (FILEHANDLE scn) const;                   // AUDIO, MEAL, FED, PHOTO lines
	bool ParseLine (const char *line);

private:
	struct Meal { int bites = 4; bool open = false, warmer = false, told = false; double temp = 21; int shown = -1; };
	struct Drop { person::Loose q; double swing = 0, phase = 0; };
	struct Photo { std::string file, place, date; SURFHANDLE pic = nullptr; };
	int MealOf (int thing) const { return thing >= first && thing < first + 3 ? thing - first : -1; }
	void Sound (const Eye &eye, OBJHANDLE module, double own);
	void Water (const person::Space &rooms, const Eye &eye, OBJHANDLE module, double own);
	void Meals (OBJHANDLE module, double own);
	void Pictures (const Eye &eye);
	void Spill (const VECTOR3 &at, const VECTOR3 &speed, double r);
	void Shape (int i);
	void DrawAudio ();
	void DrawBoard ();
	void Keep (Photo p);
	void Start (int t);
	void Silence ();
	bool Power () const;
	void Group (UINT mesh, unsigned group, bool show);
	DeltaGliderV &ship;
	DgvLoose &loose;
	const int first, drink, camera;                     // the meals; the pouch; the camera (DgvLoose's numbers)
	UINT comfort = 0, board = 0;
	std::vector<UINT> dropMesh;
	VISHANDLE visual = nullptr;
	bool shown = false, set = false;
	OBJHANDLE room = nullptr;                           // the living module, a step ago
	DgvFonts fonts;

	bool playing = false;
	int track = 0, volume = 3, source = 0, near_ = 0, far_ = 0;
	double calledAt = -1e9, callUntil = -1e9;
	std::string callFile, callText;
	bool weightlessTold = false;
	SURFHANDLE audio = nullptr;
	std::string audioShown;

	Meal meal[3];
	int sips = 10;
	std::vector<Drop> drops;
	double tapped = 0, weight = 0;                      // weight: [m/s2] felt in the cabin

	SURFHANDLE live = nullptr, cards = nullptr;
	Eye sight = {};
	double liveAt = -1, shotAt = -1;
	int shotAge = -1, onBoard = -1;                     // [frames] since the picture was asked for; how many cards the board shows
	Photo next;
	std::deque<Photo> photo;                            // the last six
};

// The Cabin page of the multifunction displays: music, the call, the photographs
class CabinMfd : public MFD2 {
public:
	CabinMfd (DWORD w, DWORD h, VESSEL *v);
	bool Update (oapi::Sketchpad *skp) override;
	char *ButtonLabel (int bt) override;
	int ButtonMenu (const MFDBUTTONMENU **menu) const override;
	bool ConsumeKeyBuffered (DWORD key) override;
	bool ConsumeButton (int bt, int event) override;
	static int Register (VESSEL4 *v);
private:
	static OAPI_MSGTYPE MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam);
	DeltaGliderV *dg;
	DgvFonts fonts;
	enum { MAIN, PHOTOS, SAFETY } page = MAIN;
	int back = 0;
};
