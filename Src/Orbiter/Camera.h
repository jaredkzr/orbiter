// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Class Camera
// Contains information about current observer position and direction,
// aperture, etc.
//
// Note that in (visual) world coordinates the camera is always in the
// origin to avoid float precision problems (DirectX uses single precision)
// Therefore the camera (logical) global coordinates define the transform
// from the logical to the visual coordinate system:
// p(visual) = p(logical)-p_camera(logical)

#ifndef __CAMERA_H
#define __CAMERA_H

#include <d3d.h>
#include <fstream>
#include "Vecmat.h"
#include "elevmgr.h"
#include "CamAPI.h"
#include "HeadSpring.h"

class Body;
class Planet;
class VObject;
class CameraMode;

// External camera modes (see CamRig.h for the geometry). The tracking
// modes orbit the target in a frame of their own; F2 cycles them.
typedef enum {
	CAMERA_AUTO,        // Free near a body (in its atmosphere, or low), Orbital higher up
	CAMERA_FREE,        // up: the local vertical; turns with neither the target nor its orbit
	CAMERA_ORBITAL,     // up: the orbit's normal, turning with the orbit (the planet stays put on screen)
	CAMERA_CHASE,       // behind the direction of travel, horizon level, with a little lag
	CAMERA_LOCKED,      // fixed to the target's axes (all the way round, trackball)
	CAMERA_FLYBY,       // a point ahead on the target's path, where it stays as the target passes
	CAMERA_INERTIAL,    // fixed in the ecliptic frame (the map view; not in the cycle)
	CAMERA_GROUNDOBSERVER
} ExtCamMode;

typedef enum {
	CAMERA_GENERICCOCKPIT,
	CAMERA_2DPANELCOCKPIT,
	CAMERA_VIRTUALCOCKPIT
} IntCamMode;

typedef enum {
	CAMERA_NORMAL,
	CAMERA_RECENTER,
	CAMERA_RECENTER_CONT,
	CAMERA_MANUAL
} CamAction;

class Camera {
	friend class Orbiter;

public:
	Camera (double _nearplane = 1.0, double _farplane = 1e8);
	// Create a camera with given y-aperture [rad] and viewing fustrum limits
	
	~Camera();

	void SetCMode (const CameraMode *cm);
	CameraMode *GetCMode () const;
	// Set/get camera mode from parameters in cm

	void Attach (Body *_target, int mode);
	// Attach camera to body "target" either as an external or
	// internal camera. mode=0:internal, 1:external, 2:don't change
	// (external is forced if target type != OBJTP_VESSEL)

	inline Body *Target () { return target; }
	// Return current camera target

	inline bool IsExternal () const { return external_view; }
	inline bool IsInternal () const { return !external_view; }

	bool IsCockpitForward () const;
	// Return true if we are in cockpit mode and the camera points forward (+z)

	inline bool IsCockpitDefaultDir () const
	{ return (!external_view && cphi == 0 && ctheta == 0); }
	// Return true if we are in cockpit mode and the camera points in the default direction

	inline const Vector *GPosPtr () const { return &gpos; }
	inline const VECTOR3 *GPOSPtr () const { return &GPOS; }
	// reference to global camera position

	inline const Vector *GSPosPtr () const { return &gspos; }
	// reference to target-relative camera position in global orientation

	inline Vector CockpitPos () const { return *rofs + rpos + eyeofs; }
	// camera position inside cockpit, including eye-rotation offset
	// only for internal modes

	inline Vector Direction() const
	{ return Vector (grot.m13, grot.m23, grot.m33); }
	// Return direction (in global coords) in which the camera is looking
	// (last column of GRot)

	bool Direction2Viewport(const Vector &dir, int &x, int &y);

	double Distance() const;
	double Phi() const;
	double Theta() const;
	// camera distance and rotation angles from target in external view

	inline double Apprad (double dist, double rad) const
	{ return (h05*rad)/(dist*tan_ap); }
	// Return apparent radius [pixels] of an object of radius rad
	// at distance dist

	inline double Scale () const
	{ return h05/tan_ap; }

	inline double Apprad_dist (double apprad, double rad) const
	{ return (h05*rad)/(apprad*tan_ap); }
	// Return the distance at which an object of radius rad will
	// appear at an apparent radius of apprad [pixels]

	//void SetPhi (double _phi)
	//{ if (external_view) SetRelPos (dist, _phi, theta); }
	void AddPhi (double dphi);
	// Set or increment azimuth angle of camera position rel. to ref. object
	// phi=0: camera behind object
	// Ignored if camera is internal or target == 0

	//void SetTheta (double _theta)
	//{ if (external_view) SetRelPos (dist, phi, _theta); }
	void AddTheta (double dtheta);
	// Set or increment polar angle of camera position rel. to ref. object
	// theta=0: camera level with object
	// Ignored if camera is internal or target == 0

	void Rotate (double dphi, double dtheta, bool smooth = false);
	// "Rotate" camera direction. This is currently only used to
	// change the view direction in free CAMERA_GROUNDOBSERVER mode, but
	// may be extended to perform actions in other modes

	void MoveTo (const Vector &p);
	// Slew camera position to p. Only used in cockpit view
	// (coordinates are in local vessel coordinates)

	void MoveToDirect (const Vector &p);
	// Set camera position to p (no transition). Only used in cockpit view
	// (coordinates are in local vessel coordinates)

	void ShiftPhi (double shift);
	void ShiftTheta (double shift);
	void ShiftDist (double shift);

	void ChangeDist (double fact);
	// Change the distance to the object by factor "fact"
	// (External views only)

	void SetDefaultCockpitDir (const Vector &dir, double tilt = 0.0);
	// set the default camera direction for cockpit modes
	// 'dir' must be normalised to 1

	void SetCockpitDir (double ph, double th);
	// Set camera direction in (internal) cockpit mode
	// ph and th are relative to default view direction

	void SetDistance(double rd);
	// Set camera distance in 'unit' radius

	/// External tracking modes: distance [target sizes] (unchanged if
	/// rd <= 0), yaw and pitch [rad] in the mode's frame, set at once (no
	/// easing). Locked: the camera's rotation relative to the target.
	void SetExtView (double rd, double ph, double th);

	/// External view back to its start: behind the target (Flyby: put
	/// ahead again)
	void ResetExtView ();
	/// An outside mode from its start, at once: behind the target, at the
	/// distance that frames it. For a tool that borrowed the outside view
	/// (the maps): its own mode (Ground, Inertial) must not be what the
	/// player's next outside view opens in; those give Auto.
	void StartExtView (ExtCamMode mode);
	/// After the focus vessel broke up: back from its wreck (pieces of a
	/// vessel radius [m] across), a little above, out of the fireball
	void FrameWreck (double radius);
	/// Radius [m] about the target that the camera frames: the vessel and
	/// everything attached to it (a launch stack), else its size
	double FrameRadius () const;
	/// Distance [m] that frames it at the field of view
	double FrameDistance () const;

	/// Turn the camera once so that obj is behind the target (behindTarget)
	/// or behind the camera (in Free if the mode has no angles to turn)
	void FaceObject (const Body *obj, bool behindTarget);

	/// Show the view at once (no blend from the last one)
	void CancelBlend () { blend.on = false; }

	/// [m0] The point the tracking modes orbit, in the target's frame (the
	/// creator's hangar pans the view so; default its origin). Kept until set again.
	void SetPivot (const Vector &p) { pivot = p; }
	const Vector &Pivot () const { return pivot; }

	/// The modes the key goes round: Auto, Chase, Flyby. The others (Free, Orbital, Locked) are in the camera window
	static const std::vector<ExtCamMode> &Cycle ();
	/// The next (dir > 0) or previous of them that applies to the target
	void CycleTrackMode (int dir);
	/// Whether a tracking mode applies to the current target
	bool TrackModeAvailable (ExtCamMode mode) const;
	/// The name of an external mode (e.g. "Chase")
	static const char *ExtModeName (ExtCamMode mode);
	/// Show the mode's label
	void ShowMode () { modeChangeT = camT; }
	/// How long ago the mode was changed by a key [s] (for its label)
	double SinceModeChange () const { return camT - modeChangeT; }

	void ResetCockpitView();
	// Call ResetCockpitDir and ResetCockpitPos, and stop any transitional movement

	void ResetCockpitPos ();
	// Reset cockpit camera to default position

	void ResetCockpitDir (bool smooth=true);
	void ResetCockpitDir (double ph, double th, bool smooth=true);
	// Reset cockpit camera to the seat's look (SetCockpitHome) or specified direction

	void SetCockpitHome (double ph, double th) { home_phi = ph, home_tht = th; }
	bool HasCockpitHome () const { return home_phi != 0.0 || home_tht != 0.0; }
	// Where the seat looks, relative to the default direction: on coming inside and on a reset

	void SetCatchAngle (double cangle);
	// Set the angle [rad] over which the camera auto-centers to its default direction

	void Drag (const Vector &gshift);
	// Displace camera by 'gshift' (global coords) from its
	// 'natural' position. The camera will automatically 
	// gradually move back (external camera mode only)

	void GroundObserverShift (double dx, double dz, double dh);
	// Move camera position on a planet surface
	// Only used if mode is CAMERA_GROUNDOBSERVER

	void GroundObserverTilt (double dphi, double dtht);
	// Rotate camera direction in free CAMERA_GROUNDOBSERVER mode
	// dphi and dtht are incremental tilts in local horizon coordinates

	inline const Vector &GPos() const { return gpos; }
	inline const Matrix &GRot() const { return grot; }

	double GroundAltitude() const { return go.alt; }

	inline double TanAperture() const { return tan_ap; }
	double Aperture() const { return *ap; }
	double SetAperture (double _ap, bool limit_range = true, bool force = false);
	// Read/set camera aperture [rad]
	// Return value of Set Aperture is actual setting of aperture
	// (different from input argument if outside limits)

	inline double IncrAperture (double dap)
	{ return SetAperture (*ap + dap); }
	// Zoom in or out by changing field of view (FOV) by 'dap' rad
	// returns resulting FOV (rad)

	inline double Nearplane() const { return nearplane; }
	inline double Farplane() const { return farplane; }
	inline float HomogZlimit () const { return homog_zlimit; }
	void SetFrustumLimits (double _nearplane, double _farplane);
	// Get/Reset near and far plane distances of the viewing frustum

	void ResizeViewport (int w, int h);
	// Called whenever the render viewport is resized

	struct GroundObserverSite {
		char planet[64];
		char site[64];
		char addr[64];
	} gos;

	int GetMode () const;
	inline ExtCamMode GetExtMode () const { return extmode; }
	inline IntCamMode GetIntMode () const { return intmode; }
	inline const Body *GetDirRef () const { return dirref; }

	void SetIntMode (IntCamMode mode);
	void SetTrackMode (ExtCamMode mode, const Body *ref = 0);
	void SetGroundMode (ExtCamMode mode, const Body *ref, double lng, double lat, double alt,
		const GroundObserverSite *_gos = 0, bool alt_above_ground = true);
	const GroundObserverSite *GetGroundObserverSite() const { return &gos; }
	/// [basebuilder] the ground observer at lng, lat, alt over the mean radius,
	/// looking along phi, tht (its local horizon), not locked to the target
	void SetGroundView (const Body *ref, double lng, double lat, double alt, double phi, double tht)
	{ SetGroundMode (CAMERA_GROUNDOBSERVER, ref, lng, lat, alt, 0, false); go.tgtlock = false; go.phi = phi; go.tht = tht; }
	// get/set camera tracking mode for external views

	double GroundObserver_PanSpeed() const { return go.panspeed; }
	void SetGroundObserver_PanSpeed (double speed);
	bool GroundObserver_TargetLock() const { return go.tgtlock; }
	void SetGroundObserver_TargetLock (bool lock);
	double GroundObserver_TerrainLimit() const { return go.terrain_limit; }
	void SetGroundObserver_TerrainLimit (double alt);

	bool ProcessMouse (UINT event, DWORD state, DWORD x, DWORD y, const char *kstate);
	void UpdateMouse ();

	void ClearPresets ();
	// clear list of preset modes

	DWORD nPreset() const { return npreset; }
	// number of preset modes

	DWORD AddPreset (CameraMode *mode = 0);
	// add entry to list (if mode==0, add current active camera mode)
	// return value is index of mode in the list

	bool DelPreset (DWORD idx);
	// removes a preset mode from the list

	void RecallPreset (DWORD idx);
	// set camera mode to a preset mode from the list

	CameraMode *GetPreset (DWORD idx);
	// retrieve a camera mode from the preset list

	void Update ();
	// Propagate camera state from S0 to S1. Note: This is called after world state has
	// been propagated to S1, but before S1 is copied back to S0.

	//inline D3DMATRIX *D3D_ViewMatrix ()
	//{ return &view_mat; }

	MATRIX4 ProjectionMatrix() const;
	// Return projection matrix in full resolution

	MATRIX4 ViewMatrix() const;
	// Return view matrix in full resolution

	D3DMATRIX *D3D_ProjViewMatrix ();
	// Return product ProjectionMatrix * ViewMatrix

	void ViewportToGlobalDir (double sx, double sy, Vector &gdir) const;
	// Viewport position of a global position (inverse of ViewportToGlobalDir); false if behind the camera
	bool GlobalToViewport (const Vector &gpos, double &sx, double &sy) const;
	// converts viewport coordinates (pixels) into a direction vector
	// in the global frame

	inline const Planet *ProxyPlanet () const { return planet_proxy; }
	inline double ProxyAlt () const { return alt_proxy; }

	void InitState (const char *scn, Body *default_target);
	/// [start] As it was when Write made this text (a mode over the view hands it back)
	void Restore (const std::string &text, Body *default_target);
	// init camera state from scenario scn

	bool Read (std::istream &ifs);
	void ApplyRead (); // (the state read, applied: InitState, Restore)
	void Write (std::ostream &ofs) const;
	// read/write camera status from/to stream

	// Interface for external camera control
	bool RegisterExternalControl (ExternalCameraControl *ecc);
	bool UnregisterExternalControl ();

private:
	void SetViewInternal ();
	void SetViewExternal ();

	/// The tracking modes: ease towards the requested view, then place the camera
	void UpdateTrack (double dt);
	/// The current mode's frame (columns: x, up, forward; global); changed:
	/// the kind of frame differs from the last one (e.g. Auto switched)
	Matrix TrackFrame (double dt, bool &changed);
	/// Yaw, pitch and distance (Locked: rotation) taken from where the
	/// camera is now, in frame F: a change of mode doesn't move the camera
	void Adopt (const Matrix &F);
	/// Flyby: put the camera ahead on the target's path, and follow
	void PlaceFlyby ();
	void UpdateFlyby (double dt);
	/// The target's reference body (for up and velocity; 0: none)
	const Body *RefBody () const;
	/// Local vertical at the target (ecliptic north for celestial bodies)
	Vector UpAtTarget () const;
	/// The target's velocity relative to the surface below it if it is
	/// low over a body, else relative to its reference body
	Vector TravelVelocity (bool &surface) const;
	/// Start a blend from the camera's current place and orientation,
	/// relative to the target; from: the target the camera had (if it
	/// just changed)
	void StartBlend (const Body *from = 0);
	/// The target is a planet, moon or star (no chase or flyby)
	bool CelestialTarget () const;
	/// A scenario's classic track mode, read in Read and applied in InitState
	struct Legacy { int mode = 0; double rd = 4, ph = 0, th = 0; };
	void ApplyLegacy (const Legacy &l, const Body *ref);

	double GroundElevation (const Planet *ref, double lng, double lat, double alt) const;
	/// External views (not the ground observer, which keeps its own height):
	/// lift the camera above the terrain of the nearest planet if it is
	/// below it (plus a clearance), turned to keep its target in view
	void KeepAboveTerrain ();
	// ground elevation at specified point

	void UpdateProjectionMatrix ();
	// recalculate proj_mat

	void StoreVCParams();
	bool RecallVCParams();

	DWORD UpdateExternalControl (ExternalCameraControl *ecc);
	// update camera from an external control source

	ExtCamMode extmode;    // external camara mode
	IntCamMode intmode;    // internal camera mode
	CamAction action;      // current camera auto-action
	DWORD ExtCtrlMode;     // if camera is externally controlled, this contains bitflags for data types
	                       // (see CAMDATA_xxx constants in CamAPI.h)

	POINT pm;              // last cursor position
	double mmoveT;         // time of last mouse move

	Vector gpos;           // current camera pos in global coords
	VECTOR3 GPOS;          // gpos in VECTOR3 format
	Vector gspos;          // current camera pos relative to target, in global orientation
	Matrix grot;           // current camera rotation in global coords
	Vector *rofs;          // cockpit position offset
	Vector  rpos;          // current camera pos in target system
	Matrix  rrot0;         // camera rotation of default cockpit direction
	Matrix  rrot;          // current camera rotation in target system (rel to default direction in cockpit modes)
	bool isStdDir;         // true if default cockpit camera direction is +z
	Vector  eyeofs0, eyeofs;// offset between eyes and head rotation point (standard and rotated coords)
	Vector  tref;          // camera target point offset from target origin (in target coords)
	double tref_t0, tref_d0, tref_r0, tref_r1; // auxiliary variables for camera dragging
	bool has_tref, rshift; // use tref?

	Vector  gdir;          // camera direction in global coords (for 'absolute direction' modes)
	Body   *target;        // Reference body. Relative coordinates (RPos) refer to this.
	const Body *dirref;    // the ground observer's planet (and a classic scenario's
						   // reference object, while it is read)
	double  rdist;         // distance of camera from target in units of body size
	                       // (only for external views)
	double  rdistT;        // ... requested (the camera eases towards it)
	double  flybyReturn = -1.0; // (the distance before Flyby, eased back to when leaving it)
	double  yawT, pitchT;  // yaw and pitch requested (ephi and etheta ease towards them)
	Matrix  lockQ, lockQT; // Locked: camera rotation relative to the target (current, requested)
	Vector  pivot;         // [m0] (SetPivot)
	Matrix  frame;         // the tracking frame (columns x, up, forward; global)
	int     frameKind = -1;// the mode whose frame it is (-1: none yet)
	bool    autoOrbital = false; // Auto: in the orbital frame
	Vector  chaseFwd;      // Chase: the direction of travel, smoothed (global)
	bool    chaseValid = false;
	double  camT = 0.0;          // the camera's clock [s] (TimeData::UiDT steps)
	double  modeChangeT = -1e10; // camT when the mode was last cycled (F2: its label)
	double  settleT = -1e10;     // until then the camera eases more slowly (after a change of mode)
	struct Blend {         // a change of target or view, blended
		bool on = false;
		double t0 = 0;
		Vector off;        // camera relative to the target at the start (global)
		Matrix rot;        // camera orientation at the start
	} blend;
	struct Flyby {
		bool placed = false;
		bool ground = false;   // fixed on the ground (else drifting past the target in space)
		Vector local;          // ground: position in the reference body's frame
		Vector off;            // space: position relative to the target (global)
		Vector drift;          // space: the target's velocity past the camera [m/s]
		int side = 1;          // the side it goes to (alternates)
		const Body *ref = 0;
	} fly;
	Legacy legacy;
	const Planet *planet_proxy; // closest planet
	double alt_proxy;      // camera altitude and relative altitude over planet
	double ephi, etheta;   // azimuth and polar angles of camera rel to target (external view)
	double *ap;            // aperture (semi-field-of-view) in y
	double ap_int, ap_ext; // aperture for internal and external views
	double tan_ap;         // tangens of aperture
	double aspect;         // height/width of viewport
	double w05, h05;       // semi-width,height of viewport in pixels
	float  farplane;       // far limit of viewing fustrum
	float  nearplane;      // near plane of viewing fustrum
	float  homog_zlimit;   // fustrum z-limit for homogeneous coords
	bool external_view;    // flag for external camera view
	double dphi, dtht;     // cockpit camera rotation request
	double vphi, vtht;     // camera rotation speed (used only by cockpit camera)

	// cockpit camera parameters
	struct {
		Body *target;      // target vessel
		Vector rpos;       // camera position offset
		double cphi,ctheta;// camera azimuth and polar angles
	} cockpitprm;
	double cphi, ctheta;   // current azimuth and polar angles of cockpit camera direction
	double cphi0, ctheta0; // default cockpit camera direction
	double home_phi = 0.0, home_tht = 0.0; // the seat's look (SetCockpitHome)
	double cntr_phi, cntr_tht;
	double catchangle;     // off-center angle for camera auto-center

	bool rot_smooth;       // flag for smooth rotation (acceleration/deceleration)
	bool movehead;         // move head in cockpit mode
	struct Head {          // the pilot's head on its spring (3D cockpit)
		HeadSpring spring;
		const Body *body = nullptr; // whose
		double t = -1.0;            // simulation time of the last step
	} head;
	bool UpdateHead ();    // a step; false: no head to move
public:
	static double headMotion; // how much of it is shown (oapiSetHeadMotion)
private:
	Vector tgtp;           // cockpit camera target position (to implement 'leaning')

	struct GroundObserver {// ground observer camera parameters
		double lng, lat;       // position
		double alt;            // altitude above terrain (if below threshold)
		double alt0;           // target altitude above mean radius (if above threshold)
		double terrain_limit;  // altitude limit for terrain-following mode
		double phi, tht;	   // camera direction in local horizon frame (for free mode)
		Matrix R;              // rotation matrix local horizon at ground observer pos -> local planet
		double panspeed;       // speed at which the ground observer moves with arrow keys (m/s)
		bool tgtlock;          // flag for ground observer locked to target
	} go;

	CameraMode **preset;           // list of preset camera modes
	DWORD npreset;                 // list length

	// mouse parameters
	bool mbdown[2];         // mouse buttons down?
	int mx, my;             // mouse position

	D3DMATRIX view_mat;     // D3D view matrix for current camera state
	D3DMATRIX proj_mat;     // D3D projection matrix for current camera state
	D3DMATRIX pv_mat;       // projection * view matrix
	bool pv_mat_valid;      // flag for validity of pv_mat

	mutable std::vector<ElevationTile> etile;
	std::vector<ElevationTile> clampTile;  // (KeepAboveTerrain's elevation tiles)
	const Planet *clampPlanet = nullptr;   // (... of this planet)

	ExternalCameraControl *ECC;

};

#endif // !__CAMERA_H
