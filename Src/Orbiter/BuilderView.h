// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] M5: the builder mode (docs/superpowers/specs/2026-12-08-
// base-builder-design.md, section 4): an overlay over the flight (Ctrl+B,
// the toolbar's Build button, the flight menu) with its own camera about a
// point on the ground. Two steps: the site (a body, its bases, a map: pick
// a base or make one at the camera's point) and the place step (the
// base's pieces: catalogue, ghost, selection - BuilderView.cpp).
//
// The camera: the ground observer placed each frame at the eye (an orbit
// about the pivot: distance, azimuth, elevation), looking at the pivot;
// never attached to the base (an edited base is a new object). The camera
// the player had is restored when the mode ends.
//
// While on, the keyboard goes to the builder (Delete, R, Z would otherwise
// trim, slow time, zoom) and the mouse over the view to its camera.
// =======================================================================

#ifndef __BUILDERVIEW_H
#define __BUILDERVIEW_H

#include "OrbiterAPI.h"
#include "Camera.h"
#include "Builder.h"
#include "BaseText.h"
#include "Creator/Viewport.h"
#include <memory>
#include <string>
#include <vector>

class Body;
class Planet;
class VectorMap;

/// what the builder shows (the input tests' probe: oapiBuilderState)
struct BuilderState {
	bool on = false;
	int step = 0;          // 0 site, 1 place
	std::string body, base;
	int selected = -1;     // the selected object's index (-1 none)
	int undo = 0, redo = 0;
	int verdict = 0;       // the ghost's rule verdict (builder::Verdict)
	std::string why;       // (its reason)
	bool floating = false; // [basebuilder] M7: the base being edited floats
};

class BuilderView: public ImGuiDialog {
public:
	BuilderView ();
	~BuilderView ();
	void Display () override;
	void OnDraw () override {}

	bool IsOn () const { return on; }
	void SetOn (bool on);
	void Toggle () { SetOn (!on); }
	/// [start] On, at a base of a body, or (base "") at a place there [rad], to make one
	void OpenAt (const std::string &body, const std::string &base, double lng, double lat);
	bool TakesKeys () const { return on; }
	/// a function of the builder's own while on: build_leave, build_undo, build_left ... (Controls/Functions.cfg)
	void Do (const std::string &function);
	BuilderState State () const;

	static const double DIST_MIN, DIST_MAX, DIST0; ///< the camera's distance from its pivot [m]
	static const double ELEV_MIN, ELEV_MAX, ELEV0; ///< its elevation over the pivot's horizon [rad]

private:
	void PlaceCamera ();
	void MouseCamera ();
	void DrawSite ();
	void DrawPlace ();
	void DrawMap (float w, float h);
	void ChooseBody (Planet *pl);
	void GoToBase (const std::string &name);
	Planet *Body () const;

	// ---- the place step -----------------------------------------------------
	/// what the place step works on this frame: the base (looked up by name: an
	/// edited base is a new object), the camera's view in its frame, its objects
	/// with the queued edits, the landed ships near it
	struct Ctx {
		Planet *pl = nullptr;
		const Base *b = nullptr;
		creator::View v;
		basetext::Doc d;
		std::vector<builder::Ship> ships;
	};
	bool MakeCtx (Ctx &c) const;
	double GroundY (const Ctx &c, double x, double z) const; ///< the ground's height in the base frame
	bool Pick (const Ctx &c, const ImVec2 &m, double &x, double &z) const; ///< the ground under a screen point
	/// one edit: the whole list (pushed on the undo stack once made)
	bool Send (const std::vector<basetext::Object> &objs);
	void DrawCatalogue (const Ctx &c);
	void DrawScene (Ctx &c);
	void DrawRect (const Ctx &c, ImDrawList *dl, const basekit::Rect &r, double height, ImU32 col, float th) const;
	bool Ghost (double x, double z, std::vector<basetext::Object> &out) const; ///< the armed piece at x, z
	void Disarm () { arm = Arm::NONE; check = builder::Check (); walkFirst = -1; }
	void Undo (bool redo);

	enum class Arm { NONE, MESH, PAD, RUNWAY, ROAD, WALKWAY };
	int walkFirst = -1;            // (WALKWAY, M9: the first aerostat clicked, -1 none yet)
	void DrawWalkway (const Ctx &c, ImDrawList *dl, const ImVec2 &m, bool overUi); ///< WALKWAY armed: two aerostats clicked
	void DrawPorts (const Ctx &c, ImDrawList *dl, const basetext::Doc &d, int skip); ///< anchors at the pieces' ports, marks on the free ones (M9)
	Arm arm = Arm::NONE;
	std::string armMesh;           // (MESH: its file, BaseKit\<mesh>)
	int armPad = 1;                // (PAD: 0 small, 1 medium, 2 large)
	double armLength = 2000.0;     // (RUNWAY [m])
	double roadLength = 100.0, roadWidth = 8.0; // ([basebuilder] M8 ROAD [m])
	/// [basebuilder] M8: the ground patch outline of a kit piece (objects[idx] of d), on a base with GroundPatch
	void DrawPatch (const Ctx &c, ImDrawList *dl, const basetext::Doc &d, int idx) const;
	double armRot = 0.0;           // [deg]
	builder::Check check;          // the ghost's (or the dragged piece's) verdict
	int selected = -1;             // (an index into the base's objects)
	int dragPart = 0;              // (creator::gizmo::Part being dragged; 0 none)
	ImVec2 dragM0;
	Vector dragStart;
	double dragRot0 = 0.0;
	std::vector<basetext::Object> dragObjs; // (the list as the drag leaves it)
	builder::Stack stack;
	std::string sent;              // (the last list sent, pushed once made)
	bool wantReset = false;

	bool on = false;
	int step = 0;
	std::string body, base; // (by name: a base's object changes with every edit)
	struct SavedCamera {
		std::string target, planet; // (by name, found again on leaving: a vessel may go, a base changes with every edit; planet: a base's)
		bool external = true;
		ExtCamMode extmode = CAMERA_AUTO;
		double dist = 4.0, phi = 0.0, theta = 0.0;
	} saved;

	// the camera rig
	double pivLng = 0.0, pivLat = 0.0; // [rad]
	double dist = 400.0, az = 0.0, elev = 0.785;

	std::unique_ptr<VectorMap> map;
	const Planet *mapBody = nullptr;
	double mapZoom = 8.0;
	int mapW = 0, mapH = 0;
	bool mapDirty = true;
	std::string message; // (the last refusal)
	// [basebuilder] M7: a new floating base's altitude [km] (the body's default when it was chosen)
	double floatKm = 0.0;
	std::string floatBody;
	double DefaultAltitude (const Planet *pl) const; ///< the 1-bar level, else 1 km over the ground [m]
	double PivotHeight (const Planet *pl, double lng, double lat) const; ///< the ground, or a floating base's deck plane [m]
	void Opened (const std::string &name); ///< a base just made: the place step on it
};

#endif // !__BUILDERVIEW_H
