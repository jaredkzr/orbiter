// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Particle streams (exhaust, contrails, reentry plasma), simulated on the
// GPU: each stream owns a ring of particles in a shared pool. The CPU
// decides how many particles a stream emits along its source's path in a
// time step (as add-ons define them, PARTICLESTREAMSPEC); compute passes
// create them and move them (drag towards the air, turbulence), and light
// them (sunlight through the atmosphere, planet and vessel shadows). More,
// smaller particles than specified are emitted (ORBITER_VK_PARTICLE_DENSITY).
// =======================================================================

#ifndef __PARTICLES_H
#define __PARTICLES_H

#include "GraphicsAPI.h"
#include "VkContext.h"
#include "ParticlePool.h"
#include "FrameState.h"
#include <cmath>
#include <string>
#include <random>
#include <vector>
#include <functional>

class VkTexture;
class Scene;
class TextureManager;

/// Billboard vertex: view-space position, texture coordinates, linear colour
/// (flame billboards, beacons)
struct PVtx {
	float x, y, z, u, v;
	float r, g, b, a;
};

/// An emitter's ring of particles in the pool (ParticleSystem::Reserve,
/// Emit, Release): allocated when first needed, grown or shrunk with the
/// emitter's rate (a new ring; the old one is retired, its particles live
/// on), released when idle. Emitters derive their ring records from it.
struct ParticleRing {
	class ParticleSystem *sys = nullptr;        // (that of the ring: the pool belongs to the scene)
	uint32_t first = 0, capacity = 0, head = 0; // in the pool
	uint32_t id = 0;                            // (ParticlePool; 0: none)
	double lastEmit = -1e30, life = 0.0;        // [s]
	double need = 0.0, needT = -1e30;           // particles the ring is to hold (smoothed), when [s]
	bool chain = false;      // a segment of the emissions; when full of live particles, the next (this one retired)
	double segStart = -1e30; // its first emission since it wrapped [s]
	double shortfall = 1.0;  // capacity got / wanted
	bool idleRelease = true; // (Reserve)
	int prio = 1;
	bool failLogged = false;
};

class ParticleSystem {
public:
	static constexpr uint32_t CAPACITY = 1u << 18; ///< particles in the pool
	static constexpr uint32_t BLOCK = 256;         ///< allocation unit

	/// what an emission is (8 bits in the particle record): the look may be
	/// tuned per class, and the pool's degradation follows its priority
	/// (Priority). Auto: from the emission's flags (Emission's bools)
	enum class Class : uint8_t {
		EngineSmoke = 0, Trail, Dust, Spray, Fire, FireballSmoke, Spark, Fragment, Legacy,
		PlasmaWake, Contrail, WreckSmoke, Steam, Puff,
		Auto = 255
	};
	/// 0: kept longest (trails); 1: engine smoke, steam, fire, wakes,
	/// contrails; 2: dust, spray, legacy streams; 3: sparks, fragments, puffs
	/// (thinned first, live shorter, dropped when the pool is full)
	static int Priority (Class c);

	bool Init (vkc::Context *ctx, TextureManager *texmgr, VkDescriptorSetLayout frameLayout, VkDescriptorSetLayout atmLayout,
		VkDescriptorSetLayout texLayout, VkImageView shapeNoise, VkImageView detailNoise);
	/// ray traced shadows (layouts of the ray tracing scene and its textures)
	void InitRT (VkDescriptorSetLayout frameLayout, VkDescriptorSetLayout rtScene, VkDescriptorSetLayout rtTex, VkDescriptorSetLayout atmLayout);
	void Shutdown ();

	/// A ring of particles in the pool (first particle, capacity; smaller
	/// than wanted if the pool is short, down to a quarter); false if full.
	/// (Emitters: prefer Reserve)
	bool Allocate (uint32_t want, uint32_t &first, uint32_t &capacity);
	void Free (uint32_t first, uint32_t capacity);

	/// particles emitted by a stream in a time step (global frame)
	struct Emission {
		VECTOR3 p0, p1;      // source at the start and the end of the step
		VECTOR3 vel, dir;    // source velocity, direction opposite to the emission
		double v0, spread;   // emission speed, velocity spread [m/s]
		double lifetime, dt;
		double size, growth, alpha, slowdown;
		uint32_t first, capacity, head, count;
		bool emissive, reentry;
		bool tinted;          // smoke of a colour (albedo)
		bool planar;          // the spread is along the surface with the normal -dir
		bool ballistic;       // falls under gravity (dust)
		bool volumetric;      // rendered in the smoke volume (large smoke)
		bool cold;            // tinted, but does not rise (dust)
		bool speck;           // small bits (fragments, sparks): at least about a pixel, under gravity, not streaked; lit ones glint
		bool spherical;       // the spread is the same in all directions (a sphere, not a cube)
		float albedo[3];
		Class cls = Class::Auto;
		bool trail = false;   // a trail's smoke (long-lived, carried by the wind); also slowdown < 0
		/// emissive: a flame cooling over the particle's life: white-yellow,
		/// orange, dark red, its brightness falling as (1 - t)^1.5 (opacity:
		/// faded in only). Times the albedo when tinted (Class::Fire); a
		/// PlasmaWake starts at its albedo and cools to the ramp's colours
		bool ramp = false;
		/// emissive: eroded by noise as it ages (thin parts first: flames
		/// break up into tongues as they cool)
		bool erode = false;
		/// a jet's smoke (engine smoke): born at size, growing towards
		/// growth / JET_GROWTH, denser while narrower (particles.glsl
		/// ParticleAlpha: the same smoke) - as wide as the flame's end
		bool jetSmoke = false;
		/// a speck carried by the air (an ember): it does not fall or bounce
		bool floats = false;
		/// a glowing speck as bright as a fire's sparks are (its colours up to
		/// some twenty-five times a sunlit white), not its texture's own
		bool bright = false;
		/// dust thrown up by a blow: its puffs without an edge (seen singly
		/// against the sky they were balls of cotton)
		bool soft = false;
		/// a sheet of grains thrown from a point, with no air: over the angle
		/// fanHalf [rad] to each side of fan (horizontal; its length: the cosine
		/// of how steeply), v0 the fastest of them, most slower, in rays; dir:
		/// down; spread: besides, at random
		VECTOR3 fan = { 0, 0, 0 };
		double fanHalf = 0.0;
		static constexpr double JET_GROWTH = 0.65; ///< (particles.glsl)
		/// its motion relative to the air drawn as a streak over this time
		/// [s] (up to 0.5; brightness spread over the streak). 0: the
		/// class's (Spark 0.03, PlasmaWake 0.04, others none), < 0: none
		float streak = 0.0f;
		/// a segment a..b at the end of the step (not a source's path over
		/// it): the particles at the step's end spread evenly along it.
		/// (particle_emit.comp moves a particle born at fraction f of the step
		/// on with vel for the rest of it: p0 = a - vel dt.) vel and dt first
		void Segment (const VECTOR3 &a, const VECTOR3 &b) { p0 = a - vel * dt, p1 = b; }
	};
	/// Queue an emission (e.first, capacity, head, count set): thinned if the
	/// pool is short (e.count, size, alpha, lifetime changed: advance the
	/// ring's head by e.count after)
	void Queue (Emission &e);
	/// the class of an emission (Class::Auto: from its flags)
	static Class Resolve (const Emission &e);
	/// Make sure the emitter's ring takes rate particles a second (with the
	/// density setting) living life [s] (up to 1.5 of it), plus extra
	/// (bursts): allocated, grown or shrunk as needed; released by the
	/// system when idle (idleRelease) for 1.5 lifetimes + 1 s. tex,
	/// emissive: how its particles are drawn once it is retired (null: the
	/// smoke texture). False: no ring (the pool is full).
	bool Reserve (ParticleRing &r, double rate, double life, Class cls, double extra = 0.0,
		VkTexture *tex = nullptr, bool emissive = false, bool idleRelease = true);
	/// Queue n particles into the ring (thinned if the pool is short: fewer,
	/// larger ones), its head advanced. e is the caller's, unchanged: the
	/// emission queued is a copy (the thinning scales the copy's size,
	/// growth, alpha and lifetime - on e itself, a caller emitting e again
	/// in a loop compounded it: a splash's crown, 20 emissions of one e,
	/// grew to particles hundreds of metres across)
	void Emit (ParticleRing &r, const Emission &e, uint32_t n);
	/// the emitter is gone: its ring retired (its particles live on) or freed
	void Release (ParticleRing &r);
	/// the ring is the emitter's still (not released while idle)
	bool Valid (const ParticleRing &r) const { return r.sys == this && slots.Valid (r.first, r.id); }
	/// Draw an emitter's ring (scene with reactive mask)
	void Draw (const ParticleRing &r, VkTexture *tex, bool emissive, VkDescriptorSet frameSet)
	{ if (Valid (r)) Draw (r.first, r.capacity, tex, emissive, frameSet); }

	/// a ring whose stream is gone: its particles live on, the ring is
	/// freed after sim time until (tex null: as it was drawn last)
	void Retire (uint32_t first, uint32_t capacity, double until, VkTexture *tex, bool emissive);
	/// Draw the retired rings' particles, and then all sprites (scene with
	/// reactive mask; after the streams' and objects' Draw calls)
	void DrawRetired (VkDescriptorSet frameSet);
	/// simulation time passed (clbkUpdate)
	void AddTime (double dt) { pendingDt += dt; }
	/// the scene's frame state (Queue: a source's path relative to the ground)
	void SetFrameState (const vkframe::FrameState *f) { frameState = f; }
	/// A jet meeting the ground in air this frame (global position and the
	/// ground's normal): the gas turned along the ground drives an outward
	/// wind there - speed at its peak [m/s], peaking r0 from the impact,
	/// gone by reach [m], in a layer thick [m] deep (particles.glsl
	/// AirVelocity: dust and smoke near it carried out). Up to
	/// MAX_GROUND_JETS a frame (the strongest), cleared after each Simulate
	void AddGroundJet (const VECTOR3 &pos, const VECTOR3 &n, double speed, double r0, double reach, double thick);
	static constexpr int MAX_GROUND_JETS = 8;
	/// The dust and smoke between a vessel's flames and what they light: a
	/// grid of FLAME_NX x FLAME_NX x FLAME_NZ cells, FLAME_HALF_W and
	/// FLAME_HALF_H [m] each way from its centre along ax, ay (the ground)
	/// and az (up), the particles' extinction in it (flame_splat.comp), and
	/// each cell's transmittance towards the flames' points (light, by
	/// weight: their power; flame_trans.comp) - sampled
	/// by lights.glsl FlameOcc (Scene: the frame's flameOcc). Global
	/// positions and axes; set each frame before Simulate (off: none)
	static constexpr int FLAME_POINTS = 12;
	struct FlameBox { bool on = false; VECTOR3 centre{}, ax{}, ay{}, az{}; int n = 0; VECTOR3 light[FLAME_POINTS]{}; double weight[FLAME_POINTS]{}; };
	void SetFlameBox (const FlameBox &b) { flameBox = b; }
	VkImageView FlameOccView () const { return flameOcc.view; }
	VkSampler FlameOccSampler () const { return volSampler; }
	static constexpr int FLAME_NX = 64, FLAME_NZ = 32;
	static constexpr double FLAME_HALF_W = 24.0, FLAME_HALF_H = 12.0;

	/// Move, emit and light the particles (outside rendering scopes, after
	/// the ray tracing scene was built); rt: sets of the ray tracing scene
	/// and textures (or null)
	/// sunDir: towards the sun (global frame; smoke shadows); now: the
	/// frame's snapshot (FrameState: the particles are carried with the
	/// ground from the last Simulate's to it)
	void Simulate (const vkframe::Snapshot &now, const VECTOR3 &sunDir, VkDescriptorSet frameSet, VkDescriptorSet atmSet,
		const VkDescriptorSet *rt, double simt);
	void SetPrepass (VkImageView prepass);
	/// Draw the smoke volume (scene with reactive mask, before the particles)
	void DrawVolume (VkDescriptorSet frameSet);
	/// Screen-space smoke: thickness of the volumetric particles, blurred
	/// (outside rendering scopes, after Simulate); its composite (scene with
	/// reactive mask, before the particles)
	void RenderScreenSmoke (VkDescriptorSet frameSet, const MATRIX3 &camRot, const float *proj);
	void DrawScreenSmoke (VkDescriptorSet frameSet);
	void EnsureScreenSmoke ();
	/// the graphics settings' smoke rendering and trails (live: each frame)
	void ApplySettings ();
	/// rendering of volumetric particles (GfxSettings::smokeRendering; ORBITER_VK_SMOKE = sprites, volume, screen)
	enum SmokeMode { SMOKE_SPRITES, SMOKE_VOLUME, SMOKE_SCREEN };
	SmokeMode smokeMode = SMOKE_VOLUME;
	/// Draw a stream's particles (scene with reactive mask): registers how
	/// its ring is drawn this frame; all sprites are drawn together, sorted,
	/// by DrawRetired (the last call)
	void Draw (uint32_t first, uint32_t capacity, VkTexture *tex, bool emissive, VkDescriptorSet frameSet);

	/// the smoke volume's integral (smoke in front of each froxel: light,
	/// transmittance) this frame, its sampler (general layout); false: no volume
	bool VolumeFog (VkImageView &view, VkSampler &sampler) const;
	/// the crash fireballs' occlusion (FireballRenderer::OcclusionView): the
	/// sprites behind them hidden by their opacity (set when made; the GPU idle)
	void SetFireballOcclusion (VkImageView view);
	/// the fireballs were marched this frame (their occlusion valid)
	bool fireballOcc = false;
	/// the plumes' half-size images (PlumeRenderer::LayerViews; null: none):
	/// sprites behind a flame drawn as under it (set each frame before the
	/// sets are bound; the GPU idled when they change)
	void SetPlumeLayer (VkImageView light, VkImageView dist);
	/// the plumes were drawn into them this frame (PlumeRenderer::LayerReady)
	bool plumeLayer = false;
	/// billowing smoke puffs (four in the quadrants)
	VkTexture *SmokeTexture () const { return smokeTex; }
	/// drag of exhaust gas in air [1/s] at density rho [kg/m^3]: it takes
	/// on the air's velocity within a fraction of a second at sea level
	static double ExhaustDrag (double rho) { return 15.0 * std::sqrt (std::max (rho, 0.0) / 1.225); }

	bool enabled = true;
	float density = 4.0f; ///< particles per specified particle (smaller ones)
	/// opacity factor of contrails now (Contrail.h): 1 by day, about 0.22 at night (Scene::FillFrameUniforms)
	float contrailNight = 1.0f;
	/// long trails of engine smoke, carried by the wind (GfxSettings::smokeTrails; ORBITER_VK_SMOKE_TRAILS=0: none)
	bool trails = true;

private:
	struct GpuEmission;
	struct UpdateParams;
	float lastUp[64] = {}; // (Simulate's UpdateParams, for the march)
	VkDescriptorSet lastAtm = VK_NULL_HANDLE;
	vkc::Context *ctx = nullptr;
	TextureManager *texmgr = nullptr;
	VkTexture *smokeTex = nullptr;
	float puffExtent[4][4] = {}; // (by quadrant and thickness: how much of its square a puff takes, gpuparticle.vert)
	vkc::Buffer pool;
	vkc::Buffer emitBuf[vkc::FRAMES_IN_FLIGHT];
	static constexpr int WIND_LAYERS = 64;     // the wind table: a layer each kilometre
	struct GroundJet { VECTOR3 pos, n; double speed, r0, reach, thick; };
	std::vector<GroundJet> groundJets;         // (AddGroundJet: this frame's)
	static constexpr double TRAIL_NOISE_SCALE = 2e-4; // trails' eddies [1/m]
	vkc::Buffer windBuf[vkc::FRAMES_IN_FLIGHT];
	ParticlePool slots{ CAPACITY, BLOCK }; // (the rings in the pool)
	/// how each ring (at its first block) was drawn last (or is to be drawn
	/// when retired)
	struct RingLook { VkTexture *tex = nullptr; bool emissive = false; };
	std::vector<RingLook> ringLook = std::vector<RingLook> (CAPACITY / BLOCK);
	uint32_t AllocRing (uint32_t want, uint32_t minWant, uint32_t &first, bool idleRelease);
	/// a new ring for the emitter (capacity cap, at least minCap), the old
	/// one retired: its particles live on
	bool Replace (ParticleRing &r, uint32_t cap, uint32_t minCap, double simt);
	std::vector<Emission> queued;
	std::vector<std::pair<uint32_t, uint32_t>> toClear;  // newly allocated rings
	double lastFailLog = -1e30;                          // [s] wall
	double pendingDt = 0.0;
	// nothing alive: no emissions since the last particle's lifetime ended
	// (the passes are skipped then, after two more updates)
	double aliveUntil = -1e30;
	int idleUpdates = 0;
	bool idle = false;
	float drawBody[12] = {}; // the planet nearby, for drawing: position (camera-relative), velocity, angular velocity
	float drawCamVel[4] = {}; // the camera's velocity (global frame), for drawing: sparks streaked by their motion relative to it (motion blur)
	vkframe::Snapshot lastSnap; // (the last Simulate's: the particles' positions are relative to its camera)
	const vkframe::FrameState *frameState = nullptr;
	VkSampler noiseSampler = VK_NULL_HANDLE, clampSampler = VK_NULL_HANDLE;
	static constexpr int SMOKE_NOISE_SIZE = 64;   // the smoke volume's erosion noise (texels a side)
	vkc::Image smokeNoise;
	VkSampler smokeNoiseSampler = VK_NULL_HANDLE;
	VkImageView shapeView = VK_NULL_HANDLE, detailView = VK_NULL_HANDLE, prepassView = VK_NULL_HANDLE, fbOccView = VK_NULL_HANDLE, plLightView = VK_NULL_HANDLE, plDistView = VK_NULL_HANDLE;
	bool plSet = false; // (SetPlumeLayer's views written)
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool dpool = VK_NULL_HANDLE;
	VkDescriptorSet sets[vkc::FRAMES_IN_FLIGHT] = {};
	VkPipelineLayout emitLayout = VK_NULL_HANDLE, updateLayout = VK_NULL_HANDLE, updateRTLayout = VK_NULL_HANDLE, drawLayout = VK_NULL_HANDLE;
	VkPipeline emitPipe = VK_NULL_HANDLE, updatePipe = VK_NULL_HANDLE, updateRTPipe = VK_NULL_HANDLE;
	VkPipeline lightPipe = VK_NULL_HANDLE, lightRTPipe = VK_NULL_HANDLE, splatPipe = VK_NULL_HANDLE, sumPipe = VK_NULL_HANDLE;
	vkc::Image shadowAccum, shadowDepth; // smoke shadow grid (three cascades)
	vkc::Image flameAccum, flameOcc;     // the dust around a vessel's flames: extinction, transmittance towards them (FlameBox)
	FlameBox flameBox;
	VkPipeline flameSplatPipe = VK_NULL_HANDLE, flameTransPipe = VK_NULL_HANDLE;
	vkc::Buffer shadowOcc;               // its column tiles with smoke (two frames)
	uint32_t shadowParity = 0;
	VkPipeline sortKeysPipe = VK_NULL_HANDLE, sortPipe = VK_NULL_HANDLE, sortLocalPipe = VK_NULL_HANDLE;
	VkPipelineLayout sortLayout = VK_NULL_HANDLE;
	vkc::Buffer sortVals, sortKeys, blockListBuf[vkc::FRAMES_IN_FLIGHT];
	// the sprites: one indirect draw of the sorted list (its length counted
	// on the GPU, read back for the next sort's size), how each ring is
	// drawn (registered by Draw), the rings' textures (a table)
	vkc::Buffer drawArgs[vkc::FRAMES_IN_FLIGHT], drawRead[vkc::FRAMES_IN_FLIGHT], ringInfoBuf[vkc::FRAMES_IN_FLIGHT];
	bool drawValid[vkc::FRAMES_IN_FLIGHT] = {};
	uint32_t sortN[vkc::FRAMES_IN_FLIGHT] = {}, emitHist[vkc::FRAMES_IN_FLIGHT] = {};
	bool drawPending = false;
	SmokeMode lastMode = SMOKE_VOLUME;
	static constexpr uint32_t TEX_SLOTS = 32;
	VkDescriptorSetLayout texSetLayout = VK_NULL_HANDLE;
	VkDescriptorSet texSets[vkc::FRAMES_IN_FLIGHT] = {};
	VkSampler texSampler = VK_NULL_HANDLE;
	VkTexture *slotTex[TEX_SLOTS] = {}, *setTex[vkc::FRAMES_IN_FLIGHT][TEX_SLOTS] = {};
	uint64_t slotFrame[TEX_SLOTS] = {}, frameNo = 0;
	uint32_t TexSlot (VkTexture *tex);
	void DrawSprites (VkDescriptorSet frameSet);
	VkPipelineLayout thickLayout = VK_NULL_HANDLE;
	// smoke volume (allocated while smoke is near in the volume's mode:
	// AllocVolume): accumulation (extinction, coverage, light), the coarse
	// grids for larger particles (each D, C, R, G, B, sun share, core: smokevol.glsl VA_*), the resolved volume, its core, the columns
	// with smoke, the smoke in front of each froxel (sprites fogged), the
	// column tiles with smoke (two frames), the half-resolution march
	vkc::Image volAccum[8], volMid[8], volCoarse[8], lvlL[2], lvlD[2], lvlV[2], volOut, volCore, volColumns, volInteg;
	vkc::Image volOccl, occl; // the fine grid's extinction at the half resolution (accumulator, floats): the local lights' occlusion
	vkc::Image volDummy;                 // (the sprites' fog while there is no volume: none)
	vkc::Buffer volOcc;
	// the half-resolution march: near, far (frame slot 0), depths, near, far
	// (slot 1: each slot's march blends in the other's, the last frame's -
	// MarchNear/MarchFar)
	vkc::Image march[5];
	static uint32_t MarchNear (uint32_t slot) { return slot ? 3 : 0; }
	static uint32_t MarchFar (uint32_t slot) { return slot ? 4 : 1; }
	VkExtent2D marchExtent{};
	// (the last march's camera: its history reprojected; frameNo of that march)
	MATRIX3 marchRot{};
	vkframe::Snapshot marchSnap; // (the last march's frame: its history carried with the ground)
	float marchProj[2] = {};
	uint64_t marchFrame = 0;
	uint32_t marchCount = 0;
	bool volAlloc = false, volFull = true;
	uint32_t volParity = 0, marchGen = ~0u;
	double volIdleSince = -1e30;         // [s] wall: volume unused since (released after a while)
	void AllocVolume (VkCommandBuffer cmd);
	void FreeVolume (bool now);
	void ReapVolume (bool all);
	void AllocMarch (VkCommandBuffer cmd); // (null: submitted and waited for)
	void WriteVolumeSets (uint32_t slot);
	bool volSetDirty[vkc::FRAMES_IN_FLIGHT] = {};
	void WriteFireballOcclusion (uint32_t slot);
	bool fbOccDirty[vkc::FRAMES_IN_FLIGHT] = {};
	bool nearKnown = false, nearEmit = false; // (volumetric smoke within reach: read back, emitted)
	struct VolGrave { uint64_t frame; std::vector<vkc::Image> images; vkc::Buffer occ; };
	std::vector<VolGrave> volGrave;      // (released images, destroyed when no frame in flight uses them)
	void RenderMarch (VkDescriptorSet frameSet, const MATRIX3 &camRot, const float *proj);
	VkSampler volSampler = VK_NULL_HANDLE;
	VkPipeline volSplatPipe = VK_NULL_HANDLE, volResolvePipe = VK_NULL_HANDLE, volMarchPipe = VK_NULL_HANDLE, marchPipe = VK_NULL_HANDLE;
	VkPipelineLayout volMarchLayout = VK_NULL_HANDLE;
	bool marchReady = false;             // the march ran this frame (DrawVolume composites it)
	float volNoise[4] = {};              // (screen-space smoke's noise)
	vkc::Image thick[2]; // screen-space smoke (half resolution)
	bool volActive = true;                                // the smoke volume this frame
	bool nearValid[vkc::FRAMES_IN_FLIGHT] = {};           // nearVol read back in the frame slot
	uint32_t thickGen = ~0u;
	VkDescriptorSetLayout blurSetLayout = VK_NULL_HANDLE;
	VkDescriptorSet blurSets[2] = {};
	VkPipelineLayout blurLayout = VK_NULL_HANDLE;
	VkPipeline thickPipe = VK_NULL_HANDLE, blurPipe = VK_NULL_HANDLE, screenCompPipe = VK_NULL_HANDLE;
	VkPipeline drawBlend = VK_NULL_HANDLE; // (premultiplied; emissive: alpha 0)
	// the sprites at half resolution (ORBITER_VK_SPRITES_HALF=0: at full
	// resolution, as before): into images of their own, light and
	// transmittance as the plumes' half-size pass (gpuparticle.frag HALF),
	// composited over the scene by plume_comp.frag. rebindScene: the scene
	// with the reactive mask bound again (Scene)
	bool spritesHalf = true;
	/// at half resolution near to far, in batches, the full pixels closed
	/// between them (DrawFront; ORBITER_VK_SPRITES_FRONT=0: far to near, as before)
	bool spritesFront = true;
	static constexpr uint32_t SPRITE_BATCHES = 8;
	uint32_t batches[vkc::FRAMES_IN_FLIGHT] = {}; // (this frame's; 0: far to near)
	VkPipeline batchPipe = VK_NULL_HANDLE, sprDepthPipe = VK_NULL_HANDLE, sprFullPipe = VK_NULL_HANDLE;
	VkPipelineLayout sprDepthLayout = VK_NULL_HANDLE;
	void DrawFront (VkCommandBuffer cmd, VkDescriptorSet frameSet, const VkDescriptorSet *s);
	VkPipeline drawHalf = VK_NULL_HANDLE, sprCompPipe = VK_NULL_HANDLE;
	VkPipelineLayout sprCompLayout = VK_NULL_HANDLE;
	VkDescriptorSetLayout sprCompSetLayout = VK_NULL_HANDLE;
	VkDescriptorPool sprCompPool = VK_NULL_HANDLE;
	VkDescriptorSet sprCompSet = VK_NULL_HANDLE;
	vkc::Image sprColor, sprMask, sprDepth;
	VkExtent2D sprExtent{};
	uint32_t sprGen = ~0u;
	VkImageView sprCompPrepass = VK_NULL_HANDLE;
	void EnsureSpriteHalf ();
public:
	std::function<void()> rebindScene;
	const ParticlePool &Slots () const { return slots; }
private:
	static constexpr uint32_t MAX_EMISSIONS = 16384;
	// telemetry (ORBITER_VK_PARTICLE_STATS = seconds between log lines; off: 0)
	struct Stats {
		double every = 0.0, next = 0.0;  // [s] wall
		uint32_t frames = 0, simFrames = 0, idleFrames = 0, volFrames = 0, volToggles = 0;
		uint32_t emissions = 0, maxEmissions = 0, dropped = 0, particles = 0, reentry = 0;
		uint32_t allocs = 0, allocFails = 0, failWant = 0, frees = 0;
		uint32_t grows = 0, shrinks = 0, segments = 0, overwrites = 0, idleFrees = 0, thinned = 0, shed = 0, short_ = 0;
		uint32_t lodThinned = 0, staleSrc = 0;
		bool ringLog = false;
		uint32_t live = 0, liveMax = 0, liveVol = 0, drawn = 0, drawnMax = 0, sortMax = 0;
		uint32_t liveCls[16] = {}; // (the live particles by class, the last read back)
		uint64_t update[6] = {};   // (particle_update.glsl: under the ground, specks under it, bounces, ground rays [m], in air, speed relative to it [cm/s]; summed)
		uint32_t updateFrames = 0;
		bool lastVol = false;
	} stats;
	void LogStats (double simt);
	// emitter LOD and the live budget (B8): particles a few pixels across at
	// most over their life are thinned (fewer, larger: Queue); the live
	// count (read back) against a budget thins new emissions
	static constexpr double LOD_PX = 4.0, LOD_MIN = 0.125;
	static constexpr double VACUUM_DUST_SIZE = 0.8; // [m] dust thrown in vacuum at most (Queue)
	static constexpr uint32_t LIVE_BUDGET = 160000;
	uint32_t liveNow = 0;
	double pxPerRad = 1000.0;  // (the render height over the vertical field of view)
	double LiveFactor (int prio) const;
public:
	/// pixels per unit of the tangent of the angle off the view axis (the render height over twice the tangent of the half aperture)
	double PxPerRad () const { return pxPerRad; }
};

#endif // !__PARTICLES_H
