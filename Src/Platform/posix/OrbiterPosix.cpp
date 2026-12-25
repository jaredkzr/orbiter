// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Platform-specific parts of class Orbiter for non-Windows platforms.
//
// There is no launchpad: the scenario given on the command line
// (-s / --scenario) is launched directly. With a graphics client (loaded
// as a plugin, e.g. -p VulkanClient), the client owns the render window
// and passes user input to Orbiter (posix/OrbiterInput.h). Without one,
// Orbiter runs as a headless server controlled through the console.
// =======================================================================

#include "Orbiter.h"
#include <algorithm> // [catalogue]
#include "Log.h"
#include "State.h"
#include "Script.h"
#include "Mfd.h"
#include "Memstat.h"
#include "console_ng.h"
#include "Camera.h"
#include "Select.h"
#include "Vessel.h"
#include <cstdio>
#include <cstdlib>
#include "Platform.h"
#include "posix/OrbiterInput.h"
#include "LaunchpadPosix.h"
#include "WorldShell.h" // [start]
#include "Creator/Creator.h" // [creator]
#include "DlgMgr.h"
#include "Keymap.h"
#include "Replay.h"
#include "Audio/AudioSystem.h"
#include "Pane.h"
#include "BuilderView.h" // [basebuilder]
#include "imgui.h"
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <string>

extern Pane *g_pane;
#include <thread>

extern const TCHAR *MasterConfigFile;
extern Orbiter *g_pOrbiter;
extern Camera *g_camera;
extern Vessel *g_focusobj;
extern Select *g_select;
extern InputBox *g_input;
extern TimeData td;

// =======================================================================

HRESULT Orbiter::Create (HINSTANCE hInstance)
{
	hInst = hInstance;
	bWINEenv = false;

	// parameter manager - parses from master config file
	pConfig->Load (MasterConfigFile);
	strcpy (cfgpath, pConfig->CfgDirPrm.ConfigDir);   cfglen = strlen (cfgpath);

	HRESULT hr;
	if (FAILED (hr = pDI->Create (hInstance))) return hr;

	m_controls = std::make_unique<ControlsHost> (pConfig);

	pState = new State(); TRACENEW

	if (pConfig->CfgCmdlinePrm.bFastExit)
		SetFastExit (true);

	Instrument::RegisterBuiltinModes();

	script = new ScriptInterface(this); TRACENEW

	// preload modules from command line requests
	LoadModules ("Modules\\Plugin", pConfig->CfgCmdlinePrm.LoadPlugins);

	// preload active plugin modules
	LoadModules ("Modules\\Plugin", pConfig->GetActiveModules());

	// preload startup plugin modules
	LoadStartupModules();

	// the launchpad (no scenario on the command line) needs a graphics client
	if (!gclient && pConfig->CfgCmdlinePrm.LaunchScenario.empty())
		LoadModule ("Modules\\Plugin", "VulkanClient");

	bSysClearType = false;
	memstat = new MemStat;

	// sound (on the device with a graphics client)
	m_audio = std::make_unique<audio::System> (this);
	m_audio->Start (gclient != nullptr);

	return S_OK;
}

//-----------------------------------------------------------------------------
// Name: Run()
// Desc: Run the simulation session for the scenario requested on the command
//       line until the session is closed.
//-----------------------------------------------------------------------------
INT Orbiter::Run ()
{
	// Without a scenario on the command line, the launchpad selects one (in
	// the graphics client's window); sessions then return to it.
	std::string scenario = pConfig->CfgCmdlinePrm.LaunchScenario;
	bool launchpad = scenario.empty();
	if (launchpad && !gclient) {
		fprintf (stderr, "Orbiter: no scenario specified. Use -s <scenario> or --scenario=<scenario>,\n"
		                 "or load a graphics client (-p VulkanClient) for the launchpad.\n"
		                 "Run with --help for a list of options.\n");
		return 1;
	}

	memset (platformKstate, 0, sizeof(platformKstate));
	bPlatformClose = false;

	// [start] a player's program: their worlds, no launcher
	if (launchpad && !Developer ()) {
		RunPlayer ();
		const char *ns = getenv ("ORBITER_NO_SAVE");
		if (!(ns && *ns == '1')) pConfig->Write ();
		return 0;
	}

	// (the launchpad over a live scene, unless switched off; ORBITER_LAUNCHPAD_BACKDROP=0 for tests)
	auto backdrop = [this]() {
		const char *e = getenv ("ORBITER_LAUNCHPAD_BACKDROP");
		if (e && *e) return *e != '0';
		return pConfig->CfgUIPrm.bLaunchpadBackdrop;
	};

	int nsession = 0;
	std::string next; // (Restart, Load quicksave: launched at once, launchpad or not)
	do {
		if (!next.empty ()) scenario = next, next.clear ();
		else if (!creator::Requested () && launchpad && !(backdrop () ? RunBackdrop (scenario) : RunLaunchpad (scenario))) break;
		if (creator::Requested ()) { RunCreator (); continue; } // [creator] the hangar (the launchpad's Create page)
		RunSession (scenario);
		next = TakeRelaunch ();
		if (launchpad) printf ("Launchpad: session %d closed\n", ++nsession);
	} while ((launchpad || !next.empty ()) && !bFastExit && !bExitRequested);

	if (m_pPosixLaunchpad) {
		delete m_pPosixLaunchpad;
		m_pPosixLaunchpad = nullptr;
	}
	const char *noSave = getenv ("ORBITER_NO_SAVE");
	if (!(noSave && *noSave == '1')) pConfig->Write (); // (tests: ORBITER_NO_SAVE=1)
	return 0;
}

//-----------------------------------------------------------------------------
// Name: RunSession()
// Desc: Run a simulation session until it is closed. Without a graphics
//       client, the console controls the session.
//-----------------------------------------------------------------------------
void Orbiter::RunSession (const std::string &scenario)
{
	Launch (scenario.c_str());
	if (playerMode && bSession && world.Active ()) MakeWorldShell (); // [start]

	while (bSession) {
		if (worldShell) { // [start]
			worldShell->Step ();
			if (bRunning && !worldShell->IsOn ()) world.SetChanged ();
			if (worldShell->IsOn () && builderView && builderView->IsOn ()) world.SetChanged ();
		}
		if (bAllowInput) bActive = true, bAllowInput = false;
		if (BeginTimeStep (bRunning)) {
			UpdateWorld();
			EndTimeStep (bRunning); // the graphics client processes window events in clbkUpdate
			if (!bSession) break;   // (closed on reaching a session limit)
			if (bVisible) {
				if (bActive) UserInput ();
				Render3DEnvironment (replay && replay->Exporting()); // (no user interface in exported frames)
			} else if (bRunning && g_focusobj && std::any_of (simkPending, simkPending + 256, [](char c) { return c != 0; })) {
				// [catalogue] no render window: the keys a script simulated (a test's pilot holding a key) still act
				memcpy (simkstate, simkPending, 256);
				memset (simkPending, 0, 256);
				char none[256] = {};
				if (!BroadcastImmediateKeyboardEvent (simkstate)) KeysHeld (none, simkstate, true);
				memset (simkstate, 0, 256);
			}
			if (bRunning && bCapture) {
				CaptureVideoFrame ();
			}
		}
		if (m_pConsole)
			m_pConsole->ParseCmd();
		if (bPlatformClose) { // render window closed
			bPlatformClose = false;
			PreCloseSession ();
			CloseSession ();
		} else if (!bRunning && !bVisible) // don't spin while paused
			std::this_thread::sleep_for (std::chrono::milliseconds (10));
	}
}

//-----------------------------------------------------------------------------
// Name: RunLaunchpad()
// Desc: Show the launchpad until the user launches a scenario (returned in
//       `scenario`) or exits (returns false)
//-----------------------------------------------------------------------------
namespace {
	// the launchpad as a dialog of the dialog manager, which runs the ImGui frame
	class LaunchpadDlg : public ImGuiDialog {
	public:
		LaunchpadDlg (PosixLaunchpad *lp, bool backdrop = false): ImGuiDialog ("Launchpad"), lp(lp), backdrop(backdrop) { active = true; }
		void Display () override { action = lp->Draw (backdrop); }
		void OnDraw () override {}
		PosixLaunchpad *lp;
		bool backdrop;
		PosixLaunchpad::Action action = PosixLaunchpad::NONE;
	};

	// the scene behind the launchpad
	const char *BACKDROP_SCENARIO = "Config/Launchpad/Backdrop.scn";
	// the camera sways around the vessel: amplitude [rad] and period [s]
	// (a steady turn would take the planet out of view: the track camera
	// turns in the vessel's frame)
	constexpr double BACKDROP_SWAY = 0.35, BACKDROP_PERIOD = 180.0;
}

bool Orbiter::RunLaunchpad (std::string &scenario)
{
	if (!m_pPosixLaunchpad) m_pPosixLaunchpad = new PosixLaunchpad (this);
	else m_pPosixLaunchpad->Refresh ();

	DialogManager *dlg = new DialogManager (this, NULL); // (ImGui context)
	LaunchpadDlg lpdlg (m_pPosixLaunchpad);
	dlg->AddEntry (&lpdlg);
	PosixLaunchpad::Action action = PosixLaunchpad::NONE;
	auto next = std::chrono::steady_clock::now();
	while (action == PosixLaunchpad::NONE || action == PosixLaunchpad::PREVIEW) { // (no scene to preview in)
		gclient->clbkUpdate (false); // window events
		platformKbuf.clear();
		if (bPlatformClose) { // window closed
			bPlatformClose = false;
			action = PosixLaunchpad::EXIT;
			break;
		}
		dlg->ImGuiNewFrame ();
		action = lpdlg.action;
		gclient->clbkRenderScene ();
		gclient->clbkImGuiRenderDrawData ();
		gclient->clbkDisplayFrame ();
		if (m_audio) m_audio->Idle (); // (the music)
		// (at most 60 frames per second, e.g. without vertical sync)
		next += std::chrono::microseconds (16667);
		auto now = std::chrono::steady_clock::now();
		if (next > now) std::this_thread::sleep_until (next);
		else next = now;
	}
	m_pPosixLaunchpad->ReleaseResources ();
	dlg->DelEntry (&lpdlg);
	delete dlg;

	if (action == PosixLaunchpad::HANGAR) return true; // [creator] (creator::Requested: the hangar next)
	if (action != PosixLaunchpad::LAUNCH) return false;
	scenario = m_pPosixLaunchpad->Scenario ();
	ApplyVideoSettings ();
	return true;
}

void Orbiter::ApplyVideoSettings ()
{
	// video settings for the render window
	const CFG_DEVPRM &d = pConfig->CfgDevPrm;
	gclient->VideoData.fullscreen = d.bFullscreen;
	gclient->VideoData.winw = (int)d.WinW;
	gclient->VideoData.winh = (int)d.WinH;
}

//-----------------------------------------------------------------------------
// Name: RunBackdrop()
// Desc: The launchpad over a live scene: a session of its own (not saved, no
//       input, no overlays), closed when a scenario is launched (returned in
//       `scenario`) or the application exits (returns false)
//-----------------------------------------------------------------------------
bool Orbiter::RunBackdrop (std::string &scenario)
{
	std::error_code ec;
	std::string scn = std::filesystem::absolute (BACKDROP_SCENARIO, ec).string();
	if (ec || !std::filesystem::exists (scn)) return RunLaunchpad (scenario);

	if (!m_pPosixLaunchpad) m_pPosixLaunchpad = new PosixLaunchpad (this);
	else m_pPosixLaunchpad->Refresh ();

	// (the scene: the backdrop's, or the scenario the builder asks to see -
	// a session each, the launchpad over it)
	PosixLaunchpad::Action action;
	for (;;) {
		ApplyVideoSettings ();
		bBackdrop = true;
		Launch (scn.c_str());
		LaunchpadDlg lpdlg (m_pPosixLaunchpad, true);
		pDlgMgr->AddEntry (&lpdlg);
		pDlgMgr->SetExclusive (&lpdlg);

		action = PosixLaunchpad::NONE;
		while (bSession && action == PosixLaunchpad::NONE) {
			if (BeginTimeStep (bRunning)) {
				UpdateWorld ();
				EndTimeStep (bRunning); // (window events)
				if (!bSession) break;
				platformKbuf.clear (); // (keys go to the launchpad only)
				{
					double w = 2.0 * PI / BACKDROP_PERIOD;
					oapiCameraRotAzimuth (BACKDROP_SWAY * w * std::cos (w * td.SysT1) * td.SysDT);
				}
				Render3DEnvironment ();
				action = lpdlg.action;
			}
			if (bPlatformClose) {
				bPlatformClose = false;
				action = PosixLaunchpad::EXIT;
			}
		}
		if (action == PosixLaunchpad::LAUNCH) {
			// the loading screen, shown while the scenario loads (frames in flight: twice)
			m_pPosixLaunchpad->SetLoading (true);
			for (int i = 0; i < 2; i++) Render3DEnvironment ();
			m_pPosixLaunchpad->SetLoading (false);
		}
		// (the session may have ended by itself, e.g. at --maxframes: then it
		// is gone with its dialog manager, and the application exits)
		if (!bSession && action == PosixLaunchpad::NONE) action = PosixLaunchpad::EXIT;
		if (pDlgMgr) {
			pDlgMgr->SetExclusive (nullptr);
			pDlgMgr->DelEntry (&lpdlg);
		}
		m_pPosixLaunchpad->ReleaseResources ();
		if (bSession) {
			PreCloseSession ();
			CloseSession ();
		}
		bBackdrop = false;
		if (action != PosixLaunchpad::PREVIEW) break;
		if (std::filesystem::exists (m_pPosixLaunchpad->PreviewScenario (), ec)) scn = m_pPosixLaunchpad->PreviewScenario ();
	}

	if (action == PosixLaunchpad::HANGAR) return true; // [creator] (creator::Requested: the hangar next)
	if (action != PosixLaunchpad::LAUNCH) return false;
	scenario = m_pPosixLaunchpad->Scenario ();
	ApplyVideoSettings ();
	return true;
}

void Orbiter::ScreenToClient (POINT *pt) const
{
}

void Orbiter::TerminateOnError ()
{
	LogOut (">>> TERMINATING <<<");
	fprintf (stderr, "Orbiter: terminating after critical error. See Orbiter.log for details.\n");
	// (at once: called on any thread - a script's - exit's destructors and
	// handlers ran there while the others went on: a hang or a crash. The
	// log is written a line at a time)
	fflush (nullptr);
	_Exit (1);
}

void Orbiter::UpdateServerWnd (HWND hWnd)
{
}

void Orbiter::InitRotationMode ()
{
	bKeepFocus = true;
}

void Orbiter::ExitRotationMode ()
{
	bKeepFocus = false;
}

//-----------------------------------------------------------------------------
// Name: UserInput()
// Desc: Process keyboard input passed in by the graphics client, in the same
//       way as DirectInput keyboard data on Windows. Mouse events are handled
//       when they are reported (PlatformMouse).
//-----------------------------------------------------------------------------
HRESULT Orbiter::UserInput ()
{
	DWORD i;
	bool skipkbd = false;

	if (m_controls->Listening ()) { // (a key is being chosen in the settings)
		for (const DIDEVICEOBJECTDATA &k : platformKbuf) m_controls->Hear (k.dwOfs, (k.dwData & 0x80) != 0, platformKstate);
		platformKbuf.clear ();
		memset (simkstate, 0, 256);
		for (i = 0; i < 15; i++) ctrlKeyboard[i] = ctrlJoystick[i] = ctrlTotal[i] = 0;
		ControlsToShip ();
		return S_OK;
	}

	if (worldShell && worldShell->TakesInput ()) { // [start] (the map has the keys; the ship under it holds still)
		controls::Table::Context at;
		at.place = controls::MAP;
		const bool typing = ImGui::GetIO ().WantTextInput;
		for (const DIDEVICEOBJECTDATA &k : platformKbuf)
			if ((k.dwData & 0x80) && !typing && k.dwOfs < 256)
				if (const controls::Function *f = m_controls->player.Pressed ((uint8_t)k.dwOfs, platformKstate, at)) worldShell->Do (f->id);
		platformKbuf.clear ();
		const controls::Function *load = m_controls->player.Find ("load");
		QuickLoad (load && !typing && m_controls->player.Held (*load, platformKstate, at));
		memset (simkPending, 0, 256);
		for (i = 0; i < 15; i++) ctrlKeyboard[i] = ctrlJoystick[i] = ctrlTotal[i] = 0;
		DIJOYSTATE2 js;
		pDI->PollJoystick (&js);
		const OAPI_CONTROLLERSTATE *pad = pDI->Gamepad ();
		const unsigned int now = pad ? pad->buttons[0] : 0, hit = now & ~padButtons;
		padButtons = now;
		if (hit & ((1u << OAPI_PAD_A) | (1u << OAPI_PAD_START))) worldShell->PadPrimary ();
		if (hit & (1u << OAPI_PAD_B)) worldShell->PadBack ();
		ControlsToShip ();
		return S_OK;
	}

	memset(simkstate, 0, 256);
	for (i = 0; i < 15; i++) ctrlKeyboard[i] = ctrlJoystick[i] = 0; // reset keyboard and joystick attitude requests

	// skip keyboard if dialogs are open
	if ((g_input && g_input->IsActive()) ||
	    (g_select && g_select->IsActive())) skipkbd = true;

	ImGuiIO& io = ImGui::GetIO();
	bool imguiWantsKeyboard = io.WantCaptureKeyboard &&
		(pConfig->CfgUIPrm.MouseFocusMode == 0 || ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive ());

	// keys held
	char buffer[256], sim[256], real[256] = {};
	memcpy (buffer, platformKstate, 256);
	if (!imguiWantsKeyboard) memcpy (real, buffer, 256);
	// [catalogue] keys a script simulated during the step (oapiSimulateImmediateKey): this pass's too
	memcpy (sim, simkPending, 256);
	memset (simkPending, 0, 256);
	for (i = 0; i < 256; i++) simkstate[i] = real[i] | sim[i];
	// a field of an MFD display is being edited: it takes the keys
	bool mfdEdit = g_pane && g_pane->MFDEditing ();
	bool build = builderView && builderView->TakesKeys (); // [basebuilder] (Delete, E: the builder's, not the ship's)
	bool consume = mfdEdit || build || BroadcastImmediateKeyboardEvent (simkstate);
	for (i = 0; i < 256; i++) real[i] &= simkstate[i], sim[i] &= simkstate[i]; // (what an add-on has taken out)
	if (!skipkbd && !consume) KeysHeld (real, sim, bRunning);

	// buffered key events
	DWORD nItems = (DWORD)platformKbuf.size();
	if (nItems && !imguiWantsKeyboard && mfdEdit) {
		for (DWORD k = 0; k < nItems; k++)
			if (platformKbuf[k].dwData & 0x80) g_pane->MFDEditKey (platformKbuf[k].dwOfs);
	} else if (nItems && build && !io.WantTextInput) { // (also over the builder's own window: only a text field keeps them)
		KeysPressed (buffer, platformKbuf.data(), nItems, false);
	} else if (nItems && !imguiWantsKeyboard) {
		BroadcastBufferedKeyboardEvent (buffer, platformKbuf.data(), nItems);
		if (!skipkbd) KeysPressed (buffer, platformKbuf.data(), nItems, false);
	} else if (nItems && !skipkbd && !io.WantTextInput) { // a window has the keyboard: the function keys open and close windows all the same
		std::vector<DIDEVICEOBJECTDATA> fkeys;
		for (const DIDEVICEOBJECTDATA &k : platformKbuf)
			if ((k.dwOfs >= OAPI_KEY_F1 && k.dwOfs <= OAPI_KEY_F10) || k.dwOfs == OAPI_KEY_F11 || k.dwOfs == OAPI_KEY_F12) fkeys.push_back (k);
		if (!fkeys.empty ()) KeysPressed (buffer, fkeys.data (), (DWORD)fkeys.size (), false);
	}
	platformKbuf.clear();

	for (i = 0; i < 15; i++) ctrlTotal[i] = ctrlKeyboard[i]; // update attitude requests

	// joystick input
	DIJOYSTATE2 js;
	if (pDI->PollJoystick (&js)) {
		UserJoyInput_System (&js);                  // general joystick functions
		if (bRunning) UserJoyInput_OnRunning (&js); // joystick vessel control functions
		for (i = 0; i < 15; i++) ctrlTotal[i] += ctrlJoystick[i]; // update thrust requests
	}
	GamepadInput ();

	g_camera->UpdateMouse();

	// apply manual attitude control
	ControlsToShip ();

	return S_OK;
}

//-----------------------------------------------------------------------------
// Name: GamepadInput()
// Desc: Gamepad functions beyond the joystick axes (see DInput::PollJoystick:
//       left stick pitch and bank, shoulder buttons yaw): the right stick
//       rotates the camera, the triggers set the main engine level and the
//       buttons select functions, as their keys in the key map would.
//-----------------------------------------------------------------------------
void Orbiter::GamepadInput ()
{
	const OAPI_CONTROLLERSTATE *pad = pDI->Gamepad ();
	if (!pad) {
		padButtons = 0;
		return;
	}
	auto Axis = [&](int i, double dz) {
		double v = pad->axis[i], a = fabs (v);
		return a <= dz ? 0.0 : copysign ((std::min (a, 1.0) - dz) / (1.0 - dz), v);
	};

	// right stick: camera rotation (up to 1.5 rad/s)
	double rx = Axis (OAPI_PAD_RIGHTX, 0.15), ry = Axis (OAPI_PAD_RIGHTY, 0.15);
	if (rx || ry)
		g_camera->Rotate (1.5 * rx * fabs (rx) * td.SysDT, -1.5 * ry * fabs (ry) * td.SysDT, true);

	// triggers: main (and retro) engine level, up to 0.5 per second
	double th = Axis (OAPI_PAD_RTRIGGER, 0.05) - Axis (OAPI_PAD_LTRIGGER, 0.05);
	if (th && bRunning)
		g_focusobj->IncMainRetroLevel (0.5 * th * td.SimDT);

	// buttons: functions on press
	// (A stops the rotation in the Orbiter layout; in the other one it holds the attitude, as T does)
	const bool hold = m_controls->HasHold ();
	const struct { int button; const char *id; } map[] = {
		{ OAPI_PAD_A,          hold ? "hold_attitude" : "stop_rotation" },
		{ OAPI_PAD_B,          "rcs_mode" },
		{ OAPI_PAD_X,          "hud_mode" },
		{ OAPI_PAD_Y,          "view" },
		{ OAPI_PAD_START,      "pause" },
		{ OAPI_PAD_BACK,       "menu_bar" },
		{ OAPI_PAD_LSTICK,     "level" },
		{ OAPI_PAD_RSTICK,     "view_reset" },
		{ OAPI_PAD_DPAD_UP,    "time_faster" },
		{ OAPI_PAD_DPAD_DOWN,  "time_slower" },
		{ OAPI_PAD_DPAD_LEFT,  "prograde" },
		{ OAPI_PAD_DPAD_RIGHT, "retrograde" },
	};
	unsigned int pressed = pad->buttons[0] & ~padButtons;
	padButtons = pad->buttons[0];
	for (const auto &m : map)
		if (pressed & (1u << m.button))
			if (strcmp (m.id, "hud_mode") || g_camera->IsInternal ()) DoFunction (m.id, true);
}

// =======================================================================
// User input passed in by the graphics client

void Orbiter::PlatformKey (DWORD key, bool down)
{
	if (key >= 256) return;
	platformKstate[key] = (down ? (char)0x80 : 0);
	DIDEVICEOBJECTDATA dod = {};
	dod.dwOfs = key;
	dod.dwData = (down ? 0x80 : 0);
	dod.dwTimeStamp = timeGetTime();
	platformKbuf.push_back (dod);
}

void Orbiter::PlatformMouse (UINT event, DWORD state, int x, int y)
{
	if (!bSession) return;
	if (event != WM_MOUSEWHEEL)
		orbiter::platform::SetMousePos (x, y);
	ImGuiIO& io = ImGui::GetIO();
	if (io.WantCaptureMouse && !bKeepFocus) return;
	if (worldShell && worldShell->TakesInput ()) return; // [start]
	if (bBackdrop) return; // (the scene behind the launchpad takes no input)
	MouseEvent (event, state, x, y);
}

DLLEXPORT void oapiInputKey (DWORD key, bool down)
{
	g_pOrbiter->PlatformKey (key, down);
}

DLLEXPORT void oapiInputMouseButton (UINT event, int x, int y)
{
	g_pOrbiter->PlatformMouse (event, 0, x, y);
}

DLLEXPORT void oapiInputMouseMove (int x, int y, int dx, int dy)
{
	orbiter::platform::AddMouseMotion (dx, dy);
	g_pOrbiter->PlatformMouse (WM_MOUSEMOVE, 0, x, y);
}

DLLEXPORT void oapiInputMouseWheel (int delta, int x, int y)
{
	g_pOrbiter->PlatformMouse (WM_MOUSEWHEEL, MAKEWPARAM (0, (WORD)(short)delta), x, y);
}

DLLEXPORT void oapiInputFocus (bool active)
{
	g_pOrbiter->PlatformFocus (active);
}

DLLEXPORT void oapiInputCloseRequest ()
{
	g_pOrbiter->PlatformCloseRequest ();
}

DLLEXPORT bool oapiInputMouseCaptured ()
{
	return g_pOrbiter->PlatformMouseCaptured ();
}

bool Orbiter::ActivateRoughType ()
{
	return false;
}

bool Orbiter::DeactivateRoughType ()
{
	return false;
}
