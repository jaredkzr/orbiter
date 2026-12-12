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
#include <memory>
#include <string>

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
	bool TakesKeys () const { return on; }
	/// a key pressed while on (OAPI_KEY_*)
	void Key (int key, bool ctrl, bool shift);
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

	bool on = false;
	int step = 0;
	std::string body, base; // (by name: a base's object changes with every edit)
	struct SavedCamera {
		::Body *target = nullptr;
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
};

#endif // !__BUILDERVIEW_H
