// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#ifndef ORBITER_H
#define ORBITER_H

#include "Config.h"
#include "Input.h"
#include "Select.h"
#include "ControlsHost.h"
#include <functional>
#include <stdio.h>
#ifdef _WIN32
#include <commctrl.h>
#endif
#include "Mesh.h"
#include "TimeData.h"
#include <chrono>
#include <memory>
#include <map>
#include "WorldBases.h"
#include "BaseEdit.h"
#include "BaseKit.h"
#include <mutex>
#include "WorldSession.h"

class DInput;
class Config;
class State;
class Body;
class Vessel;
class ScreenNote;
class DialogManager;
class OrbiterGraphics;
class OrbiterConnect;
class OrbiterServer;
class OrbiterClient;
class PlaybackEditor;
class MemStat;
namespace audio { class System; }
class DDEServer;
class ImageIO;
class ScriptInterface;
namespace orbiter {
	class ConsoleNG;
	class LaunchpadDialog;
}
namespace trajectory {
	class Predictor;
}
namespace transfer { class Planner; }

//-----------------------------------------------------------------------------
// Structure for module callback functions
//-----------------------------------------------------------------------------
typedef void (*OPC_Proc)(void);

//-----------------------------------------------------------------------------
// Name: class Orbiter
// Desc: Main application class
//-----------------------------------------------------------------------------
class Orbiter {
	friend class ScriptInterface;
	friend class oapi::GraphicsClient;
	friend class OrbiterGraphics;

public:
	Orbiter ();
	~Orbiter ();

    HRESULT Create (HINSTANCE);
	VOID Launch (const char *scenario);
	void CloseApp (bool fast_shutdown = false);
	int GetVersion () const;
	HWND CreateRenderWindow (Config *pCfg, const char *scenario);
	void PreCloseSession();
	void CloseSession ();
	void GetRenderParameters ();
	bool InitializeWorld (char *name);
	void ScreenToClient (POINT *pt) const;
    LRESULT MsgProc (HWND, UINT, WPARAM, LPARAM);
	HRESULT Render3DEnvironment(bool hidedialogs = false);
	VOID Output2DData ();
	void OutputLoadStatus (const char *msg, int line);
	void OutputLoadTick (int line, bool ok = true);
	void TerminateOnError();
	void UpdateServerWnd (HWND hWnd);
	void InitRotationMode ();
	void ExitRotationMode ();
	bool StickyFocus() const { return bKeepFocus; }
	void OpenVideoTab() { bStartVideoTab = true; }
	INT Run ();
	void SingleFrame ();
    void Pause (bool bPause);
	void Freeze (bool bFreeze);
	inline void TogglePause () { Pause (bRunning); }
	bool Timejump (double _mjd, int pmode);
	void Suspend (void); // elapsed time between Suspend() and Resume() is ignored
	void Resume (void); // A Suspend/Resume pair must be closed within a time step
	bool SaveScenario (const char *fname, const char *desc, int desc_type);
	void SaveConfig ();
	VOID Quicksave ();
	void StartCaptureFrames () { video_skip_count = 0; bCapture = true; }
	void StopCaptureFrames () { bCapture = false; }
	bool IsCapturingFrames() const { return bCapture; }
	void CaptureVideoFrame ();
	void TogglePlanetariumMode();
	void ToggleLabelDisplay();
	const char *KeyState() const;

	// dialog box processing
	HWND OpenDialog (int id, DLGPROC pDlg, void *context = 0); // This version expects the dialog resource in the Orbiter instance
	HWND OpenDialog (HINSTANCE hInst, int id, DLGPROC pDlg, void *context = 0); // use this version for for calls from external dlls
	HWND OpenDialogEx (int id, DLGPROC pDlg, DWORD flag = 0, void *context = 0); // extended version
	HWND OpenDialogEx (HINSTANCE hInst, int id, DLGPROC pDlg, DWORD flag = 0, void *context = 0); // extended version
	void OpenKeyHelp ();  // the keyboard shortcuts sheet (open or close)
	void OpenHelp (const HELPCONTEXT *hcontext);
	void OpenLaunchpadHelp (HELPCONTEXT *hcontext);
	HELPCONTEXT DefaultHelpPage(const char* topic);
	//void OpenDialogAsync (int id, DLGPROC pDlg, void *context = 0);
	void CloseDialog (HWND hDlg);
	HWND IsDialog (HINSTANCE hInst, DWORD resId);
	bool RegisterWindow (HINSTANCE hInstance, HWND hWnd, DWORD flag);

	void UpdateDeallocationProgress();

	// plugin module loading/unloading
	HINSTANCE LoadModule (const char *path, const char *name);   // load a plugin

	/// \brief Unload a DLL plugin identified by its name
	/// \param name DLL name
	/// \return true on success (module found and unloaded)
	bool UnloadModule (const std::string &name);

	/// \brief Unload a DLL plugin identified by its instance handle
	/// \param hDLL DLL handle
	/// \return true on success (module found and unloaded)
	bool UnloadModule (HINSTANCE hDLL);

	Vessel *SetFocusObject (Vessel *vessel, bool setview = true);
	// Select a new user-controlled vessel
	// Return value is old focus object, or 0 if focus hasn't changed

	/// The player's switch to a ship: in the city of a map not read yet, once a thread has read it (up to
	/// some 1.3 s; the flight goes on meanwhile). A script's SetFocusObject waits in its frame
	void SwitchTo (Vessel *vessel);
	/// The camera to a body from outside, the same way
	void LookAt (Body *body);
	const Vessel *SwitchingTo () const { return groundWait.f ? groundWait.ship : nullptr; } ///< (only to compare)
	/// f called now, or between frames as soon as the ground at a place [rad] is there (Planet::GroundAhead);
	/// the next call or DropGroundWait drops it. Without a graphics client or with fixed steps: always now
	void WhenGround (const Planet *planet, double lng, double lat, std::function<void ()> f);
	void WhenGroundOf (const Vessel *vessel, std::function<void (Vessel*)> f); ///< (at the ship's place; it may be gone by then: f not called)
	void DropGroundWait () { groundWait = GroundWait (); }

	void SetView (Body *body, int mode);
	// Change camera tracking or cockpit target
	// mode: 0=internal, 1=external, 2=don't change

	void InsertVessel (Vessel *vessel);
	// Insert a newly created vessel into the simulation

	bool KillVessels();
	// Kill the vessels that have been marked for deletion in the last time step

	inline double ManCtrlLevel (THGROUP_TYPE thgt, DWORD device) const {
		switch (device) {
		case MANCTRL_KEYBOARD: return 0.001*ctrlKeyboard[thgt];
		case MANCTRL_JOYSTICK: return 0.001*ctrlJoystick[thgt];
		default:               return 0.001*ctrlTotal[thgt];
		}
	}

	void NotifyObjectJump (const Body *obj, const Vector &shift);
	void NotifyObjectSize (const Body *obj);

	void SetWarpFactor (double warp, bool force = false, double delay = 0.0);
	// Set time acceleration factor (on Orbiter's clock: ends a ship-time warp)

	static constexpr double MinWarpLimit = 0.1;
	static constexpr double MaxWarpLimit = 1e5;      // (Orbiter's clock; beyond only in deep space, ship-time warp)
	static constexpr double DeepWarpLimit = 1e15;    // in deep space
	static constexpr double ShipWarpLimit = 1e9;     // ship-time warp
	static constexpr double DeepSpaceG = 1e-8;       // [m/s^2] deep space: the bodies' gravity below this (~770 AU from the Sun)

	void SetShipWarp (double warp);
	// Ship-time warp: time acceleration on the focus vessel's own clock
	// (its proper time), Orbiter's then follows (warp / the clock's rate,
	// up to MaxWarpLimit, DeepWarpLimit in deep space). 0: off.
	double ShipWarp () const { return shipWarp; }

	void CapWarp (double warp);
	// Time acceleration while anything flies in an atmosphere: aerodynamic
	// forces are evaluated once per step, so long steps in dense air are
	// numerically unstable (a vessel tumbles up to the spin limit and, with
	// damage on, breaks up). The limit (infinite if nothing flies there).
	double AtmWarpLimit () const;
	bool WarpTrip () const;       ///< a ship is under way on a warp drive (WarpFlight.h)
	static constexpr const char *WARP_TRIP_LIMIT = "10\xC3\x97 on the warp drive";
	double ShipClockLimit () const; // Orbiter's clock at most, under a ship-time warp
	static constexpr double ATM_WARP_LIMIT = 10.0;   ///< time acceleration in the air
	std::string relaunch;                            // (a scenario to launch as the session closes)
	std::string rootScenario, relaunchRoot;          // (the scenario the player chose; a quicksave of it keeps it)
	static constexpr double ATM_WARP_DYNP = 1e3;     ///< [Pa] dynamic pressure from which it applies
	static constexpr double ATM_WARP_DEBRIS_RANGE = 50e3; ///< [m] debris farther from the ship and the camera do not limit it
	static constexpr double ATM_WARP_DESCENT = 10e3; ///< [m] [impl18] below this over the ground, descending in the air, it applies too
	// Lower the time acceleration (Orbiter's clock) to at most warp (a ship-
	// time warp in proportion)

	static bool DeepSpace (const Vector &gpos);
	// Whether a point is in deep space (the bodies' gravity below DeepSpaceG)

	static bool WorldParked (const Vector &gpos, const class CelestialBody *root = nullptr);
	// Whether a body in free flight at gpos follows a conic about its
	// reference body: out of deep space, at time accelerations beyond
	// MaxWarpLimit (no integration over such steps), or while the global
	// frame's origin is away from its system (root: its reference body's
	// root; positions there are coarse: the conics keep them exact)

	static constexpr double OriginRange = 1e12; // [m] the global frame's origin moves to the focus in deep space when it is this far

	VOID SetFOV (double fov, bool limit_range = true);
	// Set camera field of view to fov (vertical half-screen) [rad]

	VOID IncFOV (double dfov);
	// Increase camera field of view by dfov

	// Accessor functions
	inline HINSTANCE GetInstance() const { return hInst; }
	inline HWND    GetRenderWnd() const { return hRenderWnd; }
	inline bool    IsFullscreen() const { return bFullscreen; }
	inline DWORD   ViewW() const { return viewW; }
	inline DWORD   ViewH() const { return viewH; }
	inline DWORD   ViewBPP() const { return viewBPP; }
	inline Config* Cfg() const { return pConfig; }
	inline ScriptInterface *Script() const { return script; }
	inline DialogManager *DlgMgr() const { return pDlgMgr; }
	inline orbiter::LaunchpadDialog *Launchpad() const { return m_pLaunchpad; }
	inline State*  PState() const { return pState; }
	inline bool    IsActive() const { return bActive; } // temporary
	inline bool    IsRunning() const { return bRunning; }
	inline bool    UseStencil() const { return bUseStencil; }
	inline void    SetFastExit (bool fexit) { bFastExit = fexit; }
	inline bool    UseHtmlInline() { return (pConfig->CfgDebugPrm.bHtmlScnDesc == 1 || pConfig->CfgDebugPrm.bHtmlScnDesc == 2 && !bWINEenv); }

	// DirectInput components
	inline CDIFramework7 *GetDInput() const { return pDI->GetDIFrame(); }
	inline DInput *GetInput() const { return pDI; }
	inline LPDIRECTINPUTDEVICE8 GetKbdDevice() const { return pDI->GetKbdDevice(); }
	inline LPDIRECTINPUTDEVICE8 GetJoyDevice() const { return pDI->GetJoyDevice(); }

	/// Sound (null before Create)
	audio::System *Audio () const { return m_audio.get(); }

	// memory monitor
	MemStat *memstat;
	long simheapsize; // memory allocated during CreateRenderWindow

	// trajectory prediction of the focus vessel (map view, manoeuvre nodes)
	trajectory::Predictor *Predictor () const { return predictor.get(); }
	const Body *PredictTarget () const { return predictTarget; }
	void SetPredictTarget (const Body *target) { predictTarget = target; }
	class MapView *GetMapView () const { return mapView; }
	class BuilderView *Builder () const { return builderView; } // [basebuilder]
	/// [start] The one developer switch (--developer, Developer = TRUE in Orbiter.cfg, or a test's
	/// ORBITER_LAUNCHPAD_* / ORBITER_CREATOR_* variable): the old launcher and ship building are shown
	bool Developer () const;
	/// [start] The player's worlds (PlayerRun.cpp): the sessions of a program
	/// started without a scenario, unless Developer ()
	bool PlayerMode () const { return playerMode; }
	/// [basebuilder] M6: the focus vessel deleted or destroyed with no other (intact,
	/// focusable) vessel to fly: the world's last ship lost (the session goes on)
	bool LastShipLost () const;
	/// [basebuilder] M6: a new ship asked for (the launch dialog; preset: a base chosen in it)
	void OpenLaunch (const class Base *preset = nullptr);
	/// [basebuilder] M6: a ship asked for and none launched since
	bool LaunchRequested () const { return launchRequested; }
	void LaunchDone () { launchRequested = false; }
	class MfdWindows *GetMfdWindows () const { return mfdWindows.get(); }
	/// The transfer planner of a vessel (created on request)
	transfer::Planner *TransferPlanner (Vessel *v, bool create = true);
	class Replay *GetReplay () const { return replay; }

	// Onscreen annotation
	inline oapi::ScreenAnnotation *SNotePB() const { return snote_playback; }
	inline DWORD nAnnotation () const { return nsnote; }
	inline const oapi::ScreenAnnotation *Annotation (DWORD i) const { return snote[i]; }
	oapi::ScreenAnnotation *CreateAnnotation (bool exclusive, double size, COLORREF col);
	/// A message as a flight event banner (flightevent::Post for a level, a
	/// detail and a key hint)
	void ShowInfoMessage (const char *msg, double duration = 5.0);
	// a short message on screen for duration seconds (system time), and in the log
	bool DeleteAnnotation (oapi::ScreenAnnotation *sn);

	// File locations - THESE FUNCTIONS ARE NOT THREADSAFE!
	inline char *ConfigPath (const char *name) { return pConfig->ConfigPath (name); }
	inline char *MeshPath   (const char *name) { return pConfig->MeshPath (name); }
	inline char *TexPath    (const char *name, const char *ext = 0)
		{ return pConfig->TexPath (name, ext); }
	inline char *HTexPath   (const char *name, const char *ext = 0)
		{ return pConfig->HTexPath (name, ext); }
	inline const char *ScnPath    (const char *name) { return pConfig->ScnPath (name); }

	FILE *OpenTextureFile (const char *name, const char *ext);
	// return texture file handle. Searches in hightex and standard directories

	SURFHANDLE RegisterExhaustTexture (char *name);

	// Controls (ControlsHost.cpp)
	ControlsHost &Controls () { return *m_controls; }
	/// Do a function (Config/Controls/Functions.cfg) as if its key were pressed: the
	/// focus ship's if it has one, else the game's. always: also while paused
	bool DoFunction (const std::string &id, bool always = false);
	/// Turning and moving by keys at the same time (a layout without an RCS mode)
	bool TurnAndMove () const;
	/// Esc: close what is open, else the flight menu
	void FlightMenu ();
	/// The save quick load opens (the world's newest good quicksave, else its newest good save; "": none)
	std::string SaveToLoad () const;
	double QuickLoadHeld () const;              // how far its key has been held, 0..1

	bool ActivateRoughType();   // suppress font smoothing
	bool DeactivateRoughType(); // re-enable font smoothing

	// Flight recorder
	char *FRsysname;             // system event playback name
	std::ifstream *FRsys_stream; // system event playback file
	double frec_sys_simt;        // system event timer
	PlaybackEditor *FReditor;    // playback editor instance
	bool ToggleRecorder (bool force = false, bool append = false, const char *name = nullptr); // (name: the recording's; default the dialog's or the scenario's)
	void EndPlayback ();
	inline int RecorderStatus() const { return (bRecord ? 1 : bPlayback ? 2 : 0); }
	inline bool IsPlayback() const { return bPlayback; }
	const char *GetDefRecordName (void) const;
	void FRecorder_Reset ();
	// reset flight recorder status
	bool FRecorder_PrepareDir (const char *fname, bool force);
	// clear the flight recording directory
	void FRecorder_Activate (bool active, const char *fname, bool append = false);
	// activate the flight recorder
	void FRecorder_SaveEvent (const char *event_type, const char *event);
	// save a system event
	void FRecorder_OpenPlayback (const char *scname);
	// open system playback file
	void FRecorder_ClosePlayback ();
	// close system playback file
	void FRecorder_SuspendPlayback ();
	// closes the system event stream (for on-the-fly editing)
	void FRecorder_RescanPlayback ();
	// re-read the system event stream up to current playback time
	// (for on-the-fly editing)
	void FRecorder_Play ();
	// scan system playback file to current sim time
	void FRecorder_ToggleEditor ();
	// toggle the playback editor

	typedef struct {
		char *label;
		char *desc;
		int id;
		CustomFunc func;
		void *context;
	} CUSTOMCMD;

	struct CUSTOMMENUCMD {
		std::string label;
		std::string imagepath;
		int id;
		CustomFunc func;
		void *context;

		CUSTOMMENUCMD(const char *lbl, const char *ip, int n, CustomFunc f, void *ctx):label(lbl),imagepath(ip),id(n),func(f),context(ctx){}
	};

	TimeJumpData tjump;

	DWORD RegisterCustomCmd (char *label, char *desc, CustomFunc func, void *context);
	bool UnregisterCustomCmd (int cmdId);

	int RegisterMenuCmd (const char *label, const char *imagepath, CustomFunc func, void *context = NULL);
	void UnregisterMenuCmd (int cmdId);

	MeshManager     meshmanager;    // global mesh manager

	// Load a mesh from file, and store it persistently in the mesh manager
	const Mesh *LoadMeshGlobal (const char *fname);
	const Mesh *LoadMeshGlobal (const char *fname, LoadMeshClbkFunc fClbk);
	/// The meshes and textures of ship classes a player is about to choose from, loaded in the
	/// background: of those whose configuration asks for it (ReadAhead = <folder of Meshes and
	/// Textures>, ReadAheadHull = <its mesh with the hull>)
	void ReadShipsAhead (const std::vector<std::string> &classes);

	// graphics client shortcuts
	inline SURFHANDLE LoadTexture (const char *fname, DWORD flags = 0)
	{ return (gclient ? gclient->clbkLoadTexture (fname, flags) : NULL); }

	//inline SURFHANDLE CreateSurface (DWORD w, DWORD h, DWORD attrib)
	//{ return (gclient ? gclient->clbkCreateSurfaceEx (w, h, attrib) : NULL); }

	//inline SURFHANDLE CreateTexture (DWORD w, DWORD h)
	//{ return (gclient ? gclient->clbkCreateTexture (w, h) : NULL); }

	inline bool ReleaseSurface (SURFHANDLE surf)
	{ return (gclient ? gclient->clbkReleaseSurface (surf) : false); }

	inline bool SetSurfaceColourKey (SURFHANDLE surf, DWORD ckey)
	{ return (gclient ? gclient->clbkSetSurfaceColourKey (surf, ckey) : false); }

	inline DWORD GetDeviceColour (BYTE r, BYTE g, BYTE b)
	{ return (gclient ? gclient->clbkGetDeviceColour (r, g, b) : 0); }

	inline bool Blt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD flag = 0)
	{ return (gclient ? gclient->clbkBlt (tgt, tgtx, tgty, src, flag) : false); }

	inline bool Blt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD srcx, DWORD srcy, DWORD w, DWORD h, DWORD flag = 0)
	{ return (gclient ? gclient->clbkBlt (tgt, tgtx, tgty, src, srcx, srcy, w, h, flag) : false); }

	inline bool FillSurface (SURFHANDLE surf, DWORD col)
	{ return (gclient ? gclient->clbkFillSurface (surf, col) : false); }

	inline bool FillSurface (SURFHANDLE surf, DWORD tgtx, DWORD tgty, DWORD w, DWORD h, DWORD col)
	{ return (gclient ? gclient->clbkFillSurface (surf, tgtx, tgty, w, h, col) : false); }

	inline HDC GetSurfaceDC (SURFHANDLE surf)
	{ return (gclient ? gclient->clbkGetSurfaceDC (surf) : NULL); }

	inline void ReleaseSurfaceDC (SURFHANDLE surf, HDC hDC)
	{ if (gclient) gclient->clbkReleaseSurfaceDC (surf, hDC); }

	bool SendKbdBuffered(DWORD key, DWORD *mod = 0, DWORD nmod = 0, bool onRunningOnly = false);
	// Simulate a buffered keypress with an optional list of modifier keys

	bool SendKbdImmediate(char kstate[256], bool onRunningOnly = false);
	// Simulate an immediate key state

	void OnOptionChanged(DWORD cat, DWORD item = 0);

#ifndef _WIN32
	// User input passed in by the graphics client (see Orbitersdk/include/posix/OrbiterInput.h)
	void PlatformKey (DWORD key, bool down);
	void PlatformMouse (UINT event, DWORD state, int x, int y);
	void PlatformFocus (bool active) { bActive = active; }
	void PlatformCloseRequest () { bPlatformClose = true; }
	/// Close the session and launch a scenario at once (Restart, Load
	/// quicksave): the session loop starts it next
	void RequestRelaunch (const std::string &scenario, bool keepRoot = false) { relaunch = scenario; relaunchRoot = keepRoot ? rootScenario : std::string (); bPlatformClose = true; }
	/// The scenario the player launched (a quicksave loaded from the flight
	/// menu keeps it: Restart goes back to it, its quicksaves are offered)
	/// [basebuilder] Save into the session's world (kind: "quick", "autosave"):
	/// the save's path, "" when not in a world or the save failed
	std::string SaveWorld (const char *kind);
	WorldSession &World () { return world; }
	baseedit::Editor &BaseEditor () { return baseEditor; } // [basebuilder]
	const basekit::Catalogue &Kit () const; // [basebuilder] the base-kit piece catalogue (read on first use)
	/// [basebuilder] Why the last launch started no session ("" it did); cleared by the call
	std::string TakeLaunchError () { std::string e; e.swap (lastLaunchError); return e; }
	const std::string &RootScenario () const { return rootScenario; }
	std::string TakeRelaunch () { std::string s; s.swap (relaunch); return s; }
	/// This scenario's newest quicksave ("Quicksave/<name> NNNN"; "" if none)
	std::string LatestQuicksave () const;
	/// End the session and the application (not back to the launchpad)
	void RequestExit () { bExitRequested = bPlatformClose = true; }
	class WorldShell *Shell () const { return worldShell; } ///< the world's map (null: not in a world of the player's)
	/// The mission's end: back to the player's world
	void RequestWorld () { toWorld = bPlatformClose = true; }
	/// The next session opens on its map (not in the ship)
	void OpenMapNext () { mapNext = true; }
	/// The world of the session deleted: once it has ended, without a save
	void RequestWorldDelete () { dropWorld = toWorld = bPlatformClose = true; }
	bool RenameWorld (const std::string &to, std::string &err);
	/// The session goes on in a new world that starts from this moment
	bool SaveWorldAs (const std::string &to, std::string &err);
	/// [edit] The world as it is now as a mission of the player's (Scenarios/My missions), with what it is about
	bool SaveMission (const std::string &name, const std::string &about, std::string &err);
	/// A mission's start as a world of its own: its first save ("": err says why not)
	std::string WorldFromMission (const std::string &scn, const std::string &title, std::string &err);
	bool PlatformMouseCaptured () const { return bKeepFocus; }
	bool IsBackdrop () const { return bBackdrop; }

private:
	void GamepadInput ();
	bool RunLaunchpad (std::string &scenario);  // false: exit the application
	bool RunBackdrop (std::string &scenario);   // the launchpad over a live scene; false: exit
	void RunSession (const std::string &scenario);
	void RunPlayer ();                          // [start] the player's worlds and missions, until the program ends (PlayerRun.cpp)
	bool RunScreen (ImGuiDialog &dlg, const std::function<bool ()> &done); // [start] a dialog without a session; false: the window was closed
	void MakeWorldShell ();                     // [start] as a world's session starts
	bool toWorld = false, mapNext = false, dropWorld = false; // [start]
	class WorldShell *worldShell = nullptr;     // [start]
	struct GroundWait { std::function<void ()> f; const Planet *planet = nullptr; double lng = 0, lat = 0; const Vessel *ship = nullptr; } groundWait;
	void GroundStep (); // (WhenGround)
	void RunCreator ();                         // [creator] the hangar and the flights started from it (Creator/HangarSession.cpp)
	bool RunHangar ();                          // [creator] the hangar's session; true: a flight asked for
	void ApplyVideoSettings ();                 // the window's size and mode from the configuration
	char platformKstate[256];                   // current key state
	std::vector<DIDEVICEOBJECTDATA> platformKbuf; // key events since the last frame
	bool bPlatformClose;                        // session end requested by the client
	bool bExitRequested = false;                // the application's end requested (flight menu)
	unsigned int padButtons = 0;                // gamepad buttons held in the last frame
	class PosixLaunchpad *m_pPosixLaunchpad = nullptr;
#endif

protected:
	HRESULT UserInput ();
	// Keys (ControlsHost.cpp)
	void KeysHeld    (char *real, char *simulated, bool running);
	void KeysPressed (char *kstate, DIDEVICEOBJECTDATA *dod, DWORD n, bool simulated);
	void ControlsToShip ();                     // ctrlTotal to the focus vessel
	void CameraKeys (const std::function<bool (const char*)> &held);
	void QuickLoad (bool held);
	std::unique_ptr<ControlsHost> m_controls;
	class ImGuiDialog *keysOverlay = nullptr;   // this ship's keys (ControlsUI.h; with a graphics client)
	void UserJoyInput_System (DIJOYSTATE2 *js);
	void UserJoyInput_OnRunning (DIJOYSTATE2 *js);
	bool MouseEvent (UINT event, DWORD state, DWORD x, DWORD y);
	bool BroadcastMouseEvent (UINT event, DWORD state, DWORD x, DWORD y);
	bool BroadcastImmediateKeyboardEvent (char *kstate);
	void BroadcastBufferedKeyboardEvent (char *kstate, DIDEVICEOBJECTDATA *dod, DWORD n);

	void BroadcastGlobalInit();

	bool BeginTimeStep (bool running);
	// Initialise the next frame time from the current system time. Returns true if
	// time was advanced or if running==false (paused). Returns false if not enough time
	// has passed since the current frame time (i.e. skip this update)

	void EndTimeStep (bool running);
	// Finish step update by copying next frame time data to current frame time data

	bool SessionLimitReached() const;
	// Return true if a session duration limit has been reached (frame limit/time limit, if any)

	void ModulePreStep ();
	void ModulePostStep ();
	VOID UpdateWorld ();

	void IncWarpFactor ();
	void DecWarpFactor ();
	// Increment/decrement time acceleration factor to next power of 10

	void ApplyWarpFactor ();
	// broadcast new warp factor to components and modules

	void UpdateShipWarp ();
	// Before a step: Orbiter's time acceleration from the ship-time warp
	double shipWarp = 0.0;

	void UpdateOrigin ();
	// Before a step: the global frame's origin near the focus in deep space,
	// back at the Solar System's barycentre elsewhere
	static int originSettle; // steps the world stays parked after the origin returned

    HRESULT InitDeviceObjects ();
	HRESULT RestoreDeviceObjects ();
    HRESULT DeleteDeviceObjects ();

private:
	std::unique_ptr<trajectory::Predictor> predictor; // (exists during a session)
	bool savingMission = false; // [edit] (the save being written is no world's)
	WorldBases worldBases; // [basebuilder] the bases the scenario carries (BEGIN_BASES)
	baseedit::Editor baseEditor; // [basebuilder] live base edits
	mutable basekit::Catalogue kit; // [basebuilder] Config/BaseKit/Catalogue.cfg
	mutable std::once_flag kitOnce;
	WorldSession world;    // [basebuilder] the world of the session (none: an ordinary scenario)
	bool playerMode = false;   // [start]
	bool ExitSave () const;    // [start]
	bool MayAutosave () const; // [start]
	std::string lastLaunchError; // [basebuilder] why the last launch did not start a session ("" it did)
	std::unique_ptr<audio::System> m_audio; // sound (Src/Orbiter/Audio)
	const Body     *predictTarget = nullptr;
	class MapView  *mapView = nullptr;      // map view and burn cue overlay (with a graphics client)
	class BuilderView *builderView = nullptr; // [basebuilder] the builder mode (with a graphics client)
	bool launchRequested = false; // [basebuilder] M6 (OpenLaunch called, no ship launched since)
	bool lostAsked = false;       // [basebuilder] M6 (this loss of the last ship asked for a new one)
	std::unique_ptr<class MfdWindows> mfdWindows; // MFD windows (with a graphics client)
	std::map<const Vessel*, std::unique_ptr<transfer::Planner>> planners; // transfer planners of vessels
	class Replay   *replay = nullptr;       // instant replay (with a graphics client)
	Config         *pConfig;
	State          *pState;
	orbiter::LaunchpadDialog *m_pLaunchpad;
	DialogManager  *pDlgMgr;
	orbiter::ConsoleNG* m_pConsole;    // The console window opened when Orbiter server is launched without a graphics client
	DInput         *pDI;
	HINSTANCE       hInst;         // orbiter instance handle
	HWND            hRenderWnd;    // render window handle (NULL if no render support)
	HWND            hBk;           // background window handle (demo mode only)
	BOOL            bRenderOnce;   // flag for single frame render request
	BOOL            bEnableLighting;
	bool			bUseStencil;   // render device provides stencil buffer (and user requests it)
	bool            bKeepFocus;    // disable focus switch on mouse move (during rotations)
	bool            bStartVideoTab; // Open Launchpad dialog on video tab
	bool            bWINEenv;      // we are running under Linux/WINE
	bool            ignorefirst;   // flag for first joystick action
	long            plZ4;          // previous joystick throttle setting
	int             video_skip_count; // count skipped frames for frame sequence capturing
	oapi::ScreenAnnotation **snote;// onscreen annotations
	DWORD           nsnote;        // number of annotations
	oapi::ScreenAnnotation *snote_playback;// onscreen annotation during playback
	ScriptInterface *script;
	INTERPRETERHANDLE hScnInterp;

	// render parameters (only used if graphics client is present)
	bool			bFullscreen;   // renderer in fullscreen mode
	DWORD           viewW, viewH;  // render viewport dimensions
	DWORD			viewBPP;       // render colour depth (bits per pixel)

	char            cfgpath[256];
	int             cfglen;
	char            simkstate[256];// accumulated simulated key state
	char            simkPending[256] = {}; // [catalogue] keys simulated (oapiSimulateImmediateKey) since the last input pass: held for it (UserInput clears simkstate first)

	std::chrono::time_point<std::chrono::steady_clock> time_prev;       // used for time step calculation
	std::chrono::time_point<std::chrono::steady_clock> time_suspend;    // used for time-skipping within a step
	bool            bActive;       // render window has focus
	bool            bAllowInput;   // allow input processing for the next frame even if render window doesn't have focus
	bool            bBackdrop = false; // a session shown behind the launchpad: not saved, no input, no overlays
	bool            bVisible;      // render window exists and is visible
	bool            bRunning;      // simulation is running
	bool            bRequestRunning; // pause/resume request
	bool            bSession;      // simulation session in progress
	BOOL            bEnableAtt;    // TRUE if manual attitude control (keyboard or joystick) is enabled
	bool            bRecord;       // true if flight is being recorded
	bool            bPlayback;     // true if flight is being played back
	bool            bCapture;      // capturing frame sequence is active
	bool            bFastExit;     // terminate on simulation end?
	bool            bSysClearType; // is cleartype enabled on the user's system?
	bool            bRoughType;    // font-smoothing disabled?

	// Manual joystick/keyboard attitude inputs
	DWORD ctrlJoystick[15];
	DWORD ctrlKeyboard[15];
	DWORD ctrlTotal[15];

	VOID SavePlaybackScn (const char *fname);

	// === The plugin module interface ===
	struct DLLModule {
		HINSTANCE hDLL;        // DLL instance handle
		oapi::Module* pModule; // pointer to module instance, if the plugin registered one
		std::string sName;     // DLL name
		bool bLocalAlloc;      // locally allocated; should be freed by Orbiter core
	};
	std::list<DLLModule> m_Plugin;

	oapi::Module *register_module;  // used during module registration
	friend OAPIFUNC void oapiRegisterModule (oapi::Module* module);

	/**
	 * \brief Load a list of plugin modules from a specific directory.
	 * \param path Module directory
	 * \param names List of module file names
	 */
	void LoadModules(const std::string& path, const std::list<std::string>& names);

	/**
	 * \brief Load all DLLs in a specific directory as plugin modules.
	 * \param Module directory
	 */
	void LoadModules(const std::string& path);

	/**
	 * \brief Load all plugins located in the Modules/Startup folder
	 */
	void LoadStartupModules();

	OPC_Proc FindModuleProc (HINSTANCE hDLL, const char *procname);
	// returns address of a procedure in a plugin module, or NULL if procedure not found

	// list of custom commands
	CUSTOMCMD *customcmd;
	DWORD ncustomcmd;
	friend class DlgFunction;

	// list of custom menu items
	std::vector<CUSTOMMENUCMD> menuitems;
	friend class DynamicMenuBar;

public:
	// external graphics client
	bool AttachGraphicsClient (oapi::GraphicsClient *gc);
	bool RemoveGraphicsClient (oapi::GraphicsClient *gc);
	inline oapi::GraphicsClient *GetGraphicsClient () { return gclient; }

private:
	oapi::GraphicsClient *gclient;       // external graphics client (renderer)
	OrbiterGraphics *oclient;            // inline graphics client
};

#endif // !ORBITER_H
