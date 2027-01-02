// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Scene: camera, visual objects and render passes
// =======================================================================

#ifndef __SCENE_H
#define __SCENE_H

#include "LampMap.h"
#include "VkContext.h"
#include "GalacticFrame.h"
#include "VkMath.h"
#include "RayTracing.h"
#include "Plumes.h"
#include "Plasma.h"
#include "PlasmaTrail.h"
#include "ReentryTrail.h"
#include "SkySettings.h"
#include "FrameState.h"
#include "SkyAmbient.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <future>
#include <map>
#include <memory>
#include <vector>

class VulkanClient;
class VObject;
class VVessel;
class VkMesh;
namespace vkcity { class Kit; }
class StarSphere;
class StarField;
class GalaxySky;
class VkTexture;
class TileRenderer;
class AtmosphereRenderer;
class ShadowMap;

/// Per-draw push constants of the mesh pipeline (must match mesh.vert/frag)
struct MeshPushConstants {
	float modelView[16];
	float diffuse[4];
	float emissive[4]; // a: 1 = unlit
	float specular[4]; // a: specular power
	float light[4];    // rgb: sunlight reaching the object
	float pbr[4];      // metalness, roughness, reflectivity, dielectric F0 scale
	float heat[4];     // xyz: direction of motion through the air (view), w: heating glow 0..1
	float maps[4];     // x: flags of the additional texture maps present (TexMaps::flags)
};

/// Opaque and transparent geometry of the main pass; Depth: opaque geometry
/// into the ambient occlusion prepass
enum class RenderPass { Opaque, Transparent, Depth };

/// Local light source (vessel light emitter), global frame
struct LightSource {
	VECTOR3 pos, dir;
	float col[3];
	double range;
	double att[3];
	bool spot;
	double umbra, penumbra; // full cone angles [rad]
	uint32_t owner;         // VObject::Id of the vessel carrying it
	double shadowOfs;       // shadow rays start this far along dir (spot light emitters inside the hull)
	double radius = 0.0;    // a point light's source radius [m] (an extended source: a flame; lights.glsl)
	double sortRange = 0.0; // its reach for the order of the lights (if above range: the range capped)
	float smoke = 1.0f;     // the share of its light the smoke takes (a flame: its drawn radiance over its light's; VObjects.cpp)
	bool cabin = false;     // lights cabins only (VkMesh::GRP_CABIN; lights.glsl)
	bool window = false;    // of cabins: the glow outside their windows, brightest towards dir (rtlight_trace.comp WindowGlow): by rays only
	float lit = 1.0f;       // a flame just lit: the share of its light shown yet (exposure::PlumeLit)
	bool jet = false;       // an attitude thruster's flame
	bool flame = false;     // an engine's flame: shadowed by the dust and smoke around it (lights.glsl FlameOcc)
	uint64_t room = 0;      // a lamp in a room, a bay or a well: its key (RoomLight), its light ends at what it meets
};
constexpr int MAX_LIGHTS = 64; // must match frame.glsl (the nearest; each costs every lit pixel a test: 64 in use ~0.6 ms more than 26 at 1080p, RX 9070 XT)
/// A base's runway with markings, as the shaders take it (frame.glsl
/// runways[], 4 vec4; mesh.frag Runway): base frame [m]
///   [0] END1 (x, z), the unit vector along it (x, z)
///   [1] its length, half width, overruns at END1 and END2
///   [2] markings (RWMARK_xxx), surface (RWSURF_xxx), concrete ends [m], a seed
///   [3] designators at END1 and END2 (VBase: digits and letter coded)
struct RunwayGpu { float v[16]; };
constexpr int MAX_RUNWAYS = 32; // must match frame.glsl
/// A base's landing pad with markings, as the shaders take it (frame.glsl
/// pads[], 3 vec4; pad.glsl): base frame [m]
///   [0] its centre (x, z), cos, sin of its rotation
///   [1] its scale, shape (PADSHAPE_xxx), number, surface (PADSURF_xxx)
///   [2] the pavers' tint (rgb: the local ground's colour over theirs), a seed
struct PadGpu { float v[12]; };
constexpr int MAX_PADS = 64; // must match frame.glsl
/// [basebuilder] M8: a base's road or the ground patch under one of its pieces, as
/// the shaders take it (frame.glsl marks[], 3 vec4; mark.glsl): base frame [m]
///   [0] its centre (x, z), cos, sin of its direction (its length along it)
///   [1] half its length, half its width, type (GROUNDMARK_xxx), surface (GMSURF_xxx)
///   [2] (rgb unused), a seed
struct MarkGpu { float v[12]; };
constexpr int MAX_MARKS = 256; // must match frame.glsl

/// Replacement texture for a mesh group, rendered unlit (e.g. VC MFD displays)
struct GroupTexOverride {
	uint32_t group;
	VkTexture *tex;
	bool additive;
	bool off = false; // (a display switched off: dark)
};

class Scene {
public:
	explicit Scene (VulkanClient *gc);
	~Scene ();

	bool Init ();
	void Shutdown ();

	/// Per-frame update of the visual list (called from clbkUpdate)
	void Update ();
	/// Record the scene into the current frame's command buffer
	void Render ();
	/// Render the sun shadow map (before the main rendering scope)
	void RenderShadows ();
	/// a frame of the loading's hold (VulkanClient::WarmUp): the planets'
	/// tiles, cities and scatter streamed, nothing drawn; whether any are
	/// still coming
	bool WarmUpStep (bool report = false);
	bool warmingUp = false; // (the loading's hold: streaming budgets raised)
	/// whether something that takes a good part of a frame (a base's visual,
	/// a planet's plants) may be made now: one a frame
	bool MayMake ()
	{
		if (MakeNow ()) return true;
		if (madeOne || (Elapsed () > 0.02 && held < 5)) { held++; return false; }
		held = 0;
		return madeOne = true;
	}
	/// nothing is to be spread over frames: the loading, or a fixed frame time
	bool MakeNow () const { return !shown || warmingUp || vkc::FixedFrames (); }
	bool madeOne = false;
	bool shown = false; // (a picture shown: until then all that is new is the loading's)
	int held = 0;
	VECTOR3 updatePos{};
	OBJHANDLE updateTarget = nullptr;
	unsigned updates = 0;
	bool jumped = false; ///< the camera went to another ship far away in this frame (Update)
	/// [s] since the last frame was rendered: this frame so far
	double Elapsed () const { return std::chrono::duration<double> (std::chrono::steady_clock::now () - rendered).count (); }
	std::chrono::steady_clock::time_point rendered = std::chrono::steady_clock::now ();

	VObject *GetVisual (OBJHANDLE hObj);
	/// \param later let go in a frame with time for it (a ship's: 5 ms), its object still there
	void DeleteVisual (OBJHANDLE hObj, bool later = false);

	// --- accessed by visual objects during rendering ---
	VulkanClient *Client () const { return gc; }
	VkCommandBuffer Cmd () const;
	const VECTOR3 &CameraPos () const { return camPos; }
	/// whether a sphere (centre relative to the camera, global frame) may be in view
	/// (relativistic view: where it is seen, aberrated, its size seen 1/D times)
	bool SphereInView (const VECTOR3 &rel, double radius) const
	{
		double d = length (rel);
		if (d <= radius) return true;
		VECTOR3 fwd = { camRot.m13, camRot.m23, camRot.m33 };
		VECTOR3 n = rel / d;
		double grow = 1.0;
		if (relOn) {
			double b2 = dotp (relBeta, relBeta), g = 1.0 / sqrt (1.0 - b2), nb = dotp (n, relBeta);
			n = (n + relBeta * (g * g / (g + 1.0) * nb + g)) / (g * (1.0 + nb));
			grow = 1.0 / (g * (1.0 + nb)); // (1/D: angles near n magnified)
		}
		double cosA = dotp (n, fwd) / length (n);
		double half = atan (tanAperture * sqrt (1.0 + (double)viewW * viewW / ((double)viewH * viewH)));
		return acos (std::clamp (cosA, -1.0, 1.0)) < half + std::min (3.2, 1.2 * grow * asin (std::min (1.0, radius / d)));
	}
	/// Relativistic view: the camera's target faster than REL_VIEW_MIN (0.001 c):
	/// the scene seen aberrated and Doppler shifted, objects where their light left
	/// them. ORBITER_VK_RELVIEW=0: off; ORBITER_VK_RELVIEW_BETA=b (along the view)
	/// or bx,by,bz (global frame): a velocity [c] forced (tests, pictures)
	bool RelView () const { return relOn; }
	VkImageView PrepassView () const; ///< linear view depth in w (the relativistic view's vessel pixels)
	/// Relativistic view: a radiance (linear RGB) of something at rest at
	/// gpos (global), as seen: Doppler shifted (unchanged when off). For
	/// what is not in the prepass (the Sun): the rest is shifted after the scene
	void RelShiftColour (const VECTOR3 &gpos, float rgb[3]) const;
	/// the camera's own vessel in view space: centre, radius (0: none)
	void RelSelfView (float out[4]) const;
	const VECTOR3 &RelBeta () const { return relBeta; } ///< the camera's velocity [c], global frame (0: off)
	VECTOR3 RelBetaView () const { return relOn ? view.TransformPoint (relBeta) : _V(0, 0, 0); } ///< in view space
	/// where an object is seen: where it was when its light left it
	/// (oapiGetObservedPos: in the relativistic view the global frame's,
	/// aberrated when drawn; slower, only objects fast relative to the camera)
	void ObservedPos (OBJHANDLE h, VECTOR3 &p) const;
	/// object-to-view transform for an object at global position gpos with rotation grot
	Mat4 ModelView (const VECTOR3 &gpos, const MATRIX3 &grot) const;
	/// An object's meshes drawn into the prepass from here to FlushRT: their
	/// static groups in one structure for rays, where their model-view is mv
	/// (a cabin's meshes fill the same space: a ray would search each)
	void JoinRT (const Mat4 &mv);
	void FlushRT ();
	void DrawMesh (const VkMesh *mesh, const Mat4 &modelView, RenderPass pass,
		const std::vector<Mat4> *groupTransforms = nullptr, const std::vector<uint8_t> *groupVisible = nullptr,
		const std::vector<GroupTexOverride> *texOverride = nullptr, const std::vector<Mat4> *prevGroupTransforms = nullptr);
	/// Instances of a mesh (opaque and alpha-tested groups; depth or opaque
	/// pass): transforms object -> global frame relative to the camera, as
	/// rows of a 3x4 matrix (INSTANCE_STRIDE bytes each), in buffer inst
	/// from byte instOfs. Lit and moving as set for the current object.
	/// frameToView: if set, the transforms are in that frame instead (e.g. a
	/// planet frame relative to an anchor: view * its rotation and position
	/// relative to the camera). impostor: the mesh is a plant's impostor
	/// (impostor_inst.vert), shrunk away over the last 15% of range [m].
	static constexpr uint32_t INSTANCE_STRIDE = 48;
	void DrawMeshInstanced (const VkMesh *mesh, VkBuffer inst, VkDeviceSize instOfs, uint32_t count, RenderPass pass,
		const Mat4 *frameToView = nullptr, bool impostor = false, float range = 0.0f, const float *tint = nullptr);
	/// Buildings of the procedural cities (CityKit; building.vert): indices
	/// [firstIndex, +nIndex) of a shape in ib (vertices in vb,
	/// BUILDING_VERTEX bytes each), count instances (BUILDING_INSTANCE bytes
	/// each) in inst from byte instOfs, in the frame frameToView maps to the
	/// view; kit: the set of the kit's material array; hour: the local
	/// solar time [h] (lit windows at night). Lit and moving as set for the
	/// current object.
	static constexpr uint32_t BUILDING_VERTEX = 52, BUILDING_INSTANCE = 80;
	/// base: a base's buildings (no fade by distance or the camera's altitude)
	void DrawBuildings (VkBuffer vb, VkBuffer ib, uint32_t firstIndex, uint32_t nIndex, VkBuffer inst, VkDeviceSize instOfs,
		uint32_t count, RenderPass pass, const Mat4 &frameToView, VkDescriptorSet kit, float hour = 12.0f, bool base = false);
	/// Buildings of the cities far off (CityFar; cityfar.glsl): the first count of
	/// inst (16 bytes each) in a tile's frame; ib: a box's 18 indices
	void DrawFarBuildings (VkBuffer ib, VkBuffer inst, uint32_t count, RenderPass pass, const Mat4 &frameToView, const float thin[4], float hour);
	/// How far the cities' buildings under 10 m and the higher ones are drawn in
	/// full [m] while the far ones are drawn (CityFar, every frame; 0: they are not)
	void SetCityNear (float low, float high) { cityNear[0] = low, cityNear[1] = high; }
	/// the building kit of the bases' generic buildings (made on first use)
	vkcity::Kit *BaseKit ();
	bool BaseKitReady (); // (made: BaseKit does not wait)
	/// Street lamps of the cities (lamp.vert): count instances in buf (four
	/// floats each: position, LED or not) in the frame frameToView maps to
	/// the view, with origin centre (planet frame); sun: direction to the sun
	/// (planet frame); drawn from fadeFrom fading out to range [m], halfSize
	/// [m], brightness bright
	void DrawLamps (VkBuffer buf, uint32_t count, const Mat4 &frameToView, const VECTOR3 &centre, const VECTOR3 &sun,
		float fadeFrom, float range, float halfSize, float bright, VkDeviceSize ofs = 0);
	/// The road map of the cities around the camera (CityField; tile
	/// shading): textures of its fine and coarse level (r: asphalt, g:
	/// pavement; null: none), on the tangent plane at centre (planet frame)
	/// with axes X, Y (planet frame, unit), their sizes [m]
	/// a base's lamp map is about to go
	void ForgetLampMap (VkTexture *t) { if (lampRef.tex == t) lampRef = LampMapRef (); for (auto &b : lampBound) if (b == t) b = nullptr; }
	/// the light the lamps of a base of hPlanet nearby throw into its air (lampglow.glsl): the groups' places from
	/// the camera (global frame) and strengths [scene units x m]; returns their number (at most 4)
	int LampGlow (OBJHANDLE hPlanet, VECTOR3 p[4], double k[4]) const;
	/// the volumetric clouds over the scene, a lit base's air before them
	void ComposeClouds ();
	/// how far the camera is at a base whose lamps light its ground (1: over it, 0: 4 km off)
	double AtLampLight () const;
	/// a planet that stands large (over some 8 degrees) in a moon's sky, seen from the camera: 1 (Jupiter over Io), under 3 degrees 0 (the Earth over the Moon)
	double PlanetInSky () const;
	/// the setting for local light sources (Orbiter.cfg EnableLocalLights)
	bool LocalLights () const;
	void SetCityMap (VkTexture *const (&map)[5], OBJHANDLE hPlanet, const VECTOR3 &centre,
		const VECTOR3 &X, const VECTOR3 &Y, double fineSize, double coarseSize, double farSize, int rules = 1);
	/// The camera's altitude above the ground of the planet with cities [m]
	/// (CityField, every frame; 0: none): the shaders' hand-off from the
	/// procedural city to the night light texture (frame.city[3].w)
	void SetCityAltitude (float alt) { cityAlt = alt; }
	/// A mesh into the ray tracing scene of this frame (without drawing it)
	/// (shadowOnly: a stand-in that only blocks light; colour: in place of its materials')
	void AddMeshRT (const VkMesh *mesh, const Mat4 &modelView, bool shadowOnly = false, const float *colour = nullptr);
	/// the camera's view matrix (global frame relative to the camera -> view)
	const Mat4 &View () const { return view; }
	/// Per-frame uniforms and state (after RenderShadows, before the prepass)
	void BeginFrame ();
	/// Opaque geometry into the ambient occlusion prepass, and the occlusion
	void RenderPrepass ();
	/// Temporal anti-aliasing of the rendered scene (after Render). Returns
	/// the image post-processing reads (the scene image if it is off).
	VkImageView ResolveTemporal (VkExtent2D &size);
	/// incremented at the start of each frame (RenderShadows)
	uint64_t FrameNo () const { return frameNo; }
	void DrawSphere (const Mat4 &modelView, const float colour[4], bool unlit, VkTexture *tex = nullptr);
	VkBuffer SphereVtx () const { return sphereVtx.buffer; }
	VkBuffer SphereIdx () const { return sphereIdx.buffer; }
	uint32_t SphereNIdx () const { return sphereNIdx; }
	/// draw indexed NTVERTEX geometry (32-bit indices) with a texture and
	/// diffuse colour, opaque or alpha-blended
	/// planetary rings (shadow: their shadow over the planet's sphere,
	/// multiplied); ring: inner and outer radius [planet radii], sunlight
	/// factor, texture layout (0 radial, 1 legacy); legacy: its fo, fi, nrad
	void DrawRing (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &modelView, VkTexture *tex,
		const float ring[4], const float legacy[4], bool shadow);
	void DrawGeometry (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &modelView,
		VkTexture *tex, const float colour[4], bool unlit, bool blend);
	double PixelSize (double size, double dist) const;

	/// Fraction of the sun's disc visible from a global position (planets
	/// may eclipse it); also sets the sunlight used by subsequent DrawMesh calls
	double Sunlight (const VECTOR3 &gpos);
	/// the same, without setting the light of the objects drawn next
	/// (exclude: a body not counted, e.g. the one the point is on)
	double SunVisibility (const VECTOR3 &gpos, OBJHANDLE exclude = nullptr) const;
	void SetObjectLight (double f) { objLight = (float)f; }
	/// the fill light (PostFX::Look) of the objects drawn next, a share of the
	/// style's (Sunlight sets it to 1): it stands for the light that sunlit
	/// things about them throw back, so on the ground it goes with the sun's
	/// height (GroundFill); a ship keeps all of it
	void SetObjectFill (double f) { objFill = (float)f; }
	/// the fill light of what stands on the ground at a global position: all of
	/// it from a sun 9 degrees up, none at the horizon (tile_main.glsl: the same
	/// for the ground itself)
	/// how many times brighter than the camera's exposure has them the stars are drawn
	float StarsShown () const;
	/// the light from all sides at p, without lamps: the star's, the planets', the sky's
	double DayLight (const VECTOR3 &p, double sunShare = 1.0) const; // (sunShare: of the direct sunlight)
	/// what the air of body hp leaves of the star's light at p
	double AirClear (OBJHANDLE hp, const VECTOR3 &p) const;
	double GroundFill (const VECTOR3 &gpos) const;
	/// what TerrainSunVisibility keeps of a place between its searches
	struct HillSight {
		/// first: the answer until the first search about a body is done (it is
		/// waited for with a fixed frame time only)
		explicit HillSight (double first = 1.0): first (first) {}
		~HillSight () { Stop (); }
		void Stop () { // (waits for the tile being read at most)
			if (stop) *stop = true;
			if (job.valid ()) job.get ();
			stop.reset (), tiles.reset (), body = nullptr, seen = -1.0;
		}
		const double first;
		OBJHANDLE body = nullptr, jobBody = nullptr; // (the answer's, the search's)
		uint64_t frame = ~0ull; // (the frame of the last call: several passes ask)
		double wait = 0.0;      // [s] to the next search
		double target = 1.0, seen = -1.0;
		VECTOR3 from = {0, 0, 0}; // (where the last search began, in the body's frame)
		std::shared_ptr<std::vector<ElevationTile>> tiles; // (its own: a search runs on a thread)
		std::shared_ptr<std::atomic<bool>> stop;
		std::future<double> job; // (the next answer)
	};
	/// how much of the star's disc the terrain leaves to a place (0..1; its hills, not the body's sphere: SunVisibility)
	double TerrainSunVisibility (const VECTOR3 &gpos, HillSight &h);
	/// how dark it is about the objects drawn next (0 day .. 1 night): night-only
	/// emission (MAP_NIGHT_BIT: windows) scaled by it; 1 unless an object sets it
	void SetObjectNight (float f) { objNight = f; }
	/// a base's ground in subsequent DrawMesh calls (its runways and pads:
	/// the fine detail of mesh.frag GroundDetail; its runway groups'
	/// markings, from frame runways[first, first + count); its pad groups'
	/// from pads[]: CollectGroundMarks)
	/// ([basebuilder] M8: its road and patch groups' looks from marks[first, first + count))
	void SetBaseGround (bool on, int rwFirst = 0, int rwCount = 0, int padFirst = 0, int padCount = 0, int markFirst = 0, int markCount = 0)
	{ groundOn = on, groundRw[0] = rwFirst, groundRw[1] = rwCount, groundPad[0] = padFirst, groundPad[1] = padCount, groundMark[0] = markFirst, groundMark[1] = markCount; }
	/// the next meshes are a base's: on its night side they are lit as the terrain is
	void SetBaseObject (bool on) { objBase = on; }
	float ObjectLight () const { return objLight; }
	/// Of a cabin (VkMesh::GRP_CABIN): displays, lit legends and lamps that only the cockpit sees follow the camera's exposure, as avionics follow the
	/// The cabin's light by rays (what stands outside its windows does not shine through its walls)
	bool RaysInCabin () const;
	/// light around them: a display's white (emission 1) shows at about 0.8 of the picture's white by day and by night.
	float CockpitGain () const { return 0.8f / (7.5e-3f * std::max (displayExposure, 1e-6f)); }
	/// The next meshes are a cabin's inside: the gain on their emission, and lit by cabin lamps only
	/// The vessel being drawn is seen from its own cockpit (without its GRP_OUTSIDE groups)
	void SetInside (bool on);
	/// the next meshes were moved in this frame, as a whole, from was to now (VESSEL::SetMeshTransform; null: not)
	void SetMoved (const Mat4 *was, const Mat4 *now) { objWas = was, objNow = now; }
	void SetCabin (bool on)
	{
		objCabin = on, cabinDrawn |= on;
		displayGain = on ? CockpitGain () : objOldCabin ? std::min (CockpitGain (), 1.0f) : 1.0f;
	}
	/// Before SetCabin: the next mesh is an older ship's cockpit, seen from inside. Lit as any mesh, but what it emits - its
	/// displays, and its walls, all of them self-lit - not over what the exposure takes: by night they were white
	void SetOldCabin (bool on) { objOldCabin = on; }
	/// emission added to transparent (glass) groups of subsequent DrawMesh calls
	void SetObjectGlassGlow (const float g[3]) { for (int i = 0; i < 3; i++) objGlassGlow[i] = g[i]; }
	/// aerodynamic heating glow of subsequent DrawMesh calls: windward
	/// direction (view space) and strength 0..1
	void SetObjectHeat (const VECTOR3 &dir, float strength)
	{ objHeat[0] = (float)dir.x, objHeat[1] = (float)dir.y, objHeat[2] = (float)dir.z, objHeat[3] = strength; }
	/// Motion of the next objects drawn into the prepass: their model-view
	/// transform now and in the previous frame (rigid)
	void SetObjectMotion (const Mat4 &modelView, const Mat4 &prevModelView);
	/// model-view transform of the previous frame for an object pose then
	Mat4 PrevModelView (const VECTOR3 &gpos, const MATRIX3 &grot) const;
	/// view space now -> clip space of the previous frame (unjittered)
	const float *ObjectMotion () const { return objMotion; }
	/// distance from the camera within which the 2D cloud layer gives way to
	/// the volumetric clouds (0: none this frame)
	float CloudFadeRadius () const;
	bool CloudsActive () const { return cloudsActive; }
	/// sunlight reaching a point (global) through a gas giant's cloud decks
	/// and gas (the planet near the camera; 1 elsewhere): the direct beam
	/// and the diffuse light, or (direct) the beam only
	double DeckTransmittance (const VECTOR3 &gpos, bool direct = false) const;
	/// The camera's incident-light meter at the focused vessel (exposure
	/// plan, G1 option A: the subject properly exposed): the light falling on
	/// it towards the camera, as a hemispherical (dome) meter held at the
	/// subject reads it - the star (eclipses, the cloud decks, the air in
	/// front of it), planetshine and ring light, skylight, the local lights
	/// (its own flames, the others' lamps and flames) - read as the
	/// luminance of a surface of 12.5 pi / C (C = 330) reflectance,
	/// subjectLogLum [log2 scene units]; subjectWeight: how far it decides the
	/// exposure (0: the frame's meter alone - the subject a speck, off the
	/// screen, the cockpit, no vessel focused; 1: its size on the screen)
	void MeterSubject (const std::vector<LightSource> &ls);
	/// The light at the camera and the ship in focus, before the frame is drawn: what its exposure is worked out from
	/// (VulkanClient::CameraExposure, Exposure.h)
	void MeterLight ();
	float subjectLogLum = 0.0f, subjectWeight = 0.0f;
	float subjectLit = 0.0f; // the same meter's light from all sides together (scene units): 0 in the dark
	float subjectOnScreen = 0.0f; ///< its size on the screen alone (0: small or out of view, 1: large), however it is lit
	/// the camera near the ground: 1 up to 3 km, 0 from 12 km (the metering of lit surfaces at night, PostFX::litWeight)
	float nearGround = 0.0f;
	/// and in an air: 1 up to 15 km, 0 from 40 km up
	float inAir = 0.0f;
	/// close over it: 1 up to 30 m, 0 from 150 m; the camera's height over the ground [m] (MeterLight)
	float atGround = 0.0f;
	double camHeight = 1e9;
	/// the picture style's floor of light: what it shows of a white surface; the exposure the stars are shown at (0: the camera's; PostFX::Look, set each frame)
	float floorLight = 0.0f, starExposure = 0.0f;
	/// the Milky Way's band and the airglow's line from orbit so many times brighter (the balanced picture)
	float bandShown = 1.0f, airglowShown = 1.0f;
	float sunsets = 0.0f; ///< PostFX::Look::sunsets
	/// how far the balanced picture holds (PostFX::balance, set each frame)
	float balanced = 0.0f;
	/// by night: the radiance [scene units] the air is shown to have through its depth (atmosphere.glsl nightPrm)
	float NightAir () const;
	/// a sunlit body small in a night sky - the Moon, thousands of times white with the exposure open for the night - is
	/// held to a little under white, so that its markings show: the share of its light that is drawn. All of it by day, and
	/// for one that fills a few degrees (the Earth from the Moon), which the local exposure brings in
	float DiscHeld (OBJHANDLE hBody) const;
	/// how far the picture style's sunrise and sunset hold at the camera (0: not at all, away from them and from Earth)
	float SunsetShare (OBJHANDLE planet) const { return std::min (sunsets, 1.0f) * SunsetTime (planet); }
	/// ... and what they have beyond that: a richer evening (1), a blazing one (2); none from orbit
	float SunsetRich (OBJHANDLE planet) const;
	/// 1 at sunrise and sunset on Earth, 0 away from them; the Sun's height [deg] over the level, and over the horizon seen from the camera
	float SunsetTime (OBJHANDLE planet) const;
	double SunHeight (OBJHANDLE planet, double *overHorizon = nullptr) const;
	/// the exposure (log2) at which the floor of light shows in full: what the light there allows (VulkanClient::CameraExposure)
	float floorCap = 0.0f;
	/// the light from all sides at the camera, as subjectLit
	float cameraLit = 0.0f;
	/// how far the ship in focus is seen from outside, be it small (a hundredth of the screen's height: all)
	float subjectSeen = 0.0f;
	/// how strongly the gas around it glows as it reenters (SheathState::glow), 0..1
	float subjectGas = 0.0f;
	/// the light of the engine flames in the scene (their irradiance x distance^2 [units of sunlight x m^2])
	float flamePower = 0.0f;
	/// ... and what they light in the view, as cameraLit: engines in full, though just lit and not yet shown so
	float flamesSeen = 0.0f;
	/// light of a point source at a (global) reaching b through a gas
	/// giant's decks and gas (green): the unscattered share (direct) and the
	/// share diffused by the clouds on the way (diffuse); false if no decks
	bool DeckPath (const VECTOR3 &a, const VECTOR3 &b, double &direct, double &diffuse) const;
	const class VolumetricClouds *VClouds () const { return vclouds.get(); }
	/// temporal anti-aliasing active (projection jitter, motion vectors)
	bool TemporalAAEnabled () const { return taaEnabled; }
	/// The anti-aliasing in effect, for logs: off, msaaN, taa, fsr3 or fsr4
	std::string AntiAliasingName () const;
	/// view-space position of a global point
	VECTOR3 ViewPos (const VECTOR3 &gpos) const { return view.TransformPoint (gpos - camPos); }
	/// view-space direction of a global direction
	VECTOR3 ViewDir (const VECTOR3 &gdir) const { return view.TransformPoint (gdir); }
	/// global position of a view-space point, global direction of a view-space direction
	VECTOR3 GlobalPos (const VECTOR3 &vpos) const { return camPos + mul (camRot, vpos); }
	VECTOR3 GlobalDir (const VECTOR3 &vdir) const { return mul (camRot, vdir); }
	/// draw view-space billboard triangles (particles, exhaust flames)
	/// (seen: the vertices are where they are seen already: not aberrated
	/// again in the relativistic view)
	void DrawBillboards (VkTexture *tex, bool additive, const struct PVtx *v, size_t n, bool seen = false);
	/// Relativistic view: where a point at rest at view position p is seen
	/// (aberrated, at the distance of its light's emission; unchanged when off)
	VECTOR3 RelApparentView (const VECTOR3 &p) const;
	VkTexture *DefaultExhaustTex () const { return exhaustTex; }
	/// GPU particles of the particle streams
	class ParticleSystem *Particles () { return particles.get(); }
	/// engine plume volumes (null: billboards)
	class PlumeRenderer *Plumes () { return plumes && plumes->enabled ? plumes.get() : nullptr; }
	class GroundTracks *Tracks () { return tracks.get(); }
	/// disturbances of the water (jets, gear, splashes) for the tile shader
	class WaterFx *Water () { return waterFx.get(); }
	/// crash-site fires: the fuel spilled by a crash burning where it fell (CrashFire.h)
	class CrashFires *Fires () { return crashFires.get(); }
	/// the thud of an explosion at gpos (global) of strength (the cube root
	/// of the propellant burned [kg]) and radius R [m]: the camera within
	/// about 10 R jolted (any view) when the sound arrives (d / c, c the
	/// speed of sound in the air there: oapiGetSoundSpeed),
	/// amplitude by strength / d^2, scaled by the CameraShake setting
	void Jolt (OBJHANDLE body, const VECTOR3 &gpos, double strength, double R);
	/// the frame's clock and frames (sampled in UpdateCamera: FrameState.h)
	const vkframe::FrameState &Frame () const { return frameState; }
	/// the simulation time jumped (clbkTimeJump): nothing carried across it,
	/// no history kept
	void OnTimeJump ();
	/// crash fireballs as volumes (Fireball.h; null: sprites, ORBITER_VK_FIREBALL=sprites)
	class FireballRenderer *Fireballs ();
	/// reentry plasma sheaths (null: off)
	class PlasmaRenderer *Plasma () { return plasma && plasma->enabled ? plasma.get() : nullptr; }
	/// reentry afterglows (the bodies' trails: laid as they move, released when they go)
	PlasmaTrails *Trails () { return trails.get(); }
	/// particle textures of fires and sparks (made when first needed)
	class VkTexture *FireTexture ();
	class VkTexture *SparkTexture ();
	class VkTexture *FragmentTexture (); ///< small bits of debris: a shard in each quadrant (white, hard edged)
	/// a fireball's flames by their temperature (0: white-yellow core, 1: orange, 2: dark red), ragged;
	/// 3: a soft white puff without billows (vapour)
	class VkTexture *FireballTexture (int stage);
	/// reactive mask of this frame (shader-read layout after Render): where
	/// plumes and particles were drawn, which temporal filters should trust
	/// their history less
	static constexpr VkFormat REACTIVE_FORMAT = VK_FORMAT_R8_UNORM;
	VkImageView ReactiveView () const { return reactive.view; }
	VkImage ReactiveImage () const { return reactive.image; }
	/// radial glow sprite (white, falling off to zero at the edge), full uv range
	VkTexture *GlowTex () const { return glowTex; }
	TileRenderer *Tiles () { return tiles.get(); }
	/// ray tracing scene, if enabled (geometry of the prepass goes into it)
	class RTScene *RT () const;
	/// counts of all that can grow, as they are now (the performance log)
	void Levels (std::vector<std::pair<const char*, double>> &l) const;
	AtmosphereRenderer *Atm () { return atm.get(); }
	const MATRIX3 &CamRot () const { return camRot; }
	double ProjX () const { return proj[0]; }   ///< horizontal focal factor fx
	double ProjY () const { return -proj[5]; }  ///< vertical focal factor fy
	OBJHANDLE Sun () const { return hSun; }
	/// the sky seen through a black hole with an accretion disc (the exposure adapts to it)
	bool LensDisc () const { return lensOn && lensDisc; }

	/// A star's disc (Shaders/star.frag): its photosphere's radiance at the
	/// disc's centre rgb (scene, relativistic shift applied), modelView with
	/// its rotation and radius; its temperature [K] (activity: spots,
	/// flares), seed (its pattern)
	/// a star's photosphere (Shaders/star.frag); modelView: its frame (an
	/// ellipsoid: drawn out by a tide); tide: towards the companion in that
	/// frame (null: none)
	/// (compact: a neutron star's Schwarzschild radius over its own (0: another star), the mesh scaled to its
	/// apparent size)
	/// (roche: filling its Roche lobe about the hole, the tide's direction; the mesh scaled by star.frag's ROCHE_BOX)
	void DrawStar (const Mat4 &modelView, const float rgb[3], double teff, double radius, uint32_t seed, const VECTOR3 *tide = nullptr, bool roche = false, double compact = 0.0, OBJHANDLE body = nullptr);
	/// what surrounds a star seen close: its corona, a neutron star's jets (Shaders/starglow.frag). pos: global;
	/// R: its frame (y: the spin axis); rgb: its disc's radiance (scene); jets: how much of them (0: none);
	/// bent: its apparent radius over its own (a neutron star's, its light bent)
	void DrawStarGlow (const VECTOR3 &pos, const MATRIX3 &R, const float rgb[3], double teff, double radius, uint32_t seed, double jets = 0.0, double bent = 1.0, OBJHANDLE body = nullptr);
	/// a star's flares now (cool dwarfs: Proxima Centauri's ~ a few an hour,
	/// rare large ones), deterministic in time: the two brightest (direction
	/// in its frame, brightness relative to its disc's centre), the light's
	/// rise (1: none)
	struct StarFlare { VECTOR3 dir{}; double bright = 0.0; };
	static void StarFlares (uint32_t seed, double teff, double t, StarFlare out[2], double &boost);

	/// scene radiance of a star's surface as bright as the Sun's (the scale
	/// of the stars and accretion discs drawn as bodies): the Sun's real
	/// radiance at its disc's centre - its mean, the irradiance at 1 AU (a
	/// white surface's 1, times pi) over its solid angle there,
	/// pi (R_sun / AU)^2, is (AU / R_sun)^2 = 4.62e4 (1.85e9 cd/m^2), the
	/// centre's 1 / 0.805 of it (star.frag's limb law)
	static float StarBrightness ();
	static constexpr double SUN_DISC_RADIANCE = 46238.0 / 0.805; // (star.frag: the centre's, the quadratic limb law's mean 0.805 of it in green)
	/// the display exposure of this frame (the last frame's meter, PostFX):
	/// the temporal filters work on the values as seen
	float displayExposure = 1.0f;
	/// by day in the Cinematic style: how far faint flames and hot metal are drawn as bright as they look by night
	/// (0..1, by the exposure; DayLook)
	float dayShow = 0.0f;
	/// the camera's pre-exposure (exposure plan M3, vkc::PreExposed): scene
	/// light is stored as P times its value, P a quarter of the display exposure when the
	/// frame began, so that a 16-bit image holds a frame's range (the faint
	/// sky near 1e-9, the Sun's disc 6e4 in scene units); held below 3.2e4 (PRE_EXP_WHITE).
	/// Every producer of light writes P times it (PreExp in frame.glsl, or its
	/// gain times P); the histogram, tone curve and temporal filters take it
	/// out. 1 with ORBITER_VK_SCENE32 and in the probe
	float preExp = 1.0f, preExpLast = 1.0f;
	float skyShownLast = 0.0f; // log2 of the Milky Way's share shown in the last frame (StarsShown)
	/// P over the display exposure: display white is stored as 0.25, so the
	/// half floats keep 12 stops below it at full precision and 17 above it
	/// below the cap of 3.2e4 (a write's; two layers added stay finite) - the
	/// Sun's disc at exposures to EV100 about 13.5
	static constexpr float PRE_EXP_WHITE = 0.25f;
	/// the P light is written with now (the probe's: 1, it stays in scene units)
	float OutP () const { return inProbe && !inFar ? 1.0f : preExp; }

	/// Interstellar travel: the stars drawn as bodies (discs and glare) and
	/// the light: a star is a body while its light at the camera is at least
	/// the Sun's at 100 AU (NEAR_FLUX of the Sun's at 1 AU), else a point of
	/// the star field. The light is the brightest of them (the Sun, else a
	/// named star near the camera: Orbiter's core, oapiGetNamedStar), in its
	/// colour, fading as its flux falls below NEAR_FLUX.
	static constexpr double NEAR_FLUX = 1e-4;
	/// a star's glare sprite's half size at view depth z: glowSize radii, at
	/// least minAngle; near the star (its disc large) at most reaching
	/// STAR_GLARE_REACH beyond its limb (the disc's own light blooms)
	static double StarGlowSize (double radius, double z, double glowSize, double minAngle)
	{
		return std::min (std::max (radius * glowSize, z * minAngle), radius + z * STAR_GLARE_REACH);
	}
	static constexpr double STAR_GLARE_REACH = 0.12;
	/// a star's glare sprite's strength by its disc's radius in pixels: the
	/// lens's glare (PostFX) is the disc's own, so the glow stays only for a
	/// disc under a pixel, as its point
	static double StarGlowFade (double pixelRadius) { return 1.0 - std::clamp ((pixelRadius - 0.5) / 0.5, 0.0, 1.0); }
	/// the angular radius [rad] of the largest star disc (the Sun's or a near
	/// star's) in or about the view (0: none); the exposure adapts to a large one
	double StarDiscAngle (double *teff = nullptr) const;
	double StarFlux () const { return light.flux; } ///< the brightest star's light at the camera [the Sun's at 1 AU]
	struct StarLight {
		VECTOR3 pos{};          ///< global position
		double radius = 0.0;    ///< [m]
		double teff = 5772.0;   ///< [K]
		double flux = 1.0;      ///< V band, relative to the Sun's at 1 AU
		bool sun = true;        ///< the Sun (Orbiter's star body)
		bool disc = false;      ///< a black hole's accretion disc
		double flare = 1.0;     ///< the light's rise in a flare (Scene::StarFlares)
		OBJHANDLE body = nullptr; ///< its star body, if any
	};
	const StarLight &Light () const { return light; }
	/// further lights (another star of a binary, a disc), brightest first:
	/// diffuse light, ray traced shadows (Shaders/lights.glsl, type 3)
	const std::vector<StarLight> &ExtraLights () const { return extraLights; }
	static constexpr size_t MAX_EXTRA_LIGHTS = 3;
	/// (an extra light's least flux, of the light's)
	static constexpr double EXTRA_LIGHT_MIN = 1e-4;
	bool SunAsBody () const { return sunAsBody; }
	/// a black body's disc radiance (RGB) relative to the Sun's (5772 K)
	static void StarDiscRGB (double teff, float rgb[3]);
	/// the factors that turn a star's physical colour into the one it is shown
	/// in, on its disc, its corona and (by a share) in its light: deeper, so
	/// that the kinds are told apart at a glance; the luminance kept
	static void StarTint (double teff, float f[3], double share = 1.0);
	/// the colour of a star's light on what it lights (the Sun's: white)
	static void StarLightRGB (double teff, float rgb[3]);
	/// the sun's position on the screen (texture coordinates); false if
	/// behind the camera or far off the screen
	bool SunOnScreen (float uv[2]) const;
	/// the radiance [scene units] a glow
	/// sprite (GlowTex) of half size h [m] needs to carry a point source of
	/// I [cd]: its integral over the sprite I / (0.1374 h^2) cd/m^2 (the
	/// texture's profile integrates to 0.1374 h^2)
	static float PointGlow (double candela, double h) { return (float)(candela / (0.1374 * std::max (h * h, 1e-6) * 4.0e4)); }
	/// A lamp or a lit room of radiance r (scene units): the share of it that is
	/// drawn. shown: how bright it would be shown (1: white); up to free all of
	/// it, beyond by the power 0.1. With the camera open for the night (EV100
	/// -8) each lamp within a kilometre was drawn at the image's limit, 1.3e5
	/// times white, and its glare as wide as that makes it: a disc 240 pixels
	/// in radius at 2560 across. The lamp is white either way, the nearer one's
	/// glare still the wider. Not in the reflections' probe. (Shaders: HeldShare)
	static constexpr double HELD_LAMP = 100.0, HELD_ROOM = 4.0;
	float Held (double r, double free) const
	{
		double shown = r * displayExposure;
		return (!inProbe || inFar) && shown > free ? (float)std::pow (shown / free, -0.9) : 1.0f;
	}
	/// the Sun's direction (view space) and its irradiance at
	/// the lens (scene units sr: pi at 1 AU; eclipses and decks in), for the
	/// lens's stray light (veil.glsl); false: none (no light, or a disc)
	bool SunAtLens (float dir[3], double &irr);
	/// (TerrainSunVisibility: at the camera)
	HillSight camHills {0.0}; // (no glare before it is known)
	double subjectSun = 1.0;         // (how much of the star the hills leave to the ship metered, eased: MeterSubject)
	OBJHANDLE subjectHill = nullptr; // (that ship)
	/// fraction of the sun's disc visible from the camera
	double CameraSunlight () { return Sunlight (camPos); }
	/// day at the camera: 1 with the Sun up, 0 from 5 degrees under the horizon it sees (without air: 0.5), whatever the clouds
	double Daylight () const;
	/// 1 S10 in scene radiance (V = 27.78 mag/arcsec^2, 8.4e-7 cd/m^2 over a
	/// sunlit white surface's 4.0e4 cd/m^2)
	static constexpr double S10_RADIANCE = 2.1e-11;
	/// Orbiter's celestial sphere options have changed
	void SkyOptionsChanged ();
	/// The graphics settings that apply at once (GfxSettings) changed
	void ApplySettings ();
	VkDescriptorSet FrameSet () const { return inProbe ? probeFrameSet[ctx->FrameIndex()] : frameSet[ctx->FrameIndex()]; }
	/// rendering the environment probe (not the main view)
	bool InProbe () const { return inProbe; }
	/// rendering a vessel's camera picture (RenderView; InProbe is true as well)
	bool InView () const { return inView; }
	bool InFar () const { return inFar; } ///< (RenderFar)
	/// the camera sits in this vessel's cockpit, in the view being drawn
	bool CockpitOf (OBJHANDLE hVessel) const;
	/// the ship whose cockpit the camera is in (null: none)
	OBJHANDLE OwnCockpit () const;
	/// ... or it is attached to that one (a module in its bay): its cabin's inside belongs to the cockpit's cabin
	bool CabinOf (const VESSEL *vessel) const;
	/// A picture from a vessel's outside camera, to be drawn with one of the
	/// next frames (oapiRenderView); false: not possible
	bool RequestView (const RENDERVIEWSPEC &spec);
	/// the surface is released: no picture for it
	void DropView (const VkTexture *surf);
	/// Draw the picture asked for longest, if any; never in two frames
	/// running (the environment probe's turn between: they share their
	/// uniforms). Outside rendering scopes
	bool RenderView ();
	void GpuMark (const char *name) { if (!inProbe) ctx->GpuMark (name); }
	/// the CPU time of the planets' frame preparation by part [ms] this frame
	/// (VPlanet::PrepareFrame; the frame-time log's "prep ..." sections)
	double prepMs[4] = {};
	vkc::Context *Ctx () const { return ctx; }
	/// Render one face of the environment probe around the focus vessel
	/// (after the prepass, outside rendering scopes)
	/// whether h is attached to hShip, or to something that is
	static bool Carries (OBJHANDLE hShip, OBJHANDLE h);
	void RenderProbe ();
	/// what the frame has of other views, one of them: a vessel's camera, a planet for the warp field, the reflections' probe
	void RenderOther ();
	/// screen pixels per radian at the view centre
	double PixPerRad () const { return 0.5 * viewH / tanAperture; }
	uint32_t ViewHeight () const { return viewH; } ///< [pixels]

private:
	void CreatePipelines ();
	enum class MeshShader { Mesh, Ring, RingShadow, Building, Star, DisplayMask, FarBuilding };
	// the displays of the cabin the camera is in, drawn in this frame: what
	// changed on them goes into the reactive mask
	struct DisplayDraw { VkBuffer vb, ib; uint32_t first, count; int32_t vertexOffset; float modelView[16]; VkTexture *tex; };
	std::vector<DisplayDraw> displayDraws;
	VkPipelineLayout displayLayout = VK_NULL_HANDLE;
	VkPipeline displayMask = VK_NULL_HANDLE;
	void CreateDisplayMask ();
	void DrawDisplayMask (); ///< (in the scene's scope with its mask)
	void KeepDisplays ();    ///< what they show, for the next frame (outside rendering scopes)
	VkPipeline CreateMeshPipeline (bool blend, bool additive, bool depthWrite, bool prepass = false, bool instanced = false, bool impostor = false,
		MeshShader shader = MeshShader::Mesh, bool depthEqual = false);
	VkPipeline CreateParticlePipeline (bool additive, bool lamps = false, bool starGlow = false);
	void UpdateCamera ();
	void BuildSphere ();

	VulkanClient *gc;
	vkc::Context *ctx = nullptr;

	// pipelines
	VkDescriptorSetLayout frameLayout = VK_NULL_HANDLE;
	VkDescriptorPool framePool = VK_NULL_HANDLE;
	VkDescriptorSet frameSet[vkc::FRAMES_IN_FLIGHT] = {};
	vkc::Buffer frameUbo[vkc::FRAMES_IN_FLIGHT];
	VkDescriptorSet probeFrameSet[vkc::FRAMES_IN_FLIGHT] = {};
	vkc::Buffer probeFrameUbo[vkc::FRAMES_IN_FLIGHT];
	// the local lights that may reach each 16 x 16 pixel tile (frame set
	// binding 12; light_tiles.comp), built after the prepass
	static constexpr uint32_t LIGHT_TILE = 16, LIGHT_TILES_MAX = 512 * 512;
	vkc::Buffer lightTileBuf[vkc::FRAMES_IN_FLIGHT];
	VkDescriptorSetLayout lightTileSetLayout = VK_NULL_HANDLE;
	VkDescriptorPool lightTilePool = VK_NULL_HANDLE;
	VkDescriptorSet lightTileSet = VK_NULL_HANDLE;
	VkSampler lightTileSampler = VK_NULL_HANDLE;
	VkImageView lightTilePrepass = VK_NULL_HANDLE;
	VkPipelineLayout lightTileLayout = VK_NULL_HANDLE;
	VkPipeline lightTilePipe = VK_NULL_HANDLE;
	bool lightTilesOn = false; // (this frame's: FillFrameUniforms)
	bool LightTilesWanted () const;
	void BuildLightTiles ();
	std::unique_ptr<class EnvProbe> probe;
	bool inProbe = false, probeEnabled = true;
	// the vessels' cameras
	std::unique_ptr<class ViewCamera> viewCam;
	std::vector<RENDERVIEWSPEC> viewAsked;
	bool inFar = false; // (a planet's picture for the warp field: RenderFar; inProbe and inView as well, but lit and exposed as the main view)
	bool inView = false, viewCabin = false, viewDrawn = false; // (viewDrawn: in the last frame)
	RENDERVIEWSPEC viewLast = {};           // the last picture's camera,
	double viewTime = 0.0;                  // and when it was drawn [s, system time]
	// the prepass's draws of the cities' buildings, kept until the scene's
	// depth has been copied from it (RenderPrepass: the buildings fading
	// out are dithered in the colour pass, whole in the prepass)
	struct DeferredBuildings { VkBuffer vb, ib, inst; VkDeviceSize instOfs; uint32_t firstIndex, nIndex, count; VkDescriptorSet atmSet; float pr[40]; };
	std::vector<DeferredBuildings> deferredBuildings;
	bool deferBuildings = false;
	bool depthKept = false; // (the scene's depth starts as the prepass's, this frame)
	double softSunRadius = 0.0; // C3: angular radius of the light's apparent source under an overcast (0: none; the RT sun cone)
	int probeFace = 0, probeFacesDone = 0;
	OBJHANDLE probeTarget = nullptr;
	void FillFrameUniforms (void *fu);
	void FillSwell (void *fu);
	void UpdateShelter ();
	void UpdateCamAtmSet ();
	VkPipelineLayout meshLayout = VK_NULL_HANDLE;
	VkPipeline starPipe = VK_NULL_HANDLE; // (star discs: star.frag)
	VkPipeline meshOpaque = VK_NULL_HANDLE;
	VkPipeline meshBlend = VK_NULL_HANDLE;
	VkPipeline meshAdditive = VK_NULL_HANDLE;
	VkPipeline ringPipe = VK_NULL_HANDLE, ringShadowPipe = VK_NULL_HANDLE;
	VkPipeline meshPrepass = VK_NULL_HANDLE;
	VkPipeline meshOpaqueInst = VK_NULL_HANDLE;  // instanced (ground scatter)
	VkPipeline meshPrepassInst = VK_NULL_HANDLE;
	VkPipeline meshOpaqueImp = VK_NULL_HANDLE;   // instanced impostors (far plants)
	VkPipeline meshPrepassImp = VK_NULL_HANDLE;
	VkPipeline meshEqualInst = VK_NULL_HANDLE, meshEqualImp = VK_NULL_HANDLE; // (over the prepass's depth)
	VkPipeline buildOpaque = VK_NULL_HANDLE;     // buildings of the cities
	VkPipeline farOpaque = VK_NULL_HANDLE, farPrepass = VK_NULL_HANDLE; // those far off
	VkPipeline buildPrepass = VK_NULL_HANDLE;
	VkPipeline lampPipe = VK_NULL_HANDLE;         // street lamps
	VkPipeline starGlowPipe = VK_NULL_HANDLE; // (starglow.frag)
	VkPipelineLayout starGlowLayout = VK_NULL_HANDLE;
	VkPipelineLayout lampLayout = VK_NULL_HANDLE;
	std::unique_ptr<class AmbientOcclusion> ao;
	std::unique_ptr<class ScreenReflections> ssr;
	std::unique_ptr<class RTScene> rt;
	std::unique_ptr<class RTLighting> rtl;
	std::unique_ptr<class RoomLight> rooms;
	std::vector<RTScene::Part> rtParts; // static groups of the mesh being drawn into the prepass
	std::vector<RTScene::Part> rtJoined[2]; // ... of all meshes since JoinRT (1: a cabin's)
	Mat4 rtJoinMv;
	bool rtJoin = false;
	void WriteRTLightDescriptors ();
	static void PlanetAlbedo (OBJHANDLE hp, float alb[3]);
	/// Sunlight reflected by a planet (centre pp, radius R; s: the unit
	/// direction from it to the light) onto the point p, the planet a
	/// Lambertian sphere of albedo 1 seen from p - its sunlit part, near or
	/// far (the distant-sphere phase law lit a ship in low orbit in the
	/// planet's shadow from its whole night side): the irradiance equivalent
	/// (a white surface's radiance; relative to the light's at the planet)
	/// from all of it, tot, and the light's vector sum, vec (|vec| on a plate
	/// facing the mean direction, unit (vec))
	static void PlanetShine (const VECTOR3 &pp, double R, const VECTOR3 &s, const VECTOR3 &p, double &tot, VECTOR3 &vec);
	/// The sunlight reflected onto p by the bodies about the
	/// camera's - its proxy body, the one that body circles (not the star:
	/// earthshine on the Moon) and its moons (moonlight) - each where not
	/// below the proxy body's horizon: rgb, on a plate facing the mean
	/// direction; vec, that direction weighted by luminance; tot, the
	/// luminance from all directions (scene units, the light's flux in)
	void BodyShine (const VECTOR3 &p, double rgb[3], VECTOR3 &vec, double &tot, bool othersOnly = false) const;
	bool cameraCut = true; // this frame does not continue the previous one
	struct {
		bool valid = false, have2 = false, inside = false;
		OBJHANDLE target = nullptr;
		int mode = -1;
		VECTOR3 rel{}, rel2{}, fwd{}; // the camera from its target (this frame, the one before); its view direction
	} cut_;
	bool DetectCameraCut ();
	vkframe::FrameState frameState;
	void WriteSSRDescriptors ();
	void WriteCityDescriptors ();
	VkTexture *cityMap[5] = {}, *cityNone = nullptr;
	// the water's shelter (UpdateShelter)
	static constexpr int SHELTER_N = 512;
	static constexpr double SHELTER_ALT = 300e3; // [m] the camera's height above which the surf is not seen
	VkTexture *shelterTex = nullptr, *shelterBound[vkc::FRAMES_IN_FLIGHT] = {};
	LampMapRef lampRef;       // the ground light of the lamps of the base nearby
	VkTexture *lampBound[vkc::FRAMES_IN_FLIGHT] = {};
	OBJHANDLE shelterPlanet = nullptr;
	bool shelterHave = false;
	int shelterOrg[2][2] = {}, shelterRows[2] = {}; // (first row, column of each grid's map)
	VkTexture *cityBound[vkc::FRAMES_IN_FLIGHT][5];
	VkSampler citySampler = VK_NULL_HANDLE;
	OBJHANDLE cityPlanet = nullptr;
	VECTOR3 cityCentre{}, cityX{}, cityY{};
	double citySize[3] = { 1.0, 1.0, 1.0 };
	int cityRules = 1; // (1 American, 2 its rivers run between walls, 3 and grass behind the houses)
	float cityAlt = 0.0f; // (SetCityAltitude)
	float cityNear[2] = { 0.0f, 0.0f }; // (SetCityNear)
	float farHold = 0.0f; // (FarHold, this frame's)
	float FarHold (double height) const;
	std::unique_ptr<class TemporalAA> taa;
	std::unique_ptr<class FsrUpscaler> fsr;
	std::unique_ptr<class VolumetricClouds> vclouds;
	std::unique_ptr<class GroundTracks> tracks;
	std::unique_ptr<class WaterFx> waterFx;
	std::unique_ptr<class CrashFires> crashFires;
	std::unique_ptr<class FireballRenderer> fireballs;
	std::unique_ptr<PlumeRenderer> plumes;
	std::unique_ptr<vkcity::Kit> baseKit; // (BaseKit)
	std::unique_ptr<class PlasmaRenderer> plasma;
	std::unique_ptr<class WarpFieldRenderer> warpField; // the field about ships on their warp drive
	std::unique_ptr<class ShockRenderer> shocks; // shock waves and vapour about fast ships
	std::unique_ptr<PlasmaTrails> trails;        // (debris)
	std::unique_ptr<ReentryTrails> reentryTrails; // (ships)
	std::unique_ptr<class ParticleSystem> particles;
	vkc::Image reactive, reactiveMS; // (multisampled: drawn to, resolved into reactive)
	uint32_t reactiveGen = ~0u;
	void EnsureReactiveMask ();
	bool cloudsActive = false;   // volumetric clouds this frame
	float cloudRange = 0.0f;     // their reach [m]
	bool CloudGround (OBJHANDLE hp, const VECTOR3 &cam, double &ground); // (false: not known yet)
	struct CloudGroundCell { OBJHANDLE hp; int i, j; double h[4]; };
	std::future<CloudGroundCell> cloudGroundJob;
	VECTOR3 cloudGroundAt{}; // (where it was last asked for, and the answer)
	double cloudGroundLast = 0.0;
	OBJHANDLE cloudGroundPlanet = NULL; // (its cell: CloudGround)
	int cloudGroundCell[2] = {};
	double cloudGround[4] = {};
	float ambientRGB[3] = {};
	void RenderVolumetricClouds ();
	bool taaEnabled = true;  // temporal anti-aliasing (jitter, motion vectors)
	bool useFsr = false;     // ... by the FSR 3 upscaler instead of our own
	float jitterPixels[2] = { 0.0f, 0.0f };
	double lastFrameTime = -1.0;
	float objMotion[16] = {};
	float jitter[2] = { 0.0f, 0.0f };     // projection jitter (NDC)
	uint32_t jitterIndex = 0;
	// camera of the previous frame
	bool havePrev = false;
	bool originMoved = false; // the global frame's origin, in this frame
	VECTOR3 prevCamPos{};
	Mat4 prevView;
	float prevProj[16] = {};             // unjittered
	uint64_t frameNo = 0;
	// SunVisibility of points on a body: the bodies that can eclipse the
	// light somewhere near it, this frame (each tile asked about all the
	// bodies, in every pass)
	struct EclipseCands { uint64_t frame = ~0ull; VECTOR3 lightPos{}; std::vector<OBJHANDLE> bodies; };
	mutable std::map<OBJHANDLE, EclipseCands> eclipseCands;
	void WriteAODescriptors ();
	VkPipelineLayout particleLayout = VK_NULL_HANDLE;
	VkPipeline particleAdditive = VK_NULL_HANDLE;
	VkPipeline particleBlend = VK_NULL_HANDLE;
	VkTexture *exhaustTex = nullptr;
	VkTexture *glowTex = nullptr;
	std::unique_ptr<TileRenderer> tiles;
	std::unique_ptr<AtmosphereRenderer> atm;
	// shadow cascades: around the camera target, then around the camera
	// (mid and far range)
	static constexpr int SHADOW_CASCADES = 3;
	std::unique_ptr<ShadowMap> shadows[SHADOW_CASCADES];
	bool shadowValid[SHADOW_CASCADES] = {};
	VkDescriptorSet camAtmSet = VK_NULL_HANDLE; // atmosphere for vessels and bases

	// sphere geometry for planets
	vkc::Buffer sphereVtx, sphereIdx;
	uint32_t sphereNIdx = 0;

	std::unique_ptr<StarSphere> stars;
	std::unique_ptr<GalaxySky> galaxy;
	// the night sky's light on what it surrounds (SkyAmbient.h): the stars
	// drawn as points (from the observer at the start) and the bake in front
	// (read again for each new one: skyAmbientGen)
	// (stars: summed from the catalogue at skyStarsObs; seen from more than
	// a parsec away, the diffuse light times their share of it there,
	// skyStarRatio - the catalogue is not kept, and far out the stars drawn
	// are mostly generated)
	skyambient::Moments skyStars, skyDiffuse, skyStarsShown;
	galactic::Observer skyStarsObs;
	double skyStarRatio[3] = { -1.0, -1.0, -1.0 };
	unsigned skyAmbientGen = 0;
	double skyAmbientScale = 1.0; // (ORBITER_VK_SKY_AMBIENT: a scale for tests; 0: none)
public:
	/// the picture style's fill light: a share of the sunlight on a vessel, lighting its shadows (PostFX::Look; set each frame)
	float fillLight = 0.0f;
private:
	std::unique_ptr<StarField> starField; // (the catalogue's stars)
	std::unique_ptr<class BlackHoleLens> lens; // (the sky seen near a black hole)
	bool lensOn = false;   // this frame's sky through a black hole's spacetime
	bool lensDisc = false; // (with its accretion disc)
	VECTOR3 lensPos{};     // (its position, global)
	double lensM = 0.0;    // (its mass [m])
	OBJHANDLE lensDonor = nullptr; // (its disc's donor star: drawn in the lensed sky too)
	void UpdateLens ();
	// space bent about a ship's warp field (WarpField.h)
	void UpdateWarp ();
	void PutWarpFace (int i, int layer);
	void FillWarpSky (const void *display, float starGain); // (the frame's parameters, known as the sky is drawn; GalaxySky::Display)
	bool RenderFar (bool fine);  // a picture of a planet for it, in the probe's turn (fine: the one as large as the scene); false: none due
	double WarpRadius (OBJHANDLE body) const; // the sphere its ground is taken as: near it, as high as it is there
	double WarpExtent (class VPlanet *p) const; // how far from its centre a body is seen, its light with it
	struct WarpFace { OBJHANDLE body; int kind; double tan, tanY; VECTOR3 r, u, f, cam; float P; uint64_t taken; }; // (its camera: axes (global), place from the body's centre; taken: 0 never)
	WarpFace warpFace[13] = {};  // (WarpFieldRenderer::FACES; the last: what the seat's view shows of the body that fills it, kind 6)
	bool AimWarpFace (WarpFace &x) const;
	bool warpOn = false;         // a field is seen this frame
	bool warpAll = false;        // the whole sky through it (from within)
	bool warpSeat = false, warpHad = false; // (and in the last frame)
	uint32_t warpGen[2] = {};
	OBJHANDLE warpShip = nullptr; // whose field; the view of it in the last frame (WarpFieldRenderer::View)
	std::vector<uint8_t> warpLast;
	uint64_t warpTurn = 0;
	double warpDepth = 0.0;      // nothing nearer than this [m] is bent
	double warpV = 0.0, warpVLast = 0.0; // the speed drawn for
	bool warpShown = false;      // drawn in this frame
	bool warpReady = false;      // each body in it has a picture
	double warpIn = 0.0;         // from the seat: how much of the sky is seen through it (StarsShown)
	VECTOR3 warpX{}, warpY{}, warpZ{}, warpCam{}; // the field's axes (global), the camera from its middle (on them, in its units)
	void *warpFrame = nullptr;   // (WarpFieldRenderer::Frame)
	std::map<OBJHANDLE, VECTOR3> warpThen; // the camera from the bodies' centres in the last frame
public:
	/// where a direction (global, unit) is seen through the warp field about the camera's ship; false: not at all
	bool WarpSeen (VECTOR3 &dir) const;
private:
	SkySettings skySettings;
	galactic::Observer SkyObserver () const;

	// interstellar travel: named stars drawn as bodies, the light
	struct NearStar { int index; uint32_t seed; VECTOR3 pos; double radius, teff, flux, dist; OBJHANDLE body; }; // (index: the star field's, -1: none)
	std::vector<NearStar> nearStars;
	/// the stars' visual clock [s]: their surfaces and winds move by the real
	/// time, the same in fast time (nothing there may flicker), held in a pause
	double starClock = 0.0;
	double starFlare = 1.0; ///< how much of their flares is shown (0..1): none in fast time, whose rise is then a flash
	std::map<uint32_t, double> starTurn; ///< how far each has turned [turns], no faster than the eye can follow
	/// a neutron star's look by its kind (0..1)
	struct NeutronLook { float torus, jet, young, magnetar; };
	static NeutronLook NeutronKind (OBJHANDLE body);
	size_t nLights = 0; // (lights in reach of the main view, before the cap: Levels)
	StarLight light;
	std::vector<StarLight> extraLights;
	bool sunAsBody = true;
	void UpdateNearStars ();
	void RenderNearStars (bool transparent);
	/// a star feeding a black hole's disc (its donor): its frame, x towards the hole, y the orbit's axis
	bool DonorFrame (OBJHANDLE body, const VECTOR3 &pos, VECTOR3 &x, VECTOR3 &y) const;

	// camera
	VECTOR3 camPos{};
	MATRIX3 camRot{};     // camera frame -> global
	void UpdateRelativity ();
	/// The direction n of a light (global frame) as seen by the camera's own vessel: aberrated (relativistic view)
	VECTOR3 AberratedDir (const VECTOR3 &n) const;
	bool relOn = false;   // relativistic view
	VECTOR3 relBeta{};    // the camera's velocity [c], global frame
	VECTOR3 camVel{};     // the camera's velocity [m/s] the light-time is taken for (ObservedPos)
	OBJHANDLE relSelf = nullptr; // the camera's own vessel (moving with it)
	double relSelfRad = 0.0;
	// an explosion's thud on its way (Jolt): where (the body's frame), when
	// it flashed [s], its strength and radius; once it arrived at the camera
	// (by the camera's distance then: the view may have cut away at the
	// flash): when [s], its amplitude [rad]
	struct JoltEvent { OBJHANDLE body; VECTOR3 lpos; double t0, strength, R, tStart, amp, phase, c; }; // (c: speed of sound there)
	std::vector<JoltEvent> jolts;
	Mat4 view;            // global direction -> view (rotation only)
	float proj[16] = {};
	double tanAperture = 1.0;
	double nearPlane = 0.1;
	uint32_t viewW = 1, viewH = 1;

	// visuals
	std::map<OBJHANDLE, std::unique_ptr<VObject>> visuals;
	std::vector<std::pair<OBJHANDLE, std::unique_ptr<VObject>>> leaving; // (no longer shown)
	int leftFor = 0;
	void ForgetLeaving (OBJHANDLE hObj);
	/// a vessel's visual being made over a few frames while the time stands
	/// (a ship put down on the world map): its meshes took 18 ms in one
	std::unique_ptr<VVessel> making;
	OBJHANDLE makingOf = nullptr;
	std::unique_ptr<VVessel> MakeVessel (OBJHANDLE h); // (null: not yet)
	double lensSun = 1.0;    // how much of the Sun the camera in a cockpit sees past its vessel's walls (eased over a few frames)
	OBJHANDLE lensShip = nullptr;
	// ... iterated in the order of Orbiter's object list (vessels by creation,
	// then debris), not of their handles: the handles are addresses, whose
	// order changes from run to run (ASLR, a thread's heap) and with unrelated
	// code - and the order the visuals update in is the order their smoke is
	// emitted and their shared random numbers drawn (OrderVisuals)
	using VisualEntry = std::map<OBJHANDLE, std::unique_ptr<VObject>>::value_type;
	std::vector<VisualEntry*> visualOrder;
	struct VisualRange {
		const std::vector<VisualEntry*> &v;
		struct It {
			VisualEntry *const *p;
			VisualEntry &operator* () const { return **p; }
			It &operator++ () { ++p; return *this; }
			bool operator!= (const It &o) const { return p != o.p; }
		};
		It begin () const { return { v.data () }; }
		It end () const { return { v.data () + v.size () }; }
	};
	VisualRange Visuals () const { return { visualOrder }; }
	void OrderVisuals ();
	class VkTexture *fireTex = nullptr, *sparkTex = nullptr, *fragTex = nullptr, *fireballTex[6] = {};
	OBJHANDLE hSun = nullptr;
	float objLight = 1.0f;
	float objFill = 1.0f;    // (SetObjectFill)
	float groundFill = 1.0f; // (GroundFill at the camera: what is scattered over the ground, buildings)
	float objNight = 1.0f; // (SetObjectNight)
	bool objBase = false; // (SetBaseObject)
	static constexpr double PROBE_RANGE = 1000.0; // [m] about the focus vessel: the probe's reflections, gone by here
	bool groundOn = false; int groundRw[2] = { 0, 0 }, groundPad[2] = { 0, 0 }, groundMark[2] = { 0, 0 }; // (SetBaseGround)
	float objGlassGlow[3] = { 0, 0, 0 };
	float displayGain = 1.0f; // (SetCabin)
	bool objCabin = false, objOldCabin = false;
	const Mat4 *objWas = nullptr, *objNow = nullptr;
	/// a cabin's things that move, for its lighting (RTLighting::AddMoving)
	void AddMovingGroups (const VkMesh *mesh, const Mat4 &modelView, const std::vector<Mat4> *now, const std::vector<Mat4> *was, const std::vector<uint8_t> *visible);
	bool cabinDrawn = false; // (one was, since the last frame's ray traced visibility)
	DWORD hiddenGroups = 0x2; // (SetInside)
	float objHeat[4] = { 0, 0, 0, 0 };
	uint32_t objOwner = 0;  // VObject::Id of the object being drawn into the prepass
	float objVel[3] = { 0, 0, 0 }; // and its velocity (global frame)
	bool objGround = false; // ... a planet: what it draws (bases, cities, scatter) is at rest on its ground (RTScene::Material::ground)
};

#endif // !__SCENE_H
