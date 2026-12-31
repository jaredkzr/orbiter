// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Orbiter graphics client using Vulkan for rendering and SDL3 for the
// render window and user input.
// =======================================================================

#ifndef __VULKANCLIENT_H
#define __VULKANCLIENT_H

#include "Exposure.h"
#include "GraphicsAPI.h"
#include "VkContext.h"
#include "VkTexture.h"
#include "MaterialConfig.h"
#include "TestInput.h"
#include "RemoteControl.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <future>

struct SDL_Window;
class Scene;
class Renderer2D;
class FontManager;
class VkParticleStream;
class PostFX;

class VulkanClient : public oapi::GraphicsClient {
public:
	explicit VulkanClient (HINSTANCE hInstance);
	~VulkanClient ();

	vkc::Context *Ctx () { return &ctx; }
	TextureManager *TexMgr () { return &texmgr; }
	/// The exposure of the frame about to be drawn, from the light at the place (Exposure.h; by Scene::BeginFrame,
	/// after Scene::MeterLight), and what goes with it: the meter's settings, the lens's stray light, the picture style's
	void CameraExposure ();

	// --- initialisation and session ---
	bool clbkInitialise () override;
	HWND clbkCreateRenderWindow () override;
	void clbkPostCreation () override;
	void clbkOptionChanged (DWORD cat, DWORD item) override;
	int clbkGetSettings (const oapi::GraphicsSetting **list) override;
	void clbkSetSetting (int index, float value) override;
	void clbkSaveSettings () override;
	void clbkCloseSession (bool fastclose) override;
	void clbkDestroyRenderWindow (bool fastclose) override;
	bool clbkUseLaunchpadVideoTab () const override { return false; }

	// --- per-frame ---
	void clbkUpdate (bool running) override;
	void clbkRenderScene () override;
	bool clbkRenderView (const RENDERVIEWSPEC *spec) override;
	void clbkTimeJump (double simt, double simdt, double mjd) override;
	bool clbkDisplayFrame () override;

	// --- render parameters ---
	bool clbkFullscreenMode () const override { return false; }
	void clbkGetViewportSize (DWORD *width, DWORD *height) const override;
	bool clbkGetRenderParam (DWORD prm, DWORD *value) const override;

	// --- visuals ---
	int clbkVisEvent (OBJHANDLE hObj, VISHANDLE vis, DWORD msg, DWORD_PTR context) override;
	MESHHANDLE clbkGetMesh (VISHANDLE vis, UINT idx) override;
	void clbkNewVessel (OBJHANDLE hVessel) override {}
	void clbkDeleteVessel (OBJHANDLE hVessel) override;

	// --- screenshots ---
	bool clbkSaveSurfaceToImage (SURFHANDLE surf, const char *fname,
		oapi::ImageFileFormat fmt, float quality = 0.7f) override;
	bool SaveSurface (const VkTexture *t, const char *fname, bool png, float quality);
	bool clbkSaveFrameScaled (const char *fname, DWORD width, DWORD height, float quality, bool later) override; // [creator]

	// --- particle streams ---
	oapi::ParticleStream *clbkCreateParticleStream (PARTICLESTREAMSPEC *pss) override;
	oapi::ParticleStream *clbkCreateExhaustStream (PARTICLESTREAMSPEC *pss,
		OBJHANDLE hVessel, const double *lvl, const VECTOR3 *ref, const VECTOR3 *dir) override;
	oapi::ParticleStream *clbkCreateExhaustStream (PARTICLESTREAMSPEC *pss,
		OBJHANDLE hVessel, const double *lvl, const VECTOR3 &ref, const VECTOR3 &dir) override;
	oapi::ParticleStream *clbkCreateReentryStream (PARTICLESTREAMSPEC *pss, OBJHANDLE hVessel) override;
	const std::vector<VkParticleStream*> &ParticleStreams () const { return streams; }
	/// GPU particles (null before the scene exists)
	class ParticleSystem *Particles () const;

	// --- meshes ---
	void clbkStoreMeshPersistent (MESHHANDLE hMesh, const char *fname) override;
	/// file name of a mesh loaded by the core (empty if unknown)
	std::string MeshName (MESHHANDLE hMesh) const;
	const MaterialConfig &Materials () const { return materials; }

	// --- 2D panels ---
	void clbkRender2DPanel (SURFHANDLE *hSurf, MESHHANDLE hMesh, MATRIX3 *T, bool additive = false) override;
	void clbkRender2DPanel (SURFHANDLE *hSurf, MESHHANDLE hMesh, MATRIX3 *T, float alpha, bool additive = false) override;

	// --- surfaces ---
	SURFHANDLE clbkLoadSurface (const char *fname, DWORD attrib, bool bPath = false) override;
	SURFHANDLE clbkCreateSurfaceEx (DWORD w, DWORD h, DWORD attrib) override;
	SURFHANDLE clbkCreateSurface (DWORD w, DWORD h, SURFHANDLE hTemplate = NULL) override;
	SURFHANDLE clbkCreateTexture (DWORD w, DWORD h) override;
	bool clbkSetSurfaceColourKey (SURFHANDLE surf, DWORD ckey) override;
	bool clbkBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD flag = 0) const override;
	bool clbkBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, SURFHANDLE src, DWORD srcx, DWORD srcy, DWORD w, DWORD h, DWORD flag = 0) const override;
	bool clbkScaleBlt (SURFHANDLE tgt, DWORD tgtx, DWORD tgty, DWORD tgtw, DWORD tgth,
		SURFHANDLE src, DWORD srcx, DWORD srcy, DWORD srcw, DWORD srch, DWORD flag = 0) const override;
	bool clbkFillSurface (SURFHANDLE surf, DWORD col) const override;
	bool clbkFillSurface (SURFHANDLE surf, DWORD tgtx, DWORD tgty, DWORD w, DWORD h, DWORD col) const override;

	// --- sketchpad and drawing tools ---
	oapi::Sketchpad *clbkGetSketchpad (SURFHANDLE surf) override;
	void clbkReleaseSketchpad (oapi::Sketchpad *sp) override;
	oapi::Font *clbkCreateFont (int height, bool prop, const char *face, FontStyle style = FontStyle::FONT_NORMAL, int orientation = 0) const override;
	oapi::Font *clbkCreateFontEx (int height, char *face, int width = 0, int weight = 400, FontStyle style = FontStyle::FONT_NORMAL, float spacing = 0.0f) const override;
	void clbkReleaseFont (oapi::Font *font) const override;
	oapi::Pen *clbkCreatePen (int style, int width, DWORD col) const override;
	void clbkReleasePen (oapi::Pen *pen) const override;
	oapi::Brush *clbkCreateBrush (DWORD col) const override;
	void clbkReleaseBrush (oapi::Brush *brush) const override;

	// --- textures and meshes ---
	SURFHANDLE clbkLoadTexture (const char *fname, DWORD flags = 0) override;
	void clbkReleaseTexture (SURFHANDLE hTex) override;
	bool clbkReleaseSurface (SURFHANDLE surf) override;
	void clbkIncrSurfaceRef (SURFHANDLE surf) override;
	bool clbkGetSurfaceSize (SURFHANDLE surf, DWORD *w, DWORD *h) override;
	bool clbkSetMeshTexture (DEVMESHHANDLE hMesh, DWORD texidx, SURFHANDLE tex) override;
	int clbkSetMeshMaterial (DEVMESHHANDLE hMesh, DWORD matidx, const MATERIAL *mat) override;
	int clbkMeshMaterial (DEVMESHHANDLE hMesh, DWORD matidx, MATERIAL *mat) override;
	int clbkGetMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPREQUESTSPEC *grs) override;
	int clbkEditMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPEDITSPEC *ges) override;

	// --- ImGui ---
	void clbkImGuiInit () override;
	void clbkImGuiShutdown () override;
	void clbkImGuiNewFrame () override;
	void clbkImGuiRenderDrawData () override;
	uint64_t clbkImGuiSurfaceTexture (SURFHANDLE surf) override;

private:
	SDL_Window *window = nullptr;
	vkc::Context ctx;
	TextureManager texmgr;
	std::unique_ptr<Scene> scene;
	std::unique_ptr<Renderer2D> r2d;
	std::unique_ptr<FontManager> fonts;
	std::unique_ptr<PostFX> postfx;
	MaterialConfig materials;
	std::map<MESHHANDLE, std::string> meshNames;
	std::vector<VkParticleStream*> streams; // owned: the core only detaches them
	void DeleteStreams (bool all);
	bool ready = false;      // device initialised
	bool imguiReady = false;
	bool offscreen = false;   // render into images, without showing a window
	bool frameActive = false; // a frame is being recorded
	bool windowShown = false;
	void ShowWindow ();
	/// The loading's hold: before the session's first frame, frames that
	/// stream the view's tiles, cities and scatter (the simulation held)
	/// until they are in, at most ORBITER_VK_WARMUP_S (default 3; 0: none)
	void WarmUp ();
	void DrawHoldOverlay ();
	void UploadGlyphs ();
	bool warmedUp = false;
	exposure::Automatic autoExposure;
	double exposureTime = -1.0; // (its last step, wall clock [s])
	void ApplyVideoMode ();
	void CaptureBackbuffer (const std::string &path, bool async = false);
	std::vector<std::future<void>> writers; // image files being written
	void Teardown ();
	std::unique_ptr<TestInput> testInput; // ORBITER_VK_TEST_INPUT: scripted input (tests)
	std::unique_ptr<RemoteControl> remote; // ORBITER_VK_REMOTE: input from a socket (playtesting)
	unsigned long long updateCount = 0;    // frames (clbkUpdate calls)
	std::string autoScreenshot;   // ORBITER_VK_SCREENSHOT: file written at frame autoScreenshotFrame
	unsigned autoScreenshotFrame = 60;
	bool shotNoUi = false;        // ORBITER_VK_SCREENSHOT_NOUI=1: the screenshot without the user interface
	/// This frame is the screenshot's, taken without the user interface
	bool hideUi = false;          // ORBITER_VK_HIDE_UI=1: no user interface drawn at all (video capture)
	bool CleanShotFrame () const { return hideUi || (shotNoUi && !autoScreenshot.empty() && frameCount + 1 == autoScreenshotFrame); }
	unsigned frameCount = 0;
	std::string videoDir;         // ORBITER_VK_VIDEO: frames written as PNGs before the screenshot frame
	unsigned videoFrames = 0;     // ORBITER_VK_VIDEO_FRAMES
	unsigned videoIndex = 0;
	std::string videoFile;        // ORBITER_VK_VIDEO_FILE: every frame streamed to ffmpeg, encoded to this file (no frames on disk)
	double videoFps = 30.0;       // ORBITER_VK_VIDEO_FPS
	FILE *videoPipe = nullptr;    // (ffmpeg's stdin, opened at the first frame)
	unsigned videoStreamed = 0;
	void StreamFrame ();
	void CloseVideo ();
	FILE *frameTimes = nullptr;   // ORBITER_VK_FRAMETIMES: per frame, the wall-clock interval and GPU times
	std::unique_ptr<class PerfLog> perfLog; // (always on: PerfLog.h)
	bool Timing () const { return frameTimes || perfLog; }
	void WritePerfLog ();
	uint64_t PerfViewKey (std::string *text) const;
	double lastFrameWall = -1.0;  // [s]
	unsigned frameTimesCount = 0;
	double renderStart = 0.0;     // [s] clbkRenderScene's start
	double updateEnd = -1.0;      // [s] clbkUpdate's end
	double displayEnd = -1.0;     // [s] clbkDisplayFrame's end (the frame submitted)
	double displayWait = 0.0;     // [ms] the waits on the GPU up to then
};

#endif // !__VULKANCLIENT_H
