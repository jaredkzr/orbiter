// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// class Instrument_Orbit
// orbital information

#ifndef __MFD_ORBIT_H
#define __MFD_ORBIT_H

#include "Mfd.h"
#include <vector>

class Instrument_Orbit: public Instrument {
public:
	// [accfixE] the session is over: its ship and bodies are gone (the next session's may sit at the same addresses)
	static void ForgetSession () { saveprm.usr = 0; saveprm.elref = 0; saveprm.tgt = 0; }
	static const Vessel *SavedShip () { return saveprm.usr; } // [accfixE] (the ship its saved state names: creator.mfd_saved_gone)
	enum ProjectionMode { PRJ_FRM, PRJ_SHIP, PRJ_TGT };
	enum FrameMode { FRM_ECL, FRM_EQU };
	enum DistMode { DIST_RAD, DIST_ALT };
	enum DisplayMode { DISP_LIST, DISP_GRAPH, DISP_BOTH };
	Instrument_Orbit (Pane *_pane, INT_PTR id, const Spec &spec, Vessel *_vessel);
	virtual ~Instrument_Orbit ();
	int Type () const { return MFD_ORBIT; }
	char ModeSelKey () const { return 'O'; }
	HELPCONTEXT *HelpTopic () const;
	bool KeyBuffered (DWORD key);
	bool ProcessButton (int bt, int event);
	const char *BtnLabel (int bt) const;
	int BtnMenu (const MFDBUTTONMENU **menu) const;
	void UpdateDraw (oapi::Sketchpad *skp);
	int ProcessMessage (int msg, void *data);
	void SetSize (const Spec &spec);

protected:
	bool ReadParams (std::ifstream &ifs);
	void WriteParams (std::ostream &ofs) const;

private:
	void DisplayOrbit (oapi::Sketchpad *skp, int which, oapi::IVECTOR2 *p);

	// anti-aliased orbit graphs and pointer interaction (clients with
	// Sketchpad version 4): orbits, manoeuvre nodes and the orbits after them
	void DisplayOrbitF (int which, const Elements *el, const Matrix &irot, bool dashed = false, DWORD col = 0);
	void SampleOrbit (const Elements *el, const Matrix &irot, std::vector<oapi::FVECTOR2> &pt, std::vector<double> *ta) const;
	oapi::FVECTOR2 ToScreen (const Vector &p, const Matrix &irot) const; // element-frame position
	Vector ToElFrame (const Vector &v) const;   // global orientation -> element frame
	Vector FromElFrame (const Vector &v) const;
	double TimeToTA (const Elements *el, double ta) const; // [s] until the true anomaly is reached
	void DrawInteractive (const Matrix &irot);
	void DrawNodePanel ();
	void DisplayElements (oapi::Sketchpad *skp, const Elements *el, int x, int y);
	void SetRef (const CelestialBody *ref);
	bool SelectRef (char *str);
	void SelectAutoRef ();
	int Arrivals () const;        // at the end of a relativistic trip
	int WarpArrivals () const;    // or a warp drive's
	void FollowRef ();
	bool SelectTarget (char *str);
	void UnselectTarget ();
	void CopyToHUD () const;
	static bool ClbkEnter_Tgt (Select*, int, char*, void*);
	static bool ClbkEnter_Ref (Select *menu, int item, char *str, void *data);

	int ICNTX, ICNTY; // instrument centre
	char title_str[40], proj_str[20];
	oapi::IVECTOR2 o_pt1[ELN+5], o_pt2[ELN+5]; // sampling points for orbit ellipses

	Elements *shpel;              // ship elements (private to allow customisation)
	Elements *tgtel;              // target elements
	const CelestialBody *elref;   // element reference body
	const Body *tgt;              // current target object
	bool autoref = true;          // the reference follows to another system and at a trip's arrival (not one chosen by hand)
	int arrivals = 0, warpArrivals = 0;             // the trips that had arrived when last looked at (kept while another display is in its place)

	ProjectionMode projmode; // plane into which to project orbit displays
	FrameMode frmmode;       // frame of reference for elements
	DistMode dstmode;        // distance displays: radius or altitude
	DisplayMode dispmode;
	bool instable; // true if periapsis distance is smaller than planet radius
	double scale;  // scaling factor for world->screen mapping
	int pixrad;    // max pixel radius for orbit display
	int elref_rad; // pixel radius of central object
	double zoom = 1.0; // graph zoom (mouse wheel)
	int selNode = -1;  // selected manoeuvre node (-1: none)
	bool v4 = false;   // drawing with the anti-aliased functions

	// GDI resources
	oapi::Brush *brush[2];

	static struct SavePrm {
		Vessel *usr;
		const CelestialBody *elref;
		bool autoref;
		int arrivals;
		const Body *tgt;
		ProjectionMode projmode;
		FrameMode frmmode;
		DistMode dstmode;
		DisplayMode dispmode;
		int warpArrivals;
	} saveprm;
};

#endif // !__MFD_ORBIT_H
