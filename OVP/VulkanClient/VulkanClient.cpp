// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#define ORBITER_MODULE
#include "VulkanClient.h"
#include "Fsr.h"
#include "GfxSettings.h"
#include "Fsr4.h"
#include "SkySettings.h"
#include "Scene.h"
#include "VObjects.h"
#include "VkMesh.h"
#include "Input.h"
#include "posix/OrbiterInput.h"
#include "ImageIO.h"
#include "Draw2D.h"
#include "Sketchpad.h"
#include "Fonts.h"
#include "Particles.h"
#include "ParticleStream.h"
#include "PostFX.h"
#include "Plumes.h"
#include "Fireball.h"
#include "PerfLog.h"
#include "PlanetSurface.h"
#include "PerfSensors.h"
#include <array>
#include <cmath>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_vulkan.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <cstdlib>
#include <future>
#include <atomic>
#include <cstring>
#include <cfloat>
#include <thread>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <csignal>
#include <unistd.h>

static VulkanClient *g_client = nullptr;

// ======================================================================
// Module entry points

DLLCLBK void InitModule (HINSTANCE hDLL)
{
	g_client = new VulkanClient (hDLL);
	if (!oapiRegisterGraphicsClient (g_client)) {
		delete g_client;
		g_client = nullptr;
	}
}

DLLCLBK void ExitModule (HINSTANCE hDLL)
{
	if (g_client) {
		oapiUnregisterGraphicsClient (g_client);
		delete g_client;
		g_client = nullptr;
	}
}

// ======================================================================

VulkanClient::VulkanClient (HINSTANCE hInstance)
	: GraphicsClient (hInstance)
{
}

VulkanClient::~VulkanClient ()
{
	Teardown ();
	if (window) SDL_DestroyWindow (window);
	SDL_Quit();
}

void VulkanClient::Teardown ()
{
	for (auto &w : writers) w.wait ();
	writers.clear ();
	CloseVideo ();
	if (frameTimes) { fclose (frameTimes); frameTimes = nullptr; }
	// Must run before process exit: once the driver library has been
	// finalised, Vulkan objects can no longer be destroyed.
	if (ready) DeleteStreams (true); // (their particles live in the scene's pool)
	scene.reset();
	if (!ready) return;
	ctx.Drain();       // deferred releases still refer to texture manager resources
	r2d->Shutdown();
	r2d.reset();
	postfx->Shutdown();
	postfx.reset();
	fonts.reset();
	ctx.Drain();
	texmgr.Shutdown();
	ctx.Shutdown();
	ready = false;
}

bool VulkanClient::clbkInitialise ()
{
	if (!GraphicsClient::clbkInitialise ()) return false;
	vkc::Gfx ().Load (); // (the graphics settings)
	// the sky's data are required (ORBITER_VK_SKY=0: no sky, for tests)
	const char *noSky = getenv ("ORBITER_VK_SKY");
	if (!noSky || atoi (noSky)) {
		std::vector<std::string> missing = SkySettings::MissingData ();
		for (auto &m : missing)
			oapiWriteLogError ("VulkanClient: missing sky data: %s (built by Utils/SkyKit)", m.c_str ());
		if (missing.size ()) return false;
	}
	oapiSurfaceDetailSupported (); // (PlanetSurface: meshes and shading)
	oapiScatterSupported ();       // (ScatterField: the ground scatter)
	oapiCitySupported ();          // (CityField: the cities)

	// Offscreen mode (ORBITER_VK_OFFSCREEN=1): nothing is shown and no display
	// is required; frames are rendered into images (e.g. for screenshots)
	const char *off = getenv ("ORBITER_VK_OFFSCREEN");
	offscreen = off && *off && *off != '0';
	if (offscreen) SDL_SetHint (SDL_HINT_VIDEO_DRIVER, "offscreen,dummy");

	// Game controllers only with a visible window (offscreen runs are tests),
	// or with a virtual test gamepad (ORBITER_VK_TEST_GAMEPAD, see input::AttachTestGamepad)
	const char *testPad = getenv ("ORBITER_VK_TEST_GAMEPAD");
	if (testPad) // (the hidden window never has the input focus)
		SDL_SetHint (SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init ((offscreen && !testPad) ? SDL_INIT_VIDEO : SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
		oapiWriteLogError ("VulkanClient: SDL initialisation failed: %s", SDL_GetError());
		return false;
	}
	if (testPad) input::AttachTestGamepad (testPad);
	if (const char *rc = getenv ("ORBITER_VK_REMOTE")) {
		// remote control (playtesting): the test input's commands from a socket
		std::string p (rc);
		size_t sl = p.find_last_of ('/');
		std::string dir = (sl == std::string::npos ? std::string (".") : p.substr (0, sl));
		const char *pace = getenv ("ORBITER_VK_REMOTE_PACE");
		bool lockstep = !(pace && !strcmp (pace, "realtime"));
		testInput = std::make_unique<TestInput> ();
		remote = std::make_unique<RemoteControl> ();
		RemoteControl *r = remote.get();
		testInput->SetInteractive ([r](int id, bool ok, const std::string &t) { r->Answer (id, ok, t); }, dir);
		if (!remote->Start (p, lockstep, testInput.get())) remote.reset(), testInput.reset();
	} else if (const char *ti = getenv ("ORBITER_VK_TEST_INPUT")) {
		testInput = std::make_unique<TestInput> ();
		if (!testInput->Load (ti)) testInput.reset();
	}
	const VIDEODATA *vd = GetVideoData();
	int w = vd->winw > 0 ? vd->winw : 1280;
	int h = vd->winh > 0 ? vd->winh : 800;
	if (const char *ws = getenv ("ORBITER_WINDOW")) { // [layout19] (tests: this run's window size, WxH; Orbiter.cfg untouched)
		int ow = 0, oh = 0;
		if (sscanf (ws, "%dx%d", &ow, &oh) == 2 && ow >= 320 && oh >= 200) w = ow, h = oh;
	}
	// The window and device exist for the lifetime of the client, so that
	// modules can load textures before the simulation session starts.
	window = SDL_CreateWindow ("Orbiter", w, h, offscreen ? SDL_WINDOW_HIDDEN : (SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN));
	if (!window) {
		oapiWriteLogError ("VulkanClient: could not create window: %s", SDL_GetError());
		return false;
	}
	const char *val = getenv ("ORBITER_VK_VALIDATION");
	ctx.SetOffscreenExtent ((uint32_t)w, (uint32_t)h);
	{ // (the performance log times every pass and section)
		const char *pl = getenv ("ORBITER_VK_PERFLOG");
		ctx.gpuTiming = !(pl && *pl == '0');
	}
	if (!ctx.Init (window, val && *val && *val != '0', offscreen)) return false;
	if (offscreen) oapiWriteLogV ("VulkanClient: rendering offscreen (%dx%d)", w, h);
	// ORBITER_VK_FRAMETIMES=<file>: a line per frame (Tests/Bench/analyze.py
	// reads it; format in clbkDisplayFrame)
	if (const char *ft = getenv ("ORBITER_VK_FRAMETIMES")) {
		frameTimes = fopen (ft, "w");
		if (!frameTimes) oapiWriteLogError ("VulkanClient: could not write %s", ft);
		ctx.cpuTiming = frameTimes != nullptr;
		if (frameTimes) PerfSensors::Get ().Period (100);
	}
	if (const char *h = getenv ("ORBITER_VK_HIDE_UI")) hideUi = *h && *h != '0';
	// ORBITER_VK_VIDEO_FILE=<file.mp4>: every frame streamed to an ffmpeg
	// process that encodes it (no frames on disk; offscreen too, so with the
	// screen locked); ORBITER_VK_VIDEO_FPS its frame rate (30: with
	// --fixedstep=1/30, one frame a step - the sound rendered alongside fits)
	if (const char *v = getenv ("ORBITER_VK_VIDEO_FILE")) videoFile = v;
	if (const char *r = getenv ("ORBITER_VK_VIDEO_FPS")) videoFps = std::max (1.0, atof (r));
	if (const char *shot = getenv ("ORBITER_VK_SCREENSHOT")) {
		autoScreenshot = shot;
		if (const char *n = getenv ("ORBITER_VK_SCREENSHOT_FRAME")) autoScreenshotFrame = (unsigned)atoi (n);
		if (const char *n = getenv ("ORBITER_VK_SCREENSHOT_NOUI")) shotNoUi = *n && *n != '0';
		// ORBITER_VK_VIDEO=<dir>: also write the ORBITER_VK_VIDEO_FRAMES frames
		// before the screenshot (frame_NNNNN.png; sim times in times.txt)
		if (const char *v = getenv ("ORBITER_VK_VIDEO")) {
			videoDir = v;
			videoFrames = 300;
			if (const char *n = getenv ("ORBITER_VK_VIDEO_FRAMES")) videoFrames = (unsigned)atoi (n);
		}
	}
	if (!texmgr.Init (&ctx)) return false;
	r2d = std::make_unique<Renderer2D>();
	if (!r2d->Init (&ctx, &texmgr)) return false;
	fonts = std::make_unique<FontManager> (&texmgr);
	materials.Load ("Config/GC");
	materials.Load ("Config/VK"); // (Vulkan client additions)
	oapiWriteLogV ("VulkanClient: material configuration for %zu meshes", materials.MeshCount());
	postfx = std::make_unique<PostFX>();
	if (!postfx->Init (&ctx)) return false;
	ready = true;
	return true;
}

HWND VulkanClient::clbkCreateRenderWindow ()
{
	if (!ready) return NULL;
	SDL_SetWindowTitle (window, "Orbiter (Vulkan)");
	ApplyVideoMode ();
	ShowWindow ();
	return (HWND)window;
}

void VulkanClient::ShowWindow ()
{
	if (offscreen || windowShown) return;
	SDL_ShowWindow (window);
	SDL_RaiseWindow (window);
	windowShown = true;
}

void VulkanClient::ApplyVideoMode ()
{
	// window size and fullscreen (desktop resolution) from the video
	// parameters, which the launchpad may have changed since the last session
	if (offscreen) return;
	const VIDEODATA *vd = GetVideoData();
	SDL_SetWindowFullscreen (window, vd->fullscreen);
	if (!vd->fullscreen && vd->winw > 0 && vd->winh > 0) {
		int w, h;
		SDL_GetWindowSize (window, &w, &h);
		if (w != vd->winw || h != vd->winh) SDL_SetWindowSize (window, vd->winw, vd->winh);
	}
	SDL_SyncWindow (window);
}

void VulkanClient::clbkPostCreation ()
{
	// the planetary system exists now
	scene = std::make_unique<Scene> (this);
	scene->Init ();
	VkExtent2D e = ctx.Extent ();
	char size[64];
	snprintf (size, sizeof (size), " size=%ux%u offscreen=%d", e.width, e.height, offscreen ? 1 : 0);
	std::string display;
	if (!offscreen) { // (where the frames are shown: its rate sets the steps vsync falls in)
		const char *drv = SDL_GetCurrentVideoDriver (), *env = getenv ("DISPLAY");
		SDL_DisplayID id = SDL_GetDisplayForWindow (window);
		const char *dn = id ? SDL_GetDisplayName (id) : nullptr;
		const SDL_DisplayMode *dm = id ? SDL_GetCurrentDisplayMode (id) : nullptr;
		char cbuf[256];
		snprintf (cbuf, sizeof (cbuf), " display=[%s %s %s %dx%d %.1f Hz%s]", drv ? drv : "?", env ? env : "-", dn ? dn : "?",
			dm ? dm->w : 0, dm ? dm->h : 0, dm ? dm->refresh_rate : 0.0f, GetVideoData ()->fullscreen ? " fullscreen" : "");
		display = cbuf;
		oapiWriteLogV ("VulkanClient:%s", cbuf);
	}
	perfLog.reset (PerfLog::Open (offscreen, ctx.DeviceStamp () + size + display));
	ctx.cpuTiming = Timing ();
	lastFrameWall = displayEnd = updateEnd = -1.0;
}

void VulkanClient::clbkOptionChanged (DWORD cat, DWORD item)
{
	GraphicsClient::clbkOptionChanged (cat, item);
	if (cat == OPTCAT_CELSPHERE && scene) scene->SkyOptionsChanged ();
}

int VulkanClient::clbkGetSettings (const oapi::GraphicsSetting **list)
{
	const auto &l = vkc::Gfx ().List (ctx.rayTracing, FsrUpscaler::Available (), Fsr4Backend::Available ());
	*list = l.data ();
	return (int)l.size ();
}

void VulkanClient::clbkSetSetting (int index, float value)
{
	vkc::GfxSettings &g = vkc::Gfx ();
	g.Set (index, value);
	// (the settings that apply at once)
	if (ready && scene) ctx.SetRenderScale (g.renderScale); // (else when the session starts)
	if (postfx) {
		postfx->SetStyle (g.pictureStyle);
		if (!postfx->glareEnv) postfx->glareShare = g.lensGlare;
	}
	if (postfx) postfx->eyeStrength = getenv ("ORBITER_VK_EYE") ? postfx->eyeStrength : g.eyeAdaptation, postfx->autoExposure = g.autoExposure;
	if (scene) scene->ApplySettings ();
}

void VulkanClient::clbkSaveSettings ()
{
	vkc::Gfx ().Save ();
}

void VulkanClient::clbkCloseSession (bool fastclose)
{
	CloseVideo (); // (the session's video ends with it)
	ctx.RequestCapture (nullptr); // (a picture of the session asked for and not taken: not of what comes next)
	GraphicsClient::clbkCloseSession (fastclose);
	DeleteStreams (true);
	if (testInput) testInput->SessionEnd ();
	if (ready) {
		r2d->Flush ();
		ctx.SubmitPending ();
		ctx.WaitIdle ();
	}
	perfLog.reset ();
	ctx.cpuTiming = Timing ();
	scene.reset();
	if (postfx) postfx->SessionEnd (); // (the sets of the scene's images: a hangar <-> flight round trip each made new ones)
}

void VulkanClient::clbkDestroyRenderWindow (bool fastclose)
{
	GraphicsClient::clbkDestroyRenderWindow (fastclose);
	// (the window stays open for the launchpad; it is destroyed on exit)
	if (fastclose) Teardown (); // the application exits right after this
}

// ======================================================================
// Per-frame

static double WallNow () // [s]
{
	return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

void VulkanClient::clbkUpdate (bool running)
{
	double t0 = 0.0;
	if (Timing ()) {
		// the core's part of the frame since the last one was displayed: its
		// state update's parts, and the rest (time step, camera)
		t0 = ctx.SectionMs () * 1e-3;
		double c[3] = { 0.0, 0.0, 0.0 };
		if (running) oapiGetCoreStepTimes (c);
		ctx.CpuAdd ("core pre", c[0]), ctx.CpuAdd ("core step", c[1]), ctx.CpuAdd ("core post", c[2]);
		// (less any wait on the GPU: the panels draw into the next frame's commands)
		if (displayEnd > 0.0) ctx.CpuAdd ("core other", std::max (0.0, (t0 - displayEnd) * 1e3 - c[0] - c[1] - c[2] - (ctx.WaitTotal () - displayWait)));
	}
	double w0 = ctx.WaitTotal ();
	auto section = [&](const char *name) { // (less any wait on the GPU in it)
		if (!Timing ()) return;
		double t = ctx.SectionMs () * 1e-3, w = ctx.WaitTotal ();
		ctx.CpuAdd (name, std::max (0.0, (t - t0) * 1e3 - (w - w0)));
		t0 = t, w0 = w;
	};
	if (window) {
		updateCount++;
		if (remote) {
			remote->SetFrame (updateCount, scene != nullptr);
			remote->Poll (window);
		}
		if (testInput && (scene || remote)) testInput->Step (window); // (remote: the launchpad too)
		input::ProcessEvents (window);
	}
	section ("input");
	if (running) {
		double dt = oapiGetSimStep ();
		if (scene) scene->Particles ()->AddTime (dt);
		for (auto *ps : streams) ps->Update (dt);
		DeleteStreams (false);
	}
	section ("streams");
	if (scene) scene->Update ();
	section ("scene update");
	updateEnd = t0;
}

void VulkanClient::clbkTimeJump (double simt, double simdt, double mjd)
{
	GraphicsClient::clbkTimeJump (simt, simdt, mjd);
	if (scene) scene->OnTimeJump ();
}

void VulkanClient::clbkRenderScene ()
{
	frameActive = false;
	if (!ready) return;
	if (!scene) {
		// no session (launchpad): a cleared frame for the user interface
		ShowWindow ();
		if (!ctx.BeginFrame ()) return;
		frameActive = true;
		r2d->Flush ();
		ctx.BindBackbuffer (false);
		return;
	}
	if (!warmedUp) WarmUp ();
	scene->shown = true;
	if (Timing ()) {
		renderStart = WallNow ();
		if (updateEnd > 0.0) ctx.CpuAdd ("core input", ctx.SectionMs () - updateEnd * 1e3); // (user input, the dialogs' frame)
		ctx.BeginCpuFrame ();
	}
	if (!ctx.BeginFrame ()) return;
	frameActive = true;
	VkMesh::FlushEdits (); // (vertex edits from the core's step)
	r2d->Flush ();
	ctx.GpuMark ("start");
	scene->RenderShadows ();
	ctx.GpuMark ("shadows");
	scene->BeginFrame ();
	scene->RenderPrepass ();
	if (!scene->RenderView ()) scene->RenderProbe (); // (a vessel's camera picture, in the probe's turn)
	ctx.GpuMark ("probe");
	ctx.BindScene (true);
	float le = 0.0f;
	if (postfx->autoExposure) {
		float ll;
		postfx->ExposureState (le, ll);
		if (postfx->look.balanced) le = postfx->ShownLogExposure ();
	}
	if (PlumeRenderer *pr = scene->Plumes ()) pr->exposure = postfx->exposure * (postfx->autoExposure ? std::exp2 (le) : 1.0f);
	scene->displayExposure = postfx->exposure * (postfx->autoExposure ? std::exp2 (le) : 1.0f);
	{
		// (from a white of 60 cd/m^2, an apron under lamps, to 600, a dull day; and not
		// by night, where the flames themselves close the exposure as far)
		const float x = std::clamp (std::log10 (4.0e4f / std::max (scene->displayExposure, 1e-12f) / 60.0f), 0.0f, 1.0f);
		scene->dayShow = postfx->look.balanced ? x * x * (3.0f - 2.0f * x) * (float)scene->Daylight () : 0.0f;
		if (PlumeRenderer *pr = scene->Plumes ()) pr->dayShow = scene->dayShow;
	}
	scene->Render ();
	scene->rendered = std::chrono::steady_clock::now ();
	ctx.GpuMark ("effects");
	VkExtent2D sceneSize;
	VkImageView sceneImage = scene->ResolveTemporal (sceneSize);
	ctx.GpuMark ("temporal");
	postfx->sunOnScreen = scene->SunOnScreen (postfx->sunUV);
	CameraExposure ();
	// relativistic view: the Doppler shift, before the exposure
	postfx->rel.on = scene->RelView ();
	if (postfx->rel.on) {
		VECTOR3 bv = scene->RelBetaView ();
		for (int k = 0; k < 3; k++) postfx->rel.beta[k] = (float)bv.data[k];
		postfx->rel.fx = (float)scene->ProjX (), postfx->rel.fy = (float)scene->ProjY ();
		scene->RelSelfView (postfx->rel.self);
		postfx->rel.prepass = scene->PrepassView ();
	}
	// ORBITER_VK_EXPOSURE_LOG=<csv>: the exposure each frame, in physical terms
	// (camera exposure plan M0): the scene's unit is a sunlit white surface at
	// 1 AU, 4.0e4 cd/m^2; displayed white is then 4.0e4 / E cd/m^2, and a camera
	// saturating there (ISO 100, L_max = 1.2 * 2^EV100) is at EV100 = log2 (Lw / 1.2)
	if (static const char *expLog = getenv ("ORBITER_VK_EXPOSURE_LOG"); expLog && *expLog) {
		static FILE *f = nullptr;
		static long n = 0;
		if (!f && (f = fopen (expLog, "w")))
			fprintf (f, "frame,simt,metered_log2,metered_cdm2,log2_exposure,white_cdm2,ev100,min_exposure,max_exposure,meter_low,meter_high,meter_flames,adapt_strength,sky_boost_stops,subject_ev100,subject_weight\n");
		if (f) {
			float le2 = 0.0f, ll2 = 0.0f;
			postfx->ExposureState (le2, ll2);
			double E = postfx->exposure * (postfx->autoExposure ? std::exp2 ((double)le2) : 1.0);
			double white = 4.0e4 / std::max (E, 1e-30);
			fprintf (f, "%ld,%.3f,%.3f,%.6g,%.3f,%.6g,%.2f,%.4g,%.4g,%.3f,%.3f,%.4f,%.2f,%.2f,%.2f,%.3f\n", n++, oapiGetSimTime (), ll2, 4.0e4 * std::exp2 ((double)ll2),
				std::log2 (E), white, std::log2 (white / 1.2), postfx->minExposure, std::min (postfx->maxExposure, postfx->sunCap), postfx->meterLow, postfx->meterHigh,
				postfx->meterFlames, postfx->adaptStrength, 0.0, // (sky_boost_stops: none since the old model went)
				// (the subject's reading as the EV100 it alone would give: log2 (8 L), L in cd/m^2)
				std::log2 (4.0e4 * 8.0) + scene->subjectLogLum, scene->subjectWeight);
			fflush (f);
		}
	}
	if (PlumeRenderer *pr = scene->Plumes ()) postfx->SetLifted (pr->Lifted (), pr->AnyLifted ());
	postfx->Apply (sceneImage, sceneSize, ctx.SceneView ());   // HDR scene -> backbuffer
	ctx.GpuMark ("post");
	if (!CleanShotFrame ()) Render2DOverlay (); // panels, MFDs and HUD
	ctx.CpuMark ("overlay");
}

void VulkanClient::CameraExposure ()
{
	// The camera (exposure plan M1, decisions D1-D8): one metered exposure
	// for everything in view, fully compensated (PostFX::Meter), within the
	// limits of a camera: from EV100 -8 (D2: wide open for the night sky,
	// the brightest Milky Way at about 5 % of white) to EV100 +22. A camera's
	// displayed white is L_max = 1.2 * 2^EV100 cd/m^2 (ISO 100, q 0.65), the
	// scene's unit 4.0e4 cd/m^2: the exposure E = 4.0e4 / L_max.
	// (ORBITER_VK_EV_LIMITS=lo,hi for the G1 sheets)
	static double evLo = -8.0, evHi = 22.0;
	static bool read = false;
	if (!read) {
		read = true;
		if (const char *e = getenv ("ORBITER_VK_EV_LIMITS")) sscanf (e, "%lf,%lf", &evLo, &evHi);
	}
	auto exposureAt = [](double ev) { return 4.0e4 / (1.2 * std::exp2 (ev)); };
	// D7: a star's photosphere or an accretion disc filling much of the
	// view is far beyond any camera's range (EV100 30-41): an automatic
	// neutral-density (solar) filter engages, up to ND_STOPS darker
	constexpr double ND_STOPS = 20.0;
	double teff = 5772.0;
	double sa = scene->StarDiscAngle (&teff);
	double fill = std::clamp ((sa - 0.02) / 0.08, 0.0, 1.0);
	fill = fill * fill * (3.0 - 2.0 * fill);
	double nd = scene->LensDisc () ? ND_STOPS : ND_STOPS * fill;
	const double bigFlames = std::clamp ((std::log2 (std::max (scene->flamePower, 1e-9f)) - 11.0) / 2.0, 0.0, 1.0);
	postfx->maxExposure = postfx->floorExposure = (float)exposureAt (evLo + std::max (postfx->look.nightEV - evLo, 0.0) * (1.0 - bigFlames));
	// (close to a star, whatever the view: down to what its light on a ship
	// asks for - EV100 15 by the Sun at 1 AU, a stop to spare)
	const double lit = std::clamp (16.0 + std::log2 (std::max (scene->StarFlux (), 1e-9)) - evHi, 0.0, ND_STOPS);
	postfx->minExposure = (float)exposureAt (evHi + std::max (nd, lit));
	postfx->adaptStrength = 1.0f;
	// an averaging meter over the lit samples (the darkest and the
	// brightest few left out: glints, the Sun's disc), the photographic key
	// on their mean; engine flames at night left out as before (exposure
	// plan G2: metering modes)
	postfx->meterLow = 0.1f, postfx->meterHigh = 0.95f;
	double night = 1.0 - std::clamp (scene->CameraSunlight (), 0.0, 1.0);
	double fl = 0.0;
	if (PlumeRenderer *pr = scene->Plumes ())
		fl = std::min (pr->SolidAngle () * scene->ProjX () * scene->ProjY () / 4.0, 0.9);
	if (FireballRenderer *fb = scene->Fireballs ())
		fl = std::min (fl + 0.6 * fb->ScreenShare (), 0.9);
	postfx->meterFlames = (float)(fl * night);
	// lit surfaces in a dark picture held below white (adapt.comp): outside
	// only (a cockpit's instruments and lamps are not a floodlit wall); by
	// night not where a launcher's flames light the scene (a glider's give
	// 500 units, the Space Shuttle's 2e4 to 1e5: the night launch keeps the
	// camera's own exposure, G2); in the sunlight not before a star's or an
	// accretion disc
	const float outside = oapiCameraInternal () ? 0.0f : 1.0f;
	const double big = bigFlames;
	postfx->litNight = outside * (float)(night * (1.0 - big)) * (postfx->look.balanced ? scene->inAir : scene->nearGround);
	// (balanced: at any height, for what a ship's own lamps light on it)
	if (postfx->look.balanced) postfx->litNight = std::max (postfx->litNight, outside * (float)(night * (1.0 - big)) * scene->subjectOnScreen);
	postfx->litSun = outside * (float)((1.0 - night) * (1.0 - nd / ND_STOPS));
	// (more in the sunlight, for glints; a ship's own lit windows, near; and flames, which meterFlames leaves out by night only)
	postfx->litPart = (float)(0.2 - 0.14 * scene->AtLampLight ());
	postfx->litLamps = (float)(0.0025 + 0.005 * scene->subjectOnScreen + (0.0005 + fl) * (1.0 - night));
	// G1 (the user: the focused object properly exposed): the focused
	// vessel metered by the light falling on it, in place of the frame's
	// mean as far as it fills the screen (Scene::MeterSubject)
	static const bool subjectOff = getenv ("ORBITER_VK_SUBJECT_METER") && !atoi (getenv ("ORBITER_VK_SUBJECT_METER"));
	postfx->subjectLogLum = scene->subjectLogLum;
	postfx->preExp = scene->preExp; // (the scene image holds P times the light, M3)
	postfx->subjectWeight = subjectOff ? 0.0f : scene->subjectWeight;
	// (ORBITER_VK_CABIN_METER=0: a cabin's own light metered as any)
	static const bool cabinMeter = !getenv ("ORBITER_VK_CABIN_METER") || atoi (getenv ("ORBITER_VK_CABIN_METER"));
	// the balanced picture (PostFX::Look), as far as it holds: a ship seen
	// from outside is never more than shipOver stops over what the light on
	// it asks for, however small it is; and the exposure opens steadily
	const PostFX::Look &look = postfx->look;
	const float bal = look.balanced ? (float)(1.0 - big) : 0.0f;
	const float star = scene->LensDisc () ? 0.0f : (float)fill; // (a star's disc large in the view)
	postfx->keyStops = 2.5f * star;
	// (what lamps light - a town, a base, the ground under a parked ship - a
	// little under white: 1.5 stops over, houses and quays were white. Those
	// are for a planet that lights the ground it stands over, which the local
	// exposure brings in, and for a ship by its own lamps in flight)
	postfx->litOver = bal * (float)(1.5 - 1.75 * scene->inAir * (1.0 - scene->PlanetInSky () * (1.0 - scene->AtLampLight ())));
	postfx->balance = bal, postfx->brightPull = look.brightPull * bal * (1.0f - star), postfx->openRate = 20.0f * bal;
	// (a ship in the glowing gas of its reentry: that light counts as a lit
	// town's would, the exposure opens no further than GAS_EV. What is held to
	// the exposure as drawn - the gas itself - does not close it: by night it
	// opened as for the stars, the upper air grey and the jets white)
	static const float gasEV = getenv ("ORBITER_VK_GAS_EV") ? (float)atof (getenv ("ORBITER_VK_GAS_EV")) : -1.0f;
	if (const float g = bal * std::max (scene->subjectSeen, 1.0f - outside) * std::clamp (scene->subjectGas / 0.5f, 0.0f, 1.0f); g > 0.0f) {
		const float now = std::log2 (postfx->maxExposure);
		postfx->maxExposure = std::max (std::exp2 (now + g * std::min ((float)std::log2 (exposureAt (gasEV)) - now, 0.0f)), postfx->minExposure);
	}
	auto capFor = [&look](float lit) { return std::log2 (12.5f / 120.0f / std::max (lit, 1e-30f)) + look.shipOver; };
	const float open = std::log2 (postfx->maxExposure);
	if (bal > 0.0f && scene->subjectSeen > 0.0f && scene->subjectLit > 0.0f)
		postfx->maxExposure = std::max (std::exp2 (open + bal * scene->subjectSeen * std::min (capFor (scene->subjectLit) - open, 0.0f)), postfx->minExposure);
	// (and by a planet's light it is night: the ground, the ship under the
	// Earth on the Moon no more over what that light asks for than leaves
	// it so, and its bright slopes in detail. High in the air a part of that:
	// still in the sunlight there, the ground below in the dusk stays dusky)
	if (bal > 0.0f && outside > 0.0f && scene->cameraLit > 0.0f) {
		const float over = look.shipNight * std::clamp (-8.3f - std::log2 (scene->cameraLit), 0.0f, 12.0f), cap = capFor (scene->cameraLit) - over, now = std::log2 (postfx->maxExposure);
		postfx->maxExposure = std::max (std::exp2 (now + bal * std::max ({ scene->nearGround, scene->subjectSeen, 0.7f * scene->inAir }) * std::min (cap - now, 0.0f)), postfx->minExposure);
	}
	if (outside > 0.0f) postfx->subjectWeight *= 1.0f + (look.shipShare - 1.0f) * bal;
	// the floor of light (Scene::floorCap): in full at the exposure that the
	// light there - on the ship, or at the camera - allows; into a shadow
	// after the exposure, never ahead of it (the ship had gone black there)
	{
		const float seen = outside > 0.0f ? scene->subjectSeen : scene->subjectLit > 0.0f ? 1.0f : 0.0f;
		float cap = std::min (capFor (scene->cameraLit), open);
		if (seen > 0.0f) cap += seen * (std::min (capFor (scene->subjectLit), open) - cap);
		const float dt = (float)vkc::FrameDt (oapiGetSysStep ());
		float &c = scene->floorCap;
		c = scene->jumped || postfx->Snapping () ? cap : c + std::clamp (cap - c, -30.0f * dt, 2.0f * dt);
	}
	postfx->cabinExp = cabinMeter && oapiCameraInternal () ? scene->displayExposure : 0.0f;
	postfx->cabinLit = 4.0f * scene->subjectLit; // (white, square to the sun: 2.5 times the mean surface)
	// the lens's stray light from the Sun (G1, M2: veil.glsl), a share of
	// its light (ORBITER_VK_VEIL=share)
	// (the picture style's lens: its veil a share of it)
	static const char *veilEnv = getenv ("ORBITER_VK_VEIL");
	const float veilShare = veilEnv ? (float)atof (veilEnv) : postfx->veilShare * postfx->look.veilScale;
	double irr;
	postfx->veilK = scene->SunAtLens (postfx->veilDir, irr) ? (float)(irr * veilShare) : 0.0f;
	postfx->invProj[0] = (float)(1.0 / scene->ProjX ()), postfx->invProj[1] = (float)(-1.0 / scene->ProjY ());
	// the Sun in the view (exposure plan G4): the camera opens no further
	// than SUN_CAP stops past the exposure for a sunlit white (0.875 / the
	// Sun's light at the lens) - it does not expose for its own glare
	// (which had left a white blob in grey fog); fading out with the Sun
	// 40 to 70 degrees off the axis (ORBITER_VK_SUN_CAP=stops, < 0: none)
	static const double sunCap = getenv ("ORBITER_VK_SUN_CAP") ? atof (getenv ("ORBITER_VK_SUN_CAP")) : 3.0;
	// (close to a star, wherever the camera looks: no further open than by the
	// Sun at 1 AU, by the light's strength - with the star behind the camera it
	// had opened as for the night, and the star coming into view turned the
	// picture white)
	if (const double near = scene->StarFlux () * scene->CameraSunlight (); near > 1.0 && !scene->LensDisc ())
		postfx->maxExposure = std::min (postfx->maxExposure, std::max ((float)(postfx->floorExposure / near), postfx->minExposure));
	if (star > 0.0f) {
		const double full = std::clamp (2.0 * star, 0.0, 1.0);
		// (a star's disc: exposed for its own light, whatever its corona and
		// the dark about it ask for; by its strongest colour, not its
		// luminance - a red or blue disc as bright as a white one washed out
		// to pink or grey -, a little under white: its brightest places glow)
		const double warm = std::clamp ((teff - 2800.0) / 3000.0, 0.0, 1.0), discKey = 0.55 + 0.45 * warm; // (a red star deeper)
		float tint[3], disc[3];
		Scene::StarDiscRGB (teff, disc);
		Scene::StarTint (teff, tint);
		for (int k = 0; k < 3; k++) disc[k] *= tint[k];
		const double top = std::max ({ disc[0], disc[1], disc[2], 1e-9f }) * 0.9 * Scene::StarBrightness (), now = std::log2 (postfx->maxExposure);
		postfx->maxExposure = (float)std::max (std::exp2 (now + full * std::min (std::log2 (discKey / top) - now, 0.0)), 1e-12);
		postfx->minExposure = std::min (postfx->minExposure, postfx->maxExposure);
	}
	// (only as far as the exposure has closed on it: a star coming into a dark
	// view had turned the picture white from one frame to the next)
	postfx->starView = star * (float)std::clamp (1.0 - 0.5 * (std::log2 (std::max (scene->displayExposure, 1e-30f)) - std::log2 (postfx->maxExposure) - 0.5), 0.0, 1.0);
	postfx->sunCap = postfx->maxExposure;
	if (sunCap >= 0.0 && postfx->veilK > 0.0f && irr > 0.0) {
		double len = std::sqrt ((double)postfx->veilDir[0] * postfx->veilDir[0] + (double)postfx->veilDir[1] * postfx->veilDir[1] + (double)postfx->veilDir[2] * postfx->veilDir[2]);
		double ang = std::acos (std::clamp ((double)postfx->veilDir[2] / std::max (len, 1e-9), -1.0, 1.0)) * 57.29578;
		double t = std::clamp ((70.0 - ang) / 30.0, 0.0, 1.0);
		t = t * t * (3.0 - 2.0 * t);
		// (in the picture style's sunset, less and less so as the Sun nears the horizon, where it is a dim disc:
		// the picture had held its exposure to the last of it, then opened by four stops)
		double over = 90.0;
		const OBJHANDLE body = oapiCameraProxyGbody ();
		const float sunset = scene->SunsetShare (body);
		if (sunset > 0.0f) scene->SunHeight (body, &over);
		double low = std::clamp (1.0 - over / (1.8 + 1.2 * scene->nearGround), 0.0, 1.0);
		low = sunset * scene->inAir * (0.35 + 0.65 * outside) * low * low * (3.0 - 2.0 * low); // (less in the cockpit, whose window is mostly sky)
		postfx->veilK *= (float)std::exp2 (-3.0 * low);
		double cap = 0.875 * PI / irr * std::exp2 (sunCap + 4.5 * low);
		if (cap < postfx->maxExposure)
			postfx->sunCap = (float)std::exp2 (std::log2 ((double)postfx->maxExposure) * (1.0 - t) + std::log2 (cap) * t);
	}
	// near the ground, outside, that far only as leaves the ship in focus
	// readable, and without one the ground (adapt.comp SunLimit;
	// ORBITER_VK_SUN_SHUT=stops,open with a ship, stops,open without)
	static const std::array<float, 4> shut = [] {
		std::array<float, 4> s = { 2.0f, 7.0f, 3.0f, 3.5f };
		if (const char *e = getenv ("ORBITER_VK_SUN_SHUT")) sscanf (e, "%f,%f,%f,%f", &s[0], &s[1], &s[2], &s[3]);
		return s;
	} ();
	const float ship = scene->subjectOnScreen;
	postfx->sunShut = shut[2] + (shut[0] - shut[2]) * ship;
	postfx->sunOpen = (shut[3] + (shut[1] - shut[3]) * ship) * outside * scene->nearGround;
	// (with the exposure as the eye has adapted to it, so that nothing jumps;
	// ORBITER_VK_SUN_HOLD=0: not held)
	static const bool hold = !getenv ("ORBITER_VK_SUN_HOLD") || atoi (getenv ("ORBITER_VK_SUN_HOLD"));
	const float past = hold && postfx->autoExposure && postfx->sunCap < postfx->maxExposure ? std::log2 (scene->displayExposure / (postfx->exposure * postfx->sunCap)) : 0.0f;
	if (scene->jumped) postfx->SnapExposure (20);
	// (a star's disc filling the view: its stray light is no point's at its centre)
	postfx->veilK *= 1.0f - postfx->starView;
	postfx->sunHold = std::exp2 (-std::max (past, 0.0f) * outside * scene->nearGround);
	// the Sun's disc on the screen [screen heights], for the flare's ghosts
	postfx->sunDiscR = (float)(sa * scene->ProjY () * 0.5);
	// the picture style's fill light (meshshade.glsl, tile_main.glsl)
	scene->fillLight = postfx->look.fill;
	scene->floorLight = look.floorLight * bal, scene->balanced = bal;
	scene->starExposure = bal > 0.5f ? (float)exposureAt (look.starEV) : 0.0f;
	scene->sunsets = look.sunsets;
	scene->bandShown = bal > 0.5f ? look.bandShown : 1.0f, scene->airglowShown = bal > 0.5f ? look.airglowShown : 1.0f;
}

void VulkanClient::WarmUp ()
{
	// (the first frames had shown the terrain made from scratch, 1.5-3 s of
	// 7-15 fps: the meshes, the first city set's 100 ms a frame, the
	// scatter's 50 ms. Instead the loading goes on, with cleared frames,
	// until the tiles, cities and scatter of the first view are in)
	warmedUp = true;
	static const double cap = getenv ("ORBITER_VK_WARMUP_S") ? atof (getenv ("ORBITER_VK_WARMUP_S")) : 3.0;
	if (cap <= 0.0 || !scene) return;
	auto t0 = std::chrono::steady_clock::now ();
	int frames = 0, idle = 0;
	bool busy = true;
	scene->warmingUp = true;
	while (std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count () < cap) {
		if (!ctx.BeginFrame ()) break;
		static const bool holdLog = getenv ("ORBITER_VK_WARMUP_LOG") && atoi (getenv ("ORBITER_VK_WARMUP_LOG")); // (what it waits for, every 20th frame)
		bool last = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count () > cap - 0.01 || (holdLog && frames % 20 == 0);
		busy = scene->WarmUpStep (last);
		r2d->Flush ();
		ctx.BindBackbuffer (false);
		DrawHoldOverlay ();
		// (ORBITER_VK_WARMUP_SHOT=<png>: the hold's 20th frame, to check the overlay)
		static const char *holdShot = getenv ("ORBITER_VK_WARMUP_SHOT");
		if (holdShot && frames == 20) CaptureBackbuffer (holdShot);
		ctx.EndFrame ();
		frames++;
		if (busy) idle = 0;
		else if (++idle >= 3) break;
	}
	scene->warmingUp = false;
	oapiWriteLogV ("VulkanClient: loading held %.2f s, %d frames, for the first view's tiles, cities and scatter%s",
		std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count (), frames, busy ? " (not all in)" : "");
	vkc::Stats () = vkc::FrameStats (); // (not the first frame's)
	ctx.ClearCpuTimes ();
	ctx.TakeFenceWait ();
}

void VulkanClient::DrawHoldOverlay ()
{
	// The loading's hold over the cleared frame, in the launcher's loading
	// screen's style (LaunchpadPosix DrawLoading): the backdrop, and at the
	// bottom left "LOADING TERRAIN" in small spaced capitals in the accent
	// colour over a short accent line. Drawn into a draw list of its own (an
	// ImGui frame is open: the core began it before the scene), with the
	// interface's fonts and colours
	if (!imguiReady || !ImGui::GetCurrentContext ()) return;
	ImGuiIO &io = ImGui::GetIO ();
	if (io.Fonts->Fonts.Size == 0) return;
	VkExtent2D e = ctx.Extent ();
	const float W = (float)e.width, H = (float)e.height, s = H / 1080.0f; // (ui::Px: the scale follows the height)
	// (the theme's sRGB colours, linear as the interface draws them: UiTheme.cpp)
	auto lin = [](unsigned rgb, float a) {
		auto L = [](float c) { return c <= 0.04045f ? c / 12.92f : std::pow ((c + 0.055f) / 1.055f, 2.4f); };
		return ImGui::ColorConvertFloat4ToU32 (ImVec4 (L (((rgb >> 16) & 0xff) / 255.0f), L (((rgb >> 8) & 0xff) / 255.0f), L ((rgb & 0xff) / 255.0f), a));
	};
	const ImU32 backdrop = lin (0x060A13, 1.0f), accent = lin (0x4CC3FF, 1.0f);
	ImFont *font = io.FontDefault ? io.FontDefault : io.Fonts->Fonts[0];
	for (ImFont *f : io.Fonts->Fonts) // (Inter Medium: the launcher's labels)
		if (f && strstr (f->GetDebugName (), "Medium")) { font = f; break; }
	ImDrawList dl (ImGui::GetDrawListSharedData ());
	dl._ResetForNewFrame ();
	dl.PushClipRect (ImVec2 (0, 0), ImVec2 (W, H));
	dl.PushTexture (io.Fonts->TexRef);
	dl.AddRectFilled (ImVec2 (0, 0), ImVec2 (W, H), backdrop);
	const float m = 56.0f * s, size = 12.5f * s, spacing = 3.0f * s;
	// (the spaced capitals, glyph by glyph)
	auto spaced = [&](float x, float y, const char *t, ImU32 col) {
		for (const char *p = t; *p; p++) {
			char c[2] = { *p, 0 };
			dl.AddText (font, size, ImVec2 (x, y), col, c);
			x += font->CalcTextSizeA (size, FLT_MAX, 0.0f, c).x + spacing;
		}
		return x;
	};
	float y = H - m - size;
	spaced (m, y, "LOADING TERRAIN", accent);
	dl.AddRectFilled (ImVec2 (m, H - m + 12.0f * s), ImVec2 (m + 72.0f * s, H - m + 15.0f * s), accent, 2.0f * s);
	ImDrawData dd;
	dd.Valid = true;
	dd.DisplayPos = ImVec2 (0, 0);
	dd.DisplaySize = ImVec2 (W, H);
	dd.FramebufferScale = ImVec2 (1, 1);
	dd.OwnerViewport = ImGui::GetMainViewport (); // (the backend's buffers per viewport)
	dd.Textures = &ImGui::GetPlatformIO ().Textures; // (glyphs baked for these sizes uploaded)
	dd.AddDrawList (&dl);
	ImGui_ImplVulkan_RenderDrawData (&dd, ctx.Cmd ());
}

void VulkanClient::UploadGlyphs ()
{
	// Letters drawn for the first time (at a size) are added to the fonts'
	// textures as they are needed. The ImGui backend uploads them with a wait
	// for all of the GPU's work (10-16 ms of a frame: a crash's banners); here
	// they are copied in the frame's own commands
#if IMGUI_VERSION_NUM == 19250 // (the start of its ImGui_ImplVulkan_Texture; another version: its own way)
	struct BackendTexture { VkDeviceMemory memory; VkImage image; };
	const ImDrawData *dd = ImGui::GetDrawData ();
	if (!dd || !dd->Textures) return;
	for (ImTextureData *tex : *dd->Textures) {
		if (tex->Status != ImTextureStatus_WantUpdates || !tex->BackendUserData) continue;
		const ImTextureRect r = tex->UpdateRect;
		const size_t pitch = (size_t)r.w * tex->BytesPerPixel;
		if (!pitch || !r.h || tex->BytesPerPixel != 4) continue;
		vkc::Buffer staging = ctx.CreateBuffer (pitch * r.h, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
		for (int y = 0; y < r.h; y++) memcpy ((char*)staging.mapped + pitch * y, tex->GetPixelsAt (r.x, r.y + y), pitch);
		VkCommandBuffer cmd = ctx.Cmd ();
		ctx.EndTarget ();
		const VkImage image = ((const BackendTexture*)tex->BackendUserData)->image;
		vkc::ImageBarrier (cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
		VkBufferImageCopy region{};
		region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.imageOffset = { r.x, r.y, 0 };
		region.imageExtent = { r.w, r.h, 1 };
		vkCmdCopyBufferToImage (cmd, staging.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
		vkc::ImageBarrier (cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		ctx.DeferDestroy ([this, staging] () mutable { ctx.DestroyBuffer (staging); });
		tex->SetStatus (ImTextureStatus_OK);
	}
#endif
}

void VulkanClient::clbkImGuiRenderDrawData ()
{
	if (!imguiReady) return;
	ImGui::Render ();
	if (frameActive && !CleanShotFrame ()) {
		r2d->Flush ();
		UploadGlyphs ();
		ctx.BindBackbuffer (false);
		ImGui_ImplVulkan_RenderDrawData (ImGui::GetDrawData(), ctx.Cmd());
	}
}

uint64_t VulkanClient::PerfViewKey (std::string *text) const
{
	// the kind of view, for comparing frame times: inside (which cockpit) or
	// outside (which camera), its target, the body near it, the band of the
	// camera's altitude (a factor of 8 each) and of its distance
	const bool inside = oapiCameraInternal ();
	const int mode = inside ? oapiCockpitMode () : oapiCameraMode ();
	OBJHANDLE target = oapiCameraTarget (), body = oapiCameraProxyGbody ();
	auto band = [](double x) { return (int)std::floor (std::log2 (std::max (x, 1.0)) / 3.0); };
	double alt = 0.0, dist = 0.0;
	if (body) {
		VECTOR3 p, c;
		oapiGetGlobalPos (body, &p), oapiCameraGlobalPos (&c);
		alt = length (c - p) - oapiGetSize (body);
	}
	if (!inside) dist = oapiCameraTargetDist ();
	if (text) {
		char t[64] = "", b[64] = "", f[64] = "", s[320];
		if (target) oapiGetObjectName (target, t, 64);
		if (body) oapiGetObjectName (body, b, 64);
		if (OBJHANDLE v = oapiGetFocusObject ()) oapiGetObjectName (v, f, 64);
		snprintf (s, sizeof (s), "%s%d %s focus=%s body=%s alt=%.3g dist=%.3g fov=%.0f", inside ? "in" : "out", mode, t, f, b, alt, dist, 2.0 * oapiCameraAperture () * DEG);
		*text = s;
	}
	uint64_t k = 14695981039346656037ull;
	for (uint64_t x : { (uint64_t)inside, (uint64_t)mode, (uint64_t)(uintptr_t)target, (uint64_t)(uintptr_t)body, (uint64_t)band (alt), (uint64_t)band (dist) })
		k = (k ^ x) * 1099511628211ull;
	return k;
}

void VulkanClient::WritePerfLog ()
{
	PerfLog::View v;
	v.key = PerfViewKey (&v.text);
	PerfLog::Named l;
	l.push_back ({ "vessels", (double)oapiGetVesselCount () });
	l.push_back ({ "debris", (double)oapiGetDebrisCount () });
	scene->Levels (l);
	l.push_back ({ "textures", (double)texmgr.Live () });
	uint32_t na, nb;
	uint64_t bytes, live, use = 0, bud = 0;
	ctx.HeapCounts (na, nb, bytes, live);
	l.push_back ({ "gpuallocs", (double)na });
	l.push_back ({ "gpublocks", (double)nb });
	l.push_back ({ "gpublockmb", (double)(bytes >> 20) });
	l.push_back ({ "gpulivemb", (double)(live >> 20) });          // (far below the blocks: fragmented)
	l.push_back ({ "terrainmb", (double)(PlanetSurface::TileBytes () >> 20) });
	l.push_back ({ "destroys", (double)ctx.DeferredPending () });
	l.push_back ({ "swapchains", (double)ctx.SwapchainGeneration () });
	l.push_back ({ "focused", !offscreen && window && (SDL_GetWindowFlags (window) & SDL_WINDOW_INPUT_FOCUS) ? 1.0 : 0.0 });
	ctx.HeapBudget (use, bud);
	perfLog->Write (v, oapiGetTimeAcceleration (), l, use, bud);
}

bool VulkanClient::clbkDisplayFrame ()
{
	if (!ready) return false;
	r2d->Flush ();
	// (ORBITER_VK_MEMLOG: the heaps and the live buffers by origin, every 20 s)
	static const bool memLog = [] { const char *e = getenv ("ORBITER_VK_MEMLOG"); return e && *e && *e != '0'; } ();
	if (memLog) {
		static auto last = std::chrono::steady_clock::now ();
		auto t = std::chrono::steady_clock::now ();
		if (t - last > std::chrono::seconds (20)) { last = t; vkc::LogHeaps (); }
	}
	{ // (the log's time of the session's first frame: the load time, Tests/Bench ColdStart)
		static bool firstLogged = false;
		if (frameActive && scene && !firstLogged) firstLogged = true, oapiWriteLog ("VulkanClient: first frame");
	}
	const bool timed = Timing () && frameActive && scene;
	double now = 0.0, wall = 0.0, wait = 0.0;
	uint64_t viewKey = 0;
	if (timed) {
		ctx.CpuMark ("2d ui"); // (the core's 2D output, the dialogs)
		now = WallNow ();
		wall = lastFrameWall < 0.0 ? 0.0 : (now - lastFrameWall) * 1e3, wait = ctx.TakeFenceWait ();
		double acquire, present;
		ctx.TakeDisplayWait (acquire, present);
		if (perfLog && wall > 0.0) {
			viewKey = PerfViewKey (nullptr);
			perfLog->Add ({ oapiGetSimTime (), wall, (now - renderStart) * 1e3, std::max (0.0, wait - acquire - present), acquire, present,
				ctx.LastGpuPace (), !oapiGetPause (), &ctx.LastGpuTimes (), &ctx.CpuTimes (), &vkc::Stats () }, viewKey);
		}
		lastFrameWall = now;
	}
	if (frameTimes && timed) {
		if (!frameTimesCount) {
			// a header: what the frames were measured on (ORBITER_BENCH_STAMP:
			// the benchmark's own, e.g. the build and the run's settings)
			const auto &g = vkc::Gfx ();
			VkExtent2D e = ctx.Extent (), r = ctx.RenderExtent ();
			const char *stamp = getenv ("ORBITER_BENCH_STAMP");
			fprintf (frameTimes, "# orbiter-frametimes 3 %s size=%ux%u render=%ux%u offscreen=%d frames_in_flight=%u aa=%s rt=%d rt_lighting=%d rt_reflections=%d"
				" clouds=%d plumes=%d particles=%d particle_density=%g smoke=%d fireballs=%d %s\n",
				ctx.DeviceStamp ().c_str (), e.width, e.height, r.width, r.height, offscreen ? 1 : 0, vkc::FRAMES_IN_FLIGHT,
				scene->AntiAliasingName ().c_str (), scene->RT () ? 1 : 0, g.rtLighting ? 1 : 0, g.rtReflections ? 1 : 0,
				g.clouds ? 1 : 0, g.plumes ? 1 : 0, g.particles ? 1 : 0, g.particleDensity, g.smokeRendering, g.fireballs, stamp ? stamp : "");
		}
		// a frame: its number, the sim time [s], the wall-clock time since the
		// previous frame [ms], the GPU's total [ms] and its passes (with
		// ORBITER_VK_PROFILE; a frame or two behind), "CPU render=" the
		// client's time from clbkRenderScene to here and "CPU wait=" its time
		// waiting on the GPU (frames in flight, the swapchain) [ms]; after
		// "@cpu" the CPU's sections [ms] (the core's parts, clbkUpdate's, then
		// per GPU pass the CPU time up to its mark, less any wait; "submit":
		// the previous frame's); "@bound=" G when the CPU waited on the GPU,
		// else C
		// Then (version 3): "@pace=" the time between the ends of the GPU's
		// last two frames [ms], "@glag=" how many frames before this one the GPU
		// times are from (frames in flight: the GPU's frame N-2 on line N);
		// "@n" the frame's workload counters (vkc::FrameStats, those not 0);
		// "@mem" the device-local heap's use and budget [MB] (the driver's,
		// VK_EXT_memory_budget); "@hw" the GPU's clocks [MHz], power [W],
		// junction temperature [C] and busy share [%] (amdgpu, sampled every 100 ms);
		// "@mem rss=" the process's resident memory [MB]
		const auto &gpu = ctx.LastGpuTimes ();
		double total = 0.0;
		for (const auto &m : gpu) total += m.second;
		fprintf (frameTimes, "%u %.6f %.3f %.3f", ++frameTimesCount, oapiGetSimTime (), wall, total);
		for (const auto &m : gpu) fprintf (frameTimes, " %s=%.3f", m.first, m.second);
		fprintf (frameTimes, " CPU render=%.3f CPU wait=%.3f @cpu", (now - renderStart) * 1e3, wait);
		for (const auto &m : ctx.CpuTimes ()) fprintf (frameTimes, " %s=%.3f", m.first, m.second);
		fprintf (frameTimes, " @bound=%c", wait > std::max (0.5, 0.05 * wall) ? 'G' : 'C');
		// (this frame is submitted as FrameSerial + 1)
		if (!gpu.empty ()) fprintf (frameTimes, " @pace=%.3f", ctx.LastGpuPace ());
		if (!gpu.empty ()) fprintf (frameTimes, " @glag=%llu", (unsigned long long)(ctx.FrameSerial () + 1 - ctx.LastGpuSerial ()));
		{
			vkc::FrameStats &st = vkc::Stats ();
			fprintf (frameTimes, " @n");
			auto cnt = [&](const char *name, uint64_t x) { if (x) fprintf (frameTimes, " %s=%llu", name, (unsigned long long)x); };
			cnt ("idle", st.idleWaits);
			if (st.idleMs > 0.0) fprintf (frameTimes, " idlems=%.3f", st.idleMs);
			cnt ("imm", st.immediate); cnt ("bufnew", st.bufNew); cnt ("buffree", st.bufFree); cnt ("imgnew", st.imgNew);
			cnt ("memnew", st.memNew); cnt ("memfree", st.memFree); cnt ("memnewmb", st.memNewBytes >> 20);
			cnt ("deferred", st.deferred); cnt ("tex", st.texUploads); cnt ("blas", st.blas); cnt ("blastri", st.blasTris);
			cnt ("tdrawn", st.tilesDrawn); cnt ("tnew", st.tilesNew); cnt ("tfreed", st.tilesFreed);
			cnt ("mplain", st.meshPlain); cnt ("mgpu", st.meshGpu); cnt ("mapplied", st.meshApplied); cnt ("mpending", st.meshPending);
			cnt ("tmeshes", st.tileMeshes); cnt ("tmb", st.tileBytes >> 20); cnt ("tdraws", st.tileDraws);
		}
		uint64_t use, bud;
		if (ctx.HeapBudget (use, bud)) {
			fprintf (frameTimes, " @mem used=%llu budget=%llu", (unsigned long long)(use >> 20), (unsigned long long)(bud >> 20));
			double rss = PerfSensors::Get ().Read (PerfSensors::RSS);
			if (rss > 0) fprintf (frameTimes, " rss=%.0f", rss);
		}
		if (PerfSensors &hw = PerfSensors::Get (); hw.HasGpu ()) {
			const double sclk = hw.Read (hw.SCLK), mclk = hw.Read (hw.MCLK), watts = hw.Read (hw.WATTS), tj = hw.Read (hw.TJ), busy = hw.Read (hw.BUSY);
			fprintf (frameTimes, " @hw");
			if (sclk > 0) fprintf (frameTimes, " sclk=%.0f", sclk);
			if (mclk > 0) fprintf (frameTimes, " mclk=%.0f", mclk);
			if (watts > 0) fprintf (frameTimes, " watts=%.1f", watts);
			if (tj > -1e3) fprintf (frameTimes, " tj=%.0f", tj);
			if (busy >= 0) fprintf (frameTimes, " busy=%.0f", busy);
		}
		fputc ('\n', frameTimes);
	}
	if (Timing ()) ctx.ClearCpuTimes (), vkc::Stats () = vkc::FrameStats ();
	if (perfLog && perfLog->Due ()) WritePerfLog ();
	if (frameActive) {
		if (!videoFile.empty ()) StreamFrame ();
		if (!autoScreenshot.empty() && !videoDir.empty() && frameCount + 1 + videoFrames >= autoScreenshotFrame && frameCount + 1 < autoScreenshotFrame) {
			char name[64];
			snprintf (name, sizeof(name), "/frame_%05u.png", videoIndex++);
			CaptureBackbuffer (videoDir + name, false); // (written before the next frame: none lost at exit)
			if (FILE *f = fopen ((videoDir + "/times.txt").c_str(), videoIndex == 1 ? "w" : "a")) {
				fprintf (f, "%.6f\n", oapiGetSimTime ());
				fclose (f);
			}
		}
		if (testInput) {
			std::string shot = testInput->TakeScreenshotRequest ();
			if (!shot.empty()) {
				CaptureBackbuffer (shot);
				if (postfx) {
					float le, ll;
					postfx->ExposureState (le, ll);
					oapiWriteLogV ("VulkanClient: exposure %.3f (metered luminance %.4f)", std::exp2 (le), std::exp2 (ll));
				}
			}
		}
		if (!autoScreenshot.empty() && ++frameCount == autoScreenshotFrame) {
			vkc::LogHeaps ();
			CaptureBackbuffer (autoScreenshot);
			oapiWriteLogV ("VulkanClient: screenshot saved to %s", autoScreenshot.c_str());
			float le, ll;
			postfx->ExposureState (le, ll);
			oapiWriteLogV ("VulkanClient: exposure %.3f (metered luminance %.4f)", std::exp2 (le), std::exp2 (ll));
			// ORBITER_VK_SCREENSHOT_EXIT=1: end the session once the screenshot is taken
			const char *ex = getenv ("ORBITER_VK_SCREENSHOT_EXIT");
			if (ex && *ex && *ex != '0') oapiInputCloseRequest ();
		}
		double ts = Timing () ? ctx.SectionMs () * 1e-3 : 0.0;
		ctx.EndFrame ();
		if (Timing ()) {
			displayEnd = ctx.SectionMs () * 1e-3, displayWait = ctx.WaitTotal ();
			ctx.CpuAdd ("submit", (displayEnd - ts) * 1e3); // (the next frame's line)
		}
	} else {
		ctx.SubmitPending (); // offscreen work recorded without a frame
	}
	frameActive = false;
	return true;
}

// ======================================================================
// Screenshots

void VulkanClient::StreamFrame ()
{
	ctx.RequestCapture ([this](const uint8_t *px, uint32_t w, uint32_t h, VkFormat fmt) {
		if (!videoPipe) {
			const bool bgr = (fmt == VK_FORMAT_B8G8R8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_UNORM);
			// on the GPU (VAAPI) where there is one, else x264 (ORBITER_VK_VIDEO_CODEC=x264: always)
			const char *codec = getenv ("ORBITER_VK_VIDEO_CODEC");
			const bool vaapi = !(codec && !strcmp (codec, "x264")) && access ("/dev/dri/renderD128", R_OK | W_OK) == 0;
			char cmd[1024];
			snprintf (cmd, sizeof (cmd), "ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt %s -s %ux%u -framerate %g -i - %s '%s'",
				bgr ? "bgra" : "rgba", w, h, videoFps,
				vaapi ? "-vaapi_device /dev/dri/renderD128 -vf format=nv12,hwupload -c:v h264_vaapi -qp 18 -g 30"
				      : "-c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p -g 30", // (a keyframe a second: seekable)
				videoFile.c_str ());
			signal (SIGPIPE, SIG_IGN); // (ffmpeg gone: a failed write, not the end of Orbiter)
			videoPipe = popen (cmd, "w");
			if (!videoPipe) { oapiWriteLogError ("VulkanClient: could not start ffmpeg for %s", videoFile.c_str ()); videoFile.clear (); return; }
			oapiWriteLogV ("VulkanClient: video to %s (%ux%u, %g fps, %s)", videoFile.c_str (), w, h, videoFps, vaapi ? "VAAPI H.264" : "x264");
		}
		if (fwrite (px, 4, (size_t)w * h, videoPipe) != (size_t)w * h) {
			oapiWriteLogError ("VulkanClient: video: ffmpeg stopped taking frames (%u written)", videoStreamed);
			CloseVideo ();
			videoFile.clear ();
			return;
		}
		videoStreamed++;
	});
}

void VulkanClient::CloseVideo ()
{
	if (!videoPipe) return;
	const int rc = pclose (videoPipe); // (ffmpeg finishes the file)
	videoPipe = nullptr;
	oapiWriteLogV ("VulkanClient: video: %u frames to %s (ffmpeg %d)", videoStreamed, videoFile.c_str (), rc);
}

void VulkanClient::CaptureBackbuffer (const std::string &path, bool async)
{
	ctx.RequestCapture ([this, path, async](const uint8_t *px, uint32_t w, uint32_t h, VkFormat fmt) {
		bool bgr = (fmt == VK_FORMAT_B8G8R8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_UNORM);
		auto rgb = std::make_shared<std::vector<uint8_t>> ((size_t)w * h * 3);
		uint8_t *d = rgb->data();
		for (size_t i = 0; i < (size_t)w * h; i++) {
			d[i*3+0] = px[i*4 + (bgr ? 2 : 0)];
			d[i*3+1] = px[i*4 + 1];
			d[i*3+2] = px[i*4 + (bgr ? 0 : 2)];
		}
		auto write = [path, w, h, rgb, async]() {
			if (!image::WritePNG (path, w, h, rgb->data(), async))
				oapiWriteLogError ("VulkanClient: could not write %s", path.c_str());
		};
		if (!async) { write (); return; }
		// image sequences: encoded on worker threads (a few at a time)
		writers.erase (std::remove_if (writers.begin(), writers.end(), [](std::future<void> &f) {
			return f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }), writers.end());
		while (writers.size() >= std::max (2u, std::thread::hardware_concurrency() / 2)) {
			writers.front().wait ();
			writers.erase (writers.begin());
		}
		writers.push_back (std::async (std::launch::async, write));
	});
}

bool VulkanClient::clbkSaveSurfaceToImage (SURFHANDLE surf, const char *fname,
	oapi::ImageFileFormat fmt, float quality)
{
	// the render surface: as PNG regardless of the requested format; a surface: as PNG or JPEG
	if (!fname || !ready) return false;
	if (surf) return SaveSurface ((VkTexture*)surf, fname, fmt == oapi::IMAGE_PNG, quality);
	std::string path (fname);
	std::replace (path.begin(), path.end(), '\\', '/'); // (core paths use Windows separators)
	CaptureBackbuffer (path + ".png", true);
	return true;
}

// What a render target holds now (as of the last frame sent off: this waits for it), to <fname>.png or .jpg
bool VulkanClient::SaveSurface (const VkTexture *t, const char *fname, bool png, float quality)
{
	if (!t->renderTarget || (t->format != VK_FORMAT_R8G8B8A8_SRGB && t->format != VK_FORMAT_R8G8B8A8_UNORM)) return false;
	const uint32_t w = t->width, h = t->height;
	vkc::Buffer rb = ctx.CreateReadbackBuffer ((VkDeviceSize)w * h * 4);
	ctx.ImmediateSubmit ([&](VkCommandBuffer cmd) {
		vkc::ImageBarrier (cmd, t->img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
		VkBufferImageCopy r{};
		r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		r.imageExtent = { w, h, 1 };
		vkCmdCopyImageToBuffer (cmd, t->img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buffer, 1, &r);
		vkc::ImageBarrier (cmd, t->img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT);
	});
	vmaInvalidateAllocation (ctx.allocator, rb.alloc, 0, VK_WHOLE_SIZE);
	std::vector<uint8_t> rgb ((size_t)w * h * 3);
	const uint8_t *px = (const uint8_t*)rb.mapped;
	for (size_t i = 0; i < (size_t)w * h; i++) rgb[i*3+0] = px[i*4+0], rgb[i*3+1] = px[i*4+1], rgb[i*3+2] = px[i*4+2];
	ctx.DestroyBuffer (rb);
	std::string path (fname);
	std::replace (path.begin(), path.end(), '\\', '/');
	path += png ? ".png" : ".jpg";
	const bool ok = png ? image::WritePNG (path, w, h, rgb.data()) : image::WriteJPG (path, w, h, rgb.data(), std::clamp ((int)(quality * 100.0f + 0.5f), 1, 100));
	if (!ok) oapiWriteLogError ("VulkanClient: could not write %s", path.c_str());
	return ok;
}

// [creator] A picture of the frame being rendered (the hangar's ship
// pictures): cropped to the picture's aspect, filtered down, JPEG or PNG
// by the name's extension
bool VulkanClient::clbkSaveFrameScaled (const char *fname, DWORD width, DWORD height, float quality, bool later)
{
	if (!fname || !ready || !width || !height) return false;
	std::string path (fname);
	std::replace (path.begin(), path.end(), '\\', '/');
	std::string ext = path.size() > 4 ? path.substr (path.size() - 4) : std::string ();
	for (char &c : ext) c = (char)tolower ((unsigned char)c);
	bool png = ext == ".png";
	int q = std::clamp ((int)(quality * 100.0f + 0.5f), 1, 100);
	ctx.RequestCapture ([path, width, height, png, q, later](const uint8_t *px, uint32_t w, uint32_t h, VkFormat fmt) {
		bool bgr = (fmt == VK_FORMAT_B8G8R8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_UNORM);
		std::vector<uint8_t> rgb ((size_t)w * h * 3);
		for (size_t i = 0; i < (size_t)w * h; i++) {
			rgb[i*3+0] = px[i*4 + (bgr ? 2 : 0)];
			rgb[i*3+1] = px[i*4 + 1];
			rgb[i*3+2] = px[i*4 + (bgr ? 0 : 2)];
		}
		uint32_t ow = std::min<uint32_t> (width, w), oh = std::min<uint32_t> (height, h);
		std::vector<uint8_t> pic = image::Scaled (rgb.data(), w, h, ow, oh);
		const std::string to = later ? path + ".part" : path; // (read by name while it is written)
		bool ok = png ? image::WritePNG (to, ow, oh, pic.data()) : image::WriteJPG (to, ow, oh, pic.data(), q);
		if (ok && later) ok = !rename (to.c_str (), path.c_str ());
		if (!ok) oapiWriteLogError ("VulkanClient: could not write %s", path.c_str());
		else oapiWriteLogV ("VulkanClient: saved frame %s", path.c_str());
	}, later);
	return true;
}

// ======================================================================
// Render parameters

void VulkanClient::clbkGetViewportSize (DWORD *width, DWORD *height) const
{
	int w = 0, h = 0;
	if (offscreen) {
		VkExtent2D e = ctx.Extent();
		w = (int)e.width, h = (int)e.height;
	} else if (window) SDL_GetWindowSizeInPixels (window, &w, &h);
	*width = (DWORD)w, *height = (DWORD)h;
}

bool VulkanClient::clbkGetRenderParam (DWORD prm, DWORD *value) const
{
	switch (prm) {
	case RP_COLOURDEPTH:    *value = 32; return true;
	case RP_ZBUFFERDEPTH:   *value = 32; return true;
	case RP_STENCILDEPTH:   *value = 0;  return true;
	case RP_MAXLIGHTS:      *value = 8;  return true;
	case RP_ISTLDEVICE:     *value = 1;  return true;
	case RP_REQUIRETEXPOW2: *value = 0;  return true;
	}
	return false;
}

// ======================================================================
// Visuals

int VulkanClient::clbkVisEvent (OBJHANDLE hObj, VISHANDLE vis, DWORD msg, DWORD_PTR context)
{
	return vis ? ((VObject*)vis)->VisEvent (msg, context) : 0;
}

MESHHANDLE VulkanClient::clbkGetMesh (VISHANDLE vis, UINT idx)
{
	return vis ? ((VObject*)vis)->GetMesh (idx) : NULL;
}

void VulkanClient::clbkDeleteVessel (OBJHANDLE hVessel)
{
	if (scene) scene->DeleteVisual (hVessel);
}

// ======================================================================
// Textures and meshes

SURFHANDLE VulkanClient::clbkLoadTexture (const char *fname, DWORD flags)
{
	if (!ready) return NULL;
	return (SURFHANDLE)texmgr.Load (fname, true, false, (flags & 0x10) != 0); // (bit 4: optional, no error if missing)
}

void VulkanClient::clbkReleaseTexture (SURFHANDLE hTex)
{
	texmgr.Release ((VkTexture*)hTex);
}

bool VulkanClient::clbkReleaseSurface (SURFHANDLE surf)
{
	if (!surf) return false;
	if (scene) scene->DropView ((VkTexture*)surf);
	texmgr.Release ((VkTexture*)surf);
	return true;
}

bool VulkanClient::clbkRenderView (const RENDERVIEWSPEC *spec)
{
	return scene && scene->RequestView (*spec);
}

void VulkanClient::clbkIncrSurfaceRef (SURFHANDLE surf)
{
	texmgr.AddRef ((VkTexture*)surf);
}

bool VulkanClient::clbkGetSurfaceSize (SURFHANDLE surf, DWORD *w, DWORD *h)
{
	if (!surf) return false;
	*w = ((VkTexture*)surf)->width;
	*h = ((VkTexture*)surf)->height;
	return true;
}

bool VulkanClient::clbkSetMeshTexture (DEVMESHHANDLE hMesh, DWORD texidx, SURFHANDLE tex)
{
	return hMesh ? ((VkMesh*)hMesh)->SetTexture (texidx, (VkTexture*)tex) : false;
}

int VulkanClient::clbkSetMeshMaterial (DEVMESHHANDLE hMesh, DWORD matidx, const MATERIAL *mat)
{
	return hMesh ? ((VkMesh*)hMesh)->SetMaterial (matidx, mat) : 2;
}

int VulkanClient::clbkMeshMaterial (DEVMESHHANDLE hMesh, DWORD matidx, MATERIAL *mat)
{
	return hMesh ? ((VkMesh*)hMesh)->GetMaterial (matidx, mat) : 2;
}

int VulkanClient::clbkGetMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPREQUESTSPEC *grs)
{
	return hMesh ? ((VkMesh*)hMesh)->GetGroupData (grpidx, grs) : -2;
}

int VulkanClient::clbkEditMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPEDITSPEC *ges)
{
	return hMesh ? ((VkMesh*)hMesh)->EditGroup (grpidx, ges) : -2;
}

// ======================================================================
// Meshes

void VulkanClient::clbkStoreMeshPersistent (MESHHANDLE hMesh, const char *fname)
{
	if (hMesh && fname) meshNames[hMesh] = fname;
}

std::string VulkanClient::MeshName (MESHHANDLE hMesh) const
{
	auto it = meshNames.find (hMesh);
	return it != meshNames.end() ? it->second : std::string();
}

// ======================================================================
// Particle streams

oapi::ParticleStream *VulkanClient::clbkCreateParticleStream (PARTICLESTREAMSPEC *pss)
{
	if (!ready) return NULL;
	auto *ps = new VkParticleStream (this, &texmgr, pss, VkParticleStream::Kind::Generic);
	streams.push_back (ps);
	return ps;
}

oapi::ParticleStream *VulkanClient::clbkCreateExhaustStream (PARTICLESTREAMSPEC *pss,
	OBJHANDLE hVessel, const double *lvl, const VECTOR3 *ref, const VECTOR3 *dir)
{
	if (!ready) return NULL;
	auto *ps = new VkParticleStream (this, &texmgr, pss, VkParticleStream::Kind::Exhaust);
	ps->Attach (hVessel, ref, dir, lvl);
	streams.push_back (ps);
	return ps;
}

oapi::ParticleStream *VulkanClient::clbkCreateExhaustStream (PARTICLESTREAMSPEC *pss,
	OBJHANDLE hVessel, const double *lvl, const VECTOR3 &ref, const VECTOR3 &dir)
{
	if (!ready) return NULL;
	auto *ps = new VkParticleStream (this, &texmgr, pss, VkParticleStream::Kind::Exhaust);
	ps->Attach (hVessel, ref, dir, lvl);
	streams.push_back (ps);
	return ps;
}

oapi::ParticleStream *VulkanClient::clbkCreateReentryStream (PARTICLESTREAMSPEC *pss, OBJHANDLE hVessel)
{
	if (!ready) return NULL;
	auto *ps = new VkParticleStream (this, &texmgr, pss, VkParticleStream::Kind::Reentry);
	ps->Attach (hVessel, _V(0, 0, 0), _V(0, 0, 0), nullptr);
	streams.push_back (ps);
	return ps;
}

ParticleSystem *VulkanClient::Particles () const
{
	return scene ? scene->Particles () : nullptr;
}

void VulkanClient::DeleteStreams (bool all)
{
	// Deleting a stream that is still attached notifies its vessel
	// (ParticleStream destructor), so this is safe while vessels exist.
	size_t n = 0;
	for (auto *ps : streams) {
		if (all || ps->Expired()) delete ps;
		else streams[n++] = ps;
	}
	streams.resize (n);
}

// ======================================================================
// 2D panels

void VulkanClient::clbkRender2DPanel (SURFHANDLE *hSurf, MESHHANDLE hMesh, MATRIX3 *T, bool additive)
{
	clbkRender2DPanel (hSurf, hMesh, T, 1.0f, additive);
}

void VulkanClient::clbkRender2DPanel (SURFHANDLE *hSurf, MESHHANDLE hMesh, MATRIX3 *T, float alpha, bool additive)
{
	if (!r2d || !hMesh || !r2d->Begin (nullptr)) return;
	// Vertices are in panel pixels, mapped by scale and offset (the core adds
	// a half-pixel offset for D3D pixel centres, which is removed here)
	float sx = (float)T->m11, sy = (float)T->m22;
	float tx = (float)T->m13 + 0.5f, ty = (float)T->m23 + 0.5f;
	DWORD ngrp = oapiMeshGroupCount (hMesh);
	for (DWORD g = 0; g < ngrp; g++) {
		MESHGROUP *grp = oapiMeshGroup (hMesh, g);
		if (!grp || (grp->UsrFlag & 2) || !grp->nIdx || !grp->Vtx) continue;
		VkTexture *tex = nullptr;
		if (grp->TexIdx >= TEXIDX_MFD0) {
			DWORD mfd = grp->TexIdx - TEXIDX_MFD0;
			if (mfd < MAXMFD && !(tex = (VkTexture*)GetMFDSurface ((int)mfd))) continue;
		} else if (hSurf) {
			tex = (VkTexture*)hSurf[grp->TexIdx];
		} else {
			tex = (VkTexture*)oapiGetTextureHandle (hMesh, grp->TexIdx + 1); // the mesh's own textures
		}
		DrawState2D st;
		st.tex = tex;
		st.blend = additive ? Blend2D::Additive : Blend2D::Alpha;
		Vtx2D *v = r2d->AddTris (st, grp->nIdx);
		if (!v) return;
		for (DWORD i = 0; i < grp->nIdx; i++) {
			const NTVERTEX &p = grp->Vtx[grp->Idx[i] < grp->nVtx ? grp->Idx[i] : 0];
			v[i] = { sx * p.x + tx, sy * p.y + ty, p.tu, p.tv, 1.0f, 1.0f, 1.0f, alpha };
		}
	}
}

// ======================================================================
// Surfaces

SURFHANDLE VulkanClient::clbkLoadSurface (const char *fname, DWORD attrib, bool bPath)
{
	if (!ready) return NULL;
	// surfaces that are drawn to get a private copy
	bool writable = (attrib & (OAPISURFACE_RENDERTARGET | OAPISURFACE_GDI | OAPISURFACE_SKETCHPAD | OAPISURFACE_UNCOMPRESS)) != 0;
	return (SURFHANDLE)texmgr.Load (fname, !writable, bPath);
}

SURFHANDLE VulkanClient::clbkCreateSurfaceEx (DWORD w, DWORD h, DWORD attrib)
{
	return ready ? (SURFHANDLE)texmgr.CreateSurface (w, h) : NULL;
}

SURFHANDLE VulkanClient::clbkCreateSurface (DWORD w, DWORD h, SURFHANDLE hTemplate)
{
	return ready ? (SURFHANDLE)texmgr.CreateSurface (w, h) : NULL;
}

SURFHANDLE VulkanClient::clbkCreateTexture (DWORD w, DWORD h)
{
	return ready ? (SURFHANDLE)texmgr.CreateSurface (w, h) : NULL;
}

bool VulkanClient::clbkSetSurfaceColourKey (SURFHANDLE surf, DWORD ckey)
{
	if (!surf) return false;
	((VkTexture*)surf)->ckey = (ckey == SURF_NO_CK ? VkTexture::NO_CKEY : (ckey & 0xFFFFFF));
	return true;
}

bool VulkanClient::clbkBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD flag) const
{
	VkTexture *s = (VkTexture*)src;
	if (!r2d || !s) return false;
	return r2d->Blit ((VkTexture*)tgt, tgtx, tgty, s->width, s->height, s, 0, 0, s->width, s->height, flag & BLT_SRCCOLORKEY);
}

bool VulkanClient::clbkBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD srcx, DWORD srcy, DWORD w, DWORD h, DWORD flag) const
{
	if (!r2d || !src) return false;
	return r2d->Blit ((VkTexture*)tgt, tgtx, tgty, w, h, (VkTexture*)src, srcx, srcy, w, h, flag & BLT_SRCCOLORKEY);
}

bool VulkanClient::clbkScaleBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, DWORD tgtw, DWORD tgth,
	SURFHANDLE src, DWORD srcx, DWORD srcy, DWORD srcw, DWORD srch, DWORD flag) const
{
	if (!r2d || !src) return false;
	return r2d->Blit ((VkTexture*)tgt, tgtx, tgty, tgtw, tgth, (VkTexture*)src, srcx, srcy, srcw, srch, flag & BLT_SRCCOLORKEY);
}

bool VulkanClient::clbkFillSurface (SURFHANDLE surf, DWORD col) const
{
	if (!r2d) return false;
	VkTexture *t = (VkTexture*)surf;
	VkExtent2D ext = t ? VkExtent2D{ t->width, t->height } : ctx.Extent();
	return r2d->Fill (t, 0, 0, ext.width, ext.height, col);
}

bool VulkanClient::clbkFillSurface (SURFHANDLE surf, DWORD tgtx, DWORD tgty, DWORD w, DWORD h, DWORD col) const
{
	return r2d ? r2d->Fill ((VkTexture*)surf, tgtx, tgty, w, h, col) : false;
}

// ======================================================================
// Sketchpad and drawing tools

oapi::Sketchpad *VulkanClient::clbkGetSketchpad (SURFHANDLE surf)
{
	if (!r2d) return NULL;
	VkSketchpad *skp = new VkSketchpad (r2d.get(), fonts.get(), (VkTexture*)surf);
	if (!skp->Valid()) {
		delete skp;
		return NULL;
	}
	return skp;
}

void VulkanClient::clbkReleaseSketchpad (oapi::Sketchpad *sp)
{
	delete (VkSketchpad*)sp; // flushes the drawing batch
}

oapi::Font *VulkanClient::clbkCreateFont (int height, bool prop, const char *face, FontStyle style, int orientation) const
{
	return fonts ? fonts->Create (height, prop, face, 0, 400, style, orientation, 0.0f) : NULL;
}

oapi::Font *VulkanClient::clbkCreateFontEx (int height, char *face, int width, int weight, FontStyle style, float spacing) const
{
	return fonts ? fonts->Create (height, true, face, width, weight, style, 0, spacing) : NULL;
}

void VulkanClient::clbkReleaseFont (oapi::Font *font) const
{
	delete font;
}

oapi::Pen *VulkanClient::clbkCreatePen (int style, int width, DWORD col) const
{
	return new VkPen (style, width, col);
}

void VulkanClient::clbkReleasePen (oapi::Pen *pen) const
{
	delete pen;
}

oapi::Brush *VulkanClient::clbkCreateBrush (DWORD col) const
{
	return new VkBrush (col);
}

void VulkanClient::clbkReleaseBrush (oapi::Brush *brush) const
{
	delete brush;
}

// ======================================================================
// ImGui

static void ImGuiCheckResult (VkResult res)
{
	if (res != VK_SUCCESS) vkc::Check (res, "ImGui Vulkan backend");
}

void VulkanClient::clbkImGuiInit ()
{
	if (!ready) return;
	ImGuiIO &io = ImGui::GetIO();
	io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable; // dialogs stay inside the render window

	ImGui_ImplSDL3_InitForVulkan (window);

	ImGui_ImplVulkan_InitInfo ii{};
	ii.ApiVersion = VK_API_VERSION_1_3;
	ii.Instance = ctx.instance;
	ii.PhysicalDevice = ctx.physicalDevice;
	ii.Device = ctx.device;
	ii.QueueFamily = ctx.queueFamily;
	ii.Queue = ctx.queue;
	ii.DescriptorPoolSize = 64;
	ii.MinImageCount = 2;
	ii.ImageCount = ctx.swapchainImageCount;
	ii.UseDynamicRendering = true;
	ii.PipelineInfoMain.PipelineRenderingCreateInfo = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
	ii.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
	ii.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &ctx.colorFormat;
	ii.PipelineInfoMain.PipelineRenderingCreateInfo.depthAttachmentFormat = VK_FORMAT_UNDEFINED; // drawn after the scene, without depth
	ii.CheckVkResultFn = ImGuiCheckResult;
	ImGui_ImplVulkan_Init (&ii);
	imguiReady = true;
}

void VulkanClient::clbkImGuiShutdown ()
{
	if (!imguiReady) return;
	ctx.WaitIdle ();
	ImGui_ImplVulkan_Shutdown ();
	ImGui_ImplSDL3_Shutdown ();
	imguiReady = false;
}

void VulkanClient::clbkImGuiNewFrame ()
{
	if (!imguiReady) return;
	ImGui_ImplVulkan_NewFrame ();
	ImGui_ImplSDL3_NewFrame ();
}

uint64_t VulkanClient::clbkImGuiSurfaceTexture (SURFHANDLE surf)
{
	// texture descriptor sets use a layout identical to the ImGui backend's
	return surf ? (uint64_t)((VkTexture*)surf)->set : 0;
}
