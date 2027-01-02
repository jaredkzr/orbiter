// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Visual objects: render-side representations of Orbiter objects
// =======================================================================

#ifndef __VOBJECTS_H
#define __VOBJECTS_H

#include "VkMath.h"
#include "Scene.h"
#include "Clouds.h"
#include "Particles.h"
#include "Fracture.h"
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include "WaterSpray.h"
#include <memory>
#include <vector>

#include "VkMesh.h" // (VDebris::built: VkMesh::Part)
#include "LampMap.h"
#include "BaseLamps.h" // (VBase::lampSeen)
#include "Contrail.h"
namespace vkscatter { class Gallery; class Field; }
class TornMap;
namespace vkcity { class Field; }
class VESSEL;
class ShadowMap;
class Atmosphere;

class VObject {
public:
	VObject (OBJHANDLE hObj, Scene *scene);
	virtual ~VObject () {}

	OBJHANDLE Handle () const { return hObj; }
	virtual void Update ();
	virtual void Render (RenderPass pass) = 0;
	/// its sky: SKY_UPDATE its uniforms (before the scene that uses them),
	/// SKY_DRAW the pass (where nothing is drawn, after the opaque scene)
	enum { SKY_UPDATE = 1, SKY_DRAW = 2 };
	virtual void RenderSky (int parts = SKY_UPDATE | SKY_DRAW) {}
	/// work before the frame's rendering scopes (data uploads)
	virtual void PrepareFrame () {}
	virtual void RenderShadow (ShadowMap &sm) {}
	virtual void CollectLights (std::vector<LightSource> &lights) {}
	/// the ground light of the lamps of its base nearest to the camera, at night (nearest: the least distance yet)
	virtual void CollectLampMap (LampMapRef &ref, double &nearest) {}
	/// runways and landing pads with markings of its bases near the camera (frame runways[], pads[])
	virtual void CollectGroundMarks (std::vector<RunwayGpu> &rws, std::vector<PadGpu> &pads, std::vector<MarkGpu> &marks) {}
	/// engine plumes of this frame (before the prepass)
	virtual void CollectPlumes (class PlumeRenderer &pr) {}
	/// crash fireballs of this frame, marched as volumes (before the prepass)
	virtual void CollectFireballs (class FireballRenderer &fr) {}
	/// hot air of this frame for the heat shimmer (PlumeRenderer::AddHeat)
	virtual void CollectHeat (class PlumeRenderer &pr) {}
	/// particles of the object's own (engine smoke), in the scene with the reactive mask
	virtual void DrawParticles () {}
	/// reentry plasma sheath (heated vessels), in the scene with the reactive mask
	virtual void DrawPlasma (class PlasmaRenderer &pr) {}
	/// shock waves and vapour about a fast ship
	virtual void DrawShocks (class ShockRenderer &sr) {}
	/// nearest intersection of a ray (global frame, |d| = 1) with the
	/// object's meshes (and those of its surface bases) within maxDist
	virtual bool RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n) { return false; }
	/// the farthest its meshes reach from its centre, as last drawn (0: not known)
	virtual double Reach () const { return 0.0; }
	/// what the last successful RayHit met: 0 terrain, 1 a surface base, 2 a vessel
	int LastHitKind () const { return lastHitKind; }
	virtual Atmosphere *GetAtmosphere () { return nullptr; }
	virtual int VisEvent (DWORD msg, DWORD_PTR context) { return 0; }
	virtual MESHHANDLE GetMesh (UINT idx) { return NULL; }

	double CamDist () const { return camDist; }
	/// remember the pose of this frame for the motion vectors of the next
	void StorePrev () { prevGpos = gpos, prevGrot = grot, havePrev = true; }
	/// the global frame's origin moved by d: the last frame's pose in the new frame
	void ShiftPrev (const VECTOR3 &d) { prevGpos -= d; }
	double Size () const { return size; }
	/// small number identifying the object (ray traced light shadows)
	uint32_t Id () const { return id; }

protected:
	OBJHANDLE hObj;
	Scene *scene;
	uint32_t id;
	VECTOR3 gpos{};
	MATRIX3 grot{};
	double size = 1.0;
	double camDist = 0.0;
	VECTOR3 prevGpos{};
	MATRIX3 prevGrot{};
	bool havePrev = false;
	int lastHitKind = 2;
	/// set the prepass motion of this object (pose now and in the last frame)
	void SetMotion (const Mat4 *moved = nullptr) const; // (moved: a part's own way back to where it was, in the object's frame)
};

// -----------------------------------------------------------------------

class VVessel : public VObject {
public:
	/// later: without its meshes (MakeMeshes)
	VVessel (OBJHANDLE hObj, Scene *scene, bool later = false);
	~VVessel ();
	/// aerodynamic heating now (Sutton-Graves): false while too weak to glow
	bool Sheath (struct SheathState &s) const;
	/// carried by another vessel (attached to it: a module in its bay): in that
	/// one's flow, with no gas, sparks, trail or light of its own
	static bool Carried (const VESSEL *v);
	/// Its meshes, some: about 2 ms of them a call, the next with the next
	/// one; true once all are there, as the vessel has them then
	bool MakeMeshes (bool some);

	void Update () override;
	void Render (RenderPass pass) override;
	/// how much of the star's disc the hills leave to it (at its place now)
	double SunOverHills (const VECTOR3 &gp) { return scene->TerrainSunVisibility (gp, hills); }
	void RenderShadow (ShadowMap &sm) override;
	void CollectLights (std::vector<LightSource> &lights) override;
	void CollectPlumes (PlumeRenderer &pr) override;
	void DrawParticles () override;
	void DrawPlasma (PlasmaRenderer &pr) override;
	void DrawShocks (class ShockRenderer &sr) override;
	bool RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n) override;
	double Reach () const override;
	/// whether the vessel, as drawn for the camera in its virtual cockpit, hides what lies far off along a ray (global frame)
	bool HidesFromCockpit (const VECTOR3 &o, const VECTOR3 &d) const;
	/// what is known of its skin for a break-up (null: damage off)
	std::shared_ptr<TornMap> Torn () const { return torn; }
	/// Parts broken off: what that changes on it is made on threads beside the
	/// frames, like the pieces; until it and they are ready it is shown as
	/// before, then all change together. Breaks meanwhile are made in one, the
	/// next. FollowBreak: once a frame, after the core's step; returns the
	/// number (BreaksShown, once it is) of the change its pieces new now go with
	uint32_t FollowBreak ();
	/// ... whether that is shown
	bool Shows (uint32_t change) const { return change <= breaksShown || (!breakJob && damageVersion == oapiGetVesselDamageVersion (hObj)); }
	uint32_t BreaksShown () const { return breaksShown; }
	bool BreakReady () const { return breakJob && breakJob->done; } ///< BreaksShown () + 1 can be shown (ShowBreak)
	void ShowBreak ();
	int VisEvent (DWORD msg, DWORD_PTR context) override;
	MESHHANDLE GetMesh (UINT idx) override;

private:
	struct MeshRec {
		std::unique_ptr<VkMesh> mesh;
		VECTOR3 ofs{};
		Mat4 xf = Mat4::Identity ();    // [parts] the mesh's placement in the vessel (offset, rotation, scale: VESSEL::GetMeshTransform)
		Mat4 xfInv = Mat4::Identity (); // (its inverse)
		Mat4 frameXf, prevXf;           // (the placement in this frame and the last: motion vectors)
		bool haveXf = false;
		bool mirrored = false;          // (xf mirrors: the mesh's triangles drawn turned over)
		WORD visMode = MESHVIS_EXTERNAL;
		std::vector<Mat4> grpTransform; // animation transforms per group
		std::vector<Mat4> prevGrpTransform; // ... in the last frame (motion vectors)
		std::vector<uint8_t> grpVisible;
		/// a mesh made at a break, each part moving with a group
		struct Shell { std::unique_ptr<VkMesh> mesh; std::vector<uint32_t> group; };
		Shell walls;                    // along the cuts where parts broke off (Fracture.h)
		Shell torn;                     // the pieces of the triangles cut, the inside of the skin near the gaps
		std::vector<Mat4> wallPose;      // (the group transforms they were made for)
		std::vector<uint8_t> wallWatch;  // (groups at the gaps: made again when they move)
	};
	void ReadMeshTransform (UINT idx); // [parts]
	/// Its skin without the parts broken off
	struct CutSkin {
		struct Grp {
			std::vector<BYTE> hidden;     // oapiGetVesselHiddenTriangles, and those cut (empty: none)
			// triangles cut along the torn surface between the parts
			// (Fracture.h): those drawn by their pieces instead (1), and the
			// pieces on the vessel and broken off (the group's frame)
			std::vector<uint8_t> state;
			std::vector<NTVERTEX> keep, lose;
		};
		std::vector<std::vector<Grp>> mesh; // (by mesh, group)
	};
	std::shared_ptr<const CutSkin> cut; // (as shown)
	/// The walls, made from the triangles at the tear, on a thread: there a few
	/// frames later (for a new pose the old ones stay until then)
	struct WallJob {
		struct Src {                      // a group of a mesh, as it was
			size_t m; uint32_t g;
			const MESHGROUP *mg;
			Mat4 xf, pose, back;          // (its mesh in the vessel, its group's pose; the vessel's frame -> the group's, unposed)
			size_t first;                 // (its triangles in torn; SIZE_MAX: not known, all)
		};
		std::vector<Src> srcs;
		std::shared_ptr<const CutSkin> cut;
		std::shared_ptr<TornMap> torn;                   // (for the triangles at the tear, the rays; null: among all triangles)
		double size; uint32_t seed;
		vkc::Context *ctx;
		struct Made { std::unique_ptr<VkMesh::Upload> up; std::vector<uint32_t> group; };
		std::vector<Made> made;                          // (by mesh)
		std::atomic<bool> done{ false }, drop{ false };
		std::mutex running;
		std::weak_ptr<WallJob> self;
		void Start ();                                   // (not run if dropped before)
		void Run ();
	};
	std::shared_ptr<WallJob> MakeWalls (std::shared_ptr<const CutSkin> of);
	void WatchWalls (size_t m);
	/// What a break changes: the triangles cut, the torn skin; then the walls
	struct BreakJob {
		DWORD version = 0;            // (oapiGetVesselDamageVersion)
		struct Mesh {
			MESHHANDLE hm = nullptr;  // (null: not seen from outside)
			Mat4 xf;
			bool mirrored = false;
			std::vector<Mat4> pose;
			std::vector<uint8_t> solid; // (by group: whether it has an inside to show)
			std::vector<uint32_t> ntri;
		};
		std::vector<Mesh> mesh;
		std::vector<uint8_t> gone;    // the parts not shown
		std::shared_ptr<CutSkin> cut;
		std::shared_ptr<TornMap> torn;
		std::unique_ptr<fracture::Field> own; // (without torn)
		std::shared_ptr<WallJob> walls;
		bool any = false;             // (something of it is hidden)
		struct Made { std::unique_ptr<VkMesh::Upload> up; std::vector<uint32_t> group; std::vector<uint8_t> own; }; // (own: a part with its group's look)
		std::vector<Made> made;       // the torn skin, by mesh
		double size; vkc::Context *ctx;
		std::atomic<bool> done{ false }, drop{ false };
		std::mutex running;
		void Run ();
		void Cut ();
		void Skin ();
	};
	std::shared_ptr<BreakJob> breakJob;
	uint32_t breaksShown = 0;
	bool cutMeshes = false;       // (shown before with these meshes)
	bool BesideFrames () const { return torn && fracture::CutTriangles (); }
	void MakeBreak (DWORD version);
	std::shared_ptr<WallJob> wallJob;
	std::vector<std::shared_ptr<WallJob>> wallJobs;      // (it, and those dropped that may still run: they read the meshes)
	void StopWalls ();
	void FinishWalls (WallJob &job);
	std::shared_ptr<TornMap> torn; // its skin's parts, found ahead (TornMap.h)
	std::vector<uint8_t> tornSeen; // (by mesh: whether torn has it)
	void PrepareTorn ();
	bool wallsDirty = false;       // (to be made again)
	double wallsBuilt = -1e30;
	std::vector<Mat4> wallTf, wallPrevTf; // (the walls' group transforms, while drawing)
	std::vector<uint8_t> wallVis;
	void WallTransforms (const MeshRec &rec, const std::vector<uint32_t> &group);
	void LoadMeshes ();
	void InsertMesh (UINT idx);
	std::vector<std::pair<MESHHANDLE, std::string>> madeOf; // (MakeMeshes: what each mesh was made of)
	void UpdateAnimations ();
	void UpdateDamage ();
	DWORD damageVersion = 0; // (the parts broken off shown so far: oapiGetVesselDamageVersion)
	void UpdateTracks ();
	void RenderExhaust ();
	void SetHeating ();
	/// the class keeps its add-on reentry streams (no sheath): -1 not known yet
	int reentryLegacy = -1;

	VESSEL *vessel;
	std::vector<MeshRec> meshes;
	/// distance along a spot light's direction to where it leaves the hull
	/// (emitters often sit inside it; shadow rays start there)
	std::map<const LightEmitter*, double> lightExit;
	double LightExit (const LightEmitter *le);
	// default (unanimated) positions of animated vertex lists, keyed by the list pointer
	std::map<VECTOR3*, std::vector<VECTOR3>> vtxListDefaults;
	Scene::HillSight hills; // (whether the sun is on it: what the camera exposes for)
	// emission of transparent groups from interior lights: in the main view, and in a vessel camera's picture, which is
	// drawn between that view's lights and the view itself (the cockpit's displays had a grey veil in every other frame)
	float glassGlow[2][3] = {};
	struct JetState { double level = 0.0, on = 0.0; }; // attitude jets: the level drawn (falling after the cut), time since lit [s]
	std::vector<JetState> jets;
	float flameShown = 1.0f; // (... how much of their light the newest of them show)
	bool flameSeen = false; // (engines running as the ship is first drawn: in full at once)
	std::vector<double> flameLit; // an engine's flame: how long it has been lit [s] (exposure::PlumeLit)
	std::vector<uint8_t> plumeExhaust; // exhausts drawn as plume volumes this frame
	/// engine smoke: a ring of particles per exhaust
	struct SmokeRing : ParticleRing { // (sys, first, capacity, head, lastEmit, life: ParticleRing)
		double accum = 0.0;
		double onTime = 0.0; // since the engine lit [s]
		bool havePrev = false;
		VECTOR3 prev{};
	};
	std::vector<SmokeRing> smoke;
	std::vector<SmokeRing> dust;   // dust (or spray) thrown up where a jet meets the ground
	uint8_t waterContact[3] = {}; // gear leg i stood in water last frame (UpdateTracks: a splash on touching down)
	/// the water (Water W9): splash, spray and wake from the core's water state
	WaterSpray water;
	void UpdateWaterSpray ();
	std::vector<SmokeRing> mist;   // fine spray hanging over water where a jet meets it (with dust[]: the spray sheet)
	std::vector<SmokeRing> trail;  // the long trail in the air (PlumeClass::trail): large puffs left along the path, carried by the wind
	std::vector<contrail::Emitter> contrails; // where the exhaust's water condenses (PlumeClass::contrail)
	int contrailBand = -1;                    // (the exhaust laying the persistent band this frame)
	/// the reentry plasma's wake: glowing gas streaming off the sheath's
	/// edge behind the vessel (near), and its afterglow along the path (far)
	struct WakeRing : ParticleRing { double accum = 0.0; bool havePrev = false; VECTOR3 prev{}; };
	WakeRing wake, flecks;
	void EmitWake (double dt);
	/// sparks shed by the hull reentering, torn back past it (EmitWake)
	void EmitFlecks (const struct SheathState &sh, const VECTOR3 &vel, const VECTOR3 &air, const double ax[3], double dt);
	/// the strongest of the vessel's legacy reentry streams (their amin/amax
	/// over the friction power; scales the wake), -1: none
	double LegacyReentry () const;
	void EmitTrail (DWORD idx, const struct PlumeClass &c, double fade, const VECTOR3 &src, const VECTOR3 &srcPrev, double startSize, double dt);
	void EmitDust (DWORD idx, int type, const struct PlumeDraw &pd, double dt);
	/// plumes as light sources this frame (global position, emission, side area)
	// (PlumeInfo: three points along the flame; the flame's end, lighting
	// its smoke only (endSmoke: its share, 0: none))
	struct PlumeLight { VECTOR3 pos[3]; double radius[3]; float col[3]; double area; float smoke; VECTOR3 endPos; double endRadius, endArea; float endSmoke; bool jet = false; float lit = 1.0f; }; // (jet: an attitude thruster's)
	std::vector<PlumeLight> plumeLights;
	/// distant flames drawn as points of light this frame (CollectPlumes, RenderExhaust)
	std::vector<PVtx> plumePoints;
	void EmitSmoke (DWORD idx, int type, const struct PlumeOverride &o, const struct PlumeDraw &pd, const struct PlumeInfo &info, double dt);
	void AddPlumePoint (const struct PlumeInfo &info, int type);
};

// -----------------------------------------------------------------------

/// A piece broken off a vessel (oapiGetDebrisGroup): its triangles, with
/// the textures and materials of the vessel's mesh; those at the fracture
/// charred
class VDebris : public VObject {
public:
	/// deferred: its geometry made later, Build (any thread: pieces of one
	/// break-up made in parallel, Scene::Update) then Finish (its mesh)
	VDebris (OBJHANDLE hObj, Scene *scene, DWORD serial, bool deferred = false);
	~VDebris ();
	void Build ();
	void Finish ();
	/// Build on a thread beside the frames: only if all it needs was found by
	/// WarmSource (Free); Ready: done; Finish waits for it
	bool Free () const { return warm && free; }
	void Start ();
	bool Started () const { return job.valid (); }
	bool Ready () const { return job.valid () && job.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }
	bool Pending () const { return !finished; }
	/// The change of its vessel it is shown with (VVessel::FollowBreak)
	uint32_t with = 0;
	OBJHANDLE Source () const { return source; } ///< the vessel it broke off as it was found then (null: none)
	/// (before Builds in parallel, on the main thread: its vessel's structure
	/// brought up to date, its meshes found - loaded if need be - here)
	void WarmSource ();
	DWORD Serial () const { return serial; }
	void Update () override;
	void Render (RenderPass pass) override;
	void RenderShadow (ShadowMap &sm) override;
	void CollectLights (std::vector<LightSource> &lights) override;
	void DrawParticles () override;
	void CollectFireballs (class FireballRenderer &fr) override;
	void CollectHeat (class PlumeRenderer &pr) override;
	void DrawPlasma (class PlasmaRenderer &pr) override;

private:
	DWORD serial;
	bool hidden = false;
	std::unique_ptr<VkMesh> mesh;
	std::unique_ptr<VkMesh::Upload> built; // (Build's, for Finish)
	/// the walls along its cut edges, made on a thread (a few frames later)
	struct WallJob {
		std::vector<fracture::Tri> tris;
		std::shared_ptr<TornMap> torn; // (for the rays; null: among tris)
		VECTOR3 ofs{};
		std::vector<uint8_t> group;    // (torn's triangles for the rays: of the mesh groups it was cut from, also those not in it - inward may lead out at the tear)
		double depth = 0.0; DWORD seed = 0;
		vkc::Context *ctx = nullptr;
		std::unique_ptr<VkMesh::Upload> made;
		std::atomic<bool> done{ false };
		void Run ();
	};
	std::shared_ptr<WallJob> wallJob;
	std::unique_ptr<VkMesh> walls;
	struct SrcMesh { MESHHANDLE hm; VECTOR3 ofs; Mat4 xf; bool mirrored; };
	std::vector<SrcMesh> srcMeshes;  // (WarmSource's: the source vessel's meshes, for CutPiece)
	/// (WarmSource's: a group of it as the core has it, its texture and material)
	struct PieceGroup { DEBRISGROUP dg; bool byTri, window; VkMesh::Part base; };
	std::vector<PieceGroup> groups;
	DEBRISINFO made{};               // (as it was when found)
	DEBRISHOLDHANDLE hold = nullptr; // (what groups point to)
	OBJHANDLE source = nullptr;
	DWORD sourceParts = 0;
	double sourceSize = 0.0;
	std::future<void> job;
	bool warm = false, free = false, finished = false;
	DEBRISINFO info{};
	/// effects: the fireball when it broke off (propellant burning), the
	/// fire and smoke while it burns, sparks where it slides on the ground,
	/// dust where it hits it
	struct Ring : ParticleRing { // (sys, first, capacity, head, lastEmit, life: ParticleRing)
		double accum = 0.0;
		bool havePrev = false;
		VECTOR3 prev{};
		VkTexture *tex = nullptr;
		bool emissive = false;
	};
	Ring fire, smoke, sparks, dust;  // (sparks: also those of a blow)
	Ring embers;                     // glowing bits as its flames die down (phase 5)
	// reentering: its plasma sheath (heating level 0..1, the direction of its
	// motion through the air, global), the wake streaming off it and its
	// afterglow (EmitPlasmaWake), molten bits ablated off it (ablate)
	Ring pwake, ablate;
	uint32_t trailId = 0; // its afterglow (PlasmaTrails)
	float sheathLevel = 0.0f;
	double sheathFlux = 0.0;
	float sheathGlow = 0.0f;
	VECTOR3 sheathDir{};
	double sheathSpeed = 0.0; // [m/s] its airspeed
	void EmitReentry (double dt, double rho, double D, const VECTOR3 &vel, const VECTOR3 &airVel);
	// (the free cloud in the air it formed in: the air's velocity there, and
	// its drag's time scale - at reentry speed it is stripped off behind)
	VECTOR3 fbCloudAir{};
	double fbCloudTau = 1e30;
	VECTOR3 flameDir{};              // the side its flames stream off (global; aft when flying, down (-up) at rest): the hull glows there
	Ring frags;              // struck by another body: small bits of it
	WaterSpray water;        // in the water: splash, spray, wake (from its water state)
	// the fireball (Fireball): its flames, each cooling over its life (the
	// particles' temperature ramp), its soot cap rising from it; in vacuum
	// an expanding shell, its vapour (fbSmoke); its hot core (fbCore); the
	// flash as it ignites (fbFlashR); the skirt its front pushes out over
	// the water or the ground (spray, dust: fbSkirt); the sea boiling under
	// it (fbSteam)
	Ring fbFire, fbSmoke, fbCore, fbFlashR, fbSkirt, fbSteam;
	/// the propellant of a break-up: its pieces' shares (one fireball of all
	/// of it; the visible time of their flames, t_w, by all of it)
	struct BreakUp { double fuel = 0.0; };
	std::shared_ptr<BreakUp> fbBreak;
	double fbT0 = -1e30, fbTf = 0.0;     // [s] when it formed; its flames' time t_f (0: none, vacuum)
	double fbR = 0.0, fbRNow = 0.0;      // [m] its radius grown, now
	double fbFuel = 0.0;       // [kg] its propellant (the pieces' of one break-up joined)
	bool fbWater = false;      // formed on the water (less of the fuel burns in it)
	bool fbFlash = false;      // its flash still to come (the step after it formed)
	int fbStage = 0;           // (ORBITER_VK_FIREBALL_LOG: its stages logged)
	VECTOR3 fbPos{}, fbVel{};  // its centre (global), velocity
	VECTOR3 fbDir{};           // the direction it was thrown along (relative to the air)
	double fbV0 = 0.0;         // [m/s] how fast (relative to the air), as it ignited
	VECTOR3 fbFlashPos{};      // where it ignited (the flash's light; moving with the air)
	double fbFuelW = 0.0;      // (the pieces' velocities weighted by their propellant: fbVel)
	double fbG = 9.81;         // [m/s^2] the surface gravity of the body it formed over
	double fbRise = 0.0;       // [m/s] its buoyant rise now (a part of fbVel: FireballRenderer::Rise)
	double fbRisen = 0.0;      // [m] how far it rose by it so far (its growth by the air it draws in)
	// its shape now (the volume: FireballRenderer): drawn out along its path
	// (>= 1), lifting off (0..1), the vortex ring's turn [rad], the ground
	// below its centre [m] (along up: < 0 below), the local vertical
	double fbEl = 1.0, fbLift = 0.0, fbRoll = 0.0, fbGround = -1e9;
	double fbRaise = -1.0;     // its centre raised above where it formed (/ r: on the ground, a ball resting on it; -1: not known yet)
	double fbAlong = 0.0;      // [m] its half length along its path so far (never shrinking: it grows across to it)
	VECTOR3 fbLean{};          // its lean: the top carried on ahead of its foot by its momentum (per unit height; global)
	VECTOR3 fbUp{ 0, 1, 0 };
	bool fbVolume = false;     // marched as a volume this step (its flame sprites left out)
	double fbVolFade = -1.0;   // its volume's weight (0..1), cross-faded with its sprites over 0.35 s as the choice switches (-1: not set yet)
	double fbRGoal = 0.0;      // [m] its radius grown, with the propellant of a ball that joined it later (fbR eased to it)
	double fbPosT = -1e30;     // [s] the simulation time fbPos refers to (a step ago at its formation; now once Fireball has moved it)
	VECTOR3 FireballPosNow (double simt) const { return fbPos + fbVel * (simt - fbPosT); }
	VECTOR3 fbFoot{};          // its foot: the surface below where it ignited (moving with the air; fbFootKnown: on the ground or the sea)
	bool fbFootKnown = false;
	OBJHANDLE fbPlanet = nullptr; // the body it formed over (the ground's colour: the dust skirt)
	// in vacuum: its shell marched as a volume (fbVac; else VacuumFlash's
	// sprites), expanding at fbVacVs [m/s]
	bool fbVac = false;
	double fbVacVs = 0.0;
	// (VACUUM_PLAN V5: in thin air both, the burst held together by the air
	// to the share fbConf - Air::Confine - the rest expanding freely: the
	// ball's and the cloud's weights; the ball in thin air fbThin times as
	// large; the cloud's radius (2.9 M^1/3), where and how it set off, the
	// ground below it then (ball space z; -1e9 none))
	double fbConf = 1.0, fbCloudW = 0.0, fbThin = 1.0, fbCloudR = 0.0, fbCloudGround = -1e9;
	double fbAirRho = 1.0;     // the air's density where it formed, as sea level's (its heat shimmer)
	VECTOR3 fbCloudPos{}, fbCloudVel{};
	double SootEndU () const; // (u) until when the marched fireball's smoke is seen
	void Fireball (double dt, double airDrag, const VECTOR3 &up, const VECTOR3 &airVel, bool onWater); // (airDrag: 1 at sea level - VObjects.cpp Air::Drag)
	void VacuumFlash (double dt, double R, const VECTOR3 &vel);
	// a burning wreck at rest on the ground: a rising column of smoke, and
	// its long-lived drift with the wind (WreckSmoke)
	Ring column, drift;
	double burnEndT = -1e30;   // when its flames went out (it smoulders on)
	void WreckSmoke (double dt, double strength, const VECTOR3 &up, const VECTOR3 &groundVel, bool onWater);
	double hitSeen = -1e30;  // [s] the latest blow sprayed
	double sprayT = -1e30, sprayV = 0.0; // the latest spray: when, how hard [m/s]
	double hitFlashT = -1e30, hitFlashI = 0.0; // the flash of a fast blow
	bool burst = false;      // the fireball (once)
	double flashT = -1e30;   // [s] its flash
	double flashR = 0.0;     // [m] fireball radius
	double flashK = 3.0;     // [1/s] its light fading (quicker in vacuum)
	bool scorched = false;   // (a scorch mark made)
	bool burning = false;    // flames (burning, in air): visible for the break-up's t_w, not the core's whole burn
	bool sunk = false;       // under the water (no flames or smoke from it)
	bool quenched = false;   // its quench burst (a burning or hot piece going under)
	Ring quench;
	double elev = 0.0, elevT = -1e30; // the ground below it: how high, when that was looked up
	double flameF = 0.0;     // its flames now (0..1)
	double dustT = -1e30, dustImpact = 0.0; // the last puff of dust: when, its impact [m/s]
	void Effects ();
	void Spray (const VECTOR3 &pos, const VECTOR3 &vel, double v, double airDrag, double airSpeed);
	/// (burst: the ring holds a couple of such bursts, not a stream over ringLife)
	bool Emit (Ring &r, ParticleSystem::Emission e, uint32_t n, double ringLife, bool burst = false);
	/// its groups cut along the torn surface between the vessel's parts
	/// (Fracture.h), where they are only partly in it: its pieces of their
	/// triangles, and the others' (its frame)
	/// (whole, gone: the triangles all in it, all out of it, by their numbers in the group)
	struct PieceCut { bool on = false; std::vector<NTVERTEX> keep, lose; std::vector<DWORD> whole, gone; };
	void CutPiece (const VESSEL *src, const DEBRISINFO &info, std::vector<PieceCut> &cuts);
	std::shared_ptr<TornMap> torn;   // (WarmSource's: the source vessel's, null if it has none)
	VECTOR3 tornOfs{};               // (its frame -> the vessel's, for torn: CutPiece)
	uint64_t mine = 0;               // (its parts: CutPiece)
	void SourceMeshes (const VESSEL *src);
	double FireballRadius () const;
};

// -----------------------------------------------------------------------

class PlanetSurface;
class Atmosphere;

/// Surface base: generic structures supplied by the core as merged meshes
class VBase {
public:
	VBase (OBJHANDLE hBase, Scene *scene);
	~VBase ();
	/// Its parts made, for some 3 ms at a time (all: now); true: it is
	/// complete. Nothing else is to be called before
	bool Make (bool all);
	OBJHANDLE Handle () const { return hBase; }
	/// [basebuilder] the base object's revision it was made from (an edited base is a new one)
	DWORD Revision () const { return revision; }
	const std::string &Name () const { return name; }
	void Render (RenderPass pass);
	void RenderShadow (ShadowMap &sm);
	bool RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n);
	/// floodlights of the base, at night
	void CollectLights (std::vector<LightSource> &lights);
	/// what its lamps light of the ground (LampMap.h), if it is nearer than the nearest yet
	void CollectLampMap (LampMapRef &ref, double &nearest);
	/// its lamps, once the thread has placed them (wait: now)
	void TakeLamps (bool wait);
	/// its runways and landing pads with markings (from the core:
	/// oapiGetBaseRunways, oapiGetBasePadSpec), their place in the frame's
	/// lists kept for Render
	void CollectGroundMarks (std::vector<RunwayGpu> &rws, std::vector<PadGpu> &pads, std::vector<MarkGpu> &marks);

private:
	/// lights of the base (base frame): runway edge lights and beacon arrays
	/// from the base's configuration, floodlights from Config/VK/Bases
	struct Light { VECTOR3 pos; float col[3]; float size; int kind = 0; /* vklamps::Kind */ float pull = 0.0f; /* [m] its glow before its glass */ float low = 0.0f; /* [m] over the ground (0: not a low one) */ float lux = 0.0f; /* what it gives the ground below it (0: by its glow) */ };
	struct Flood { VECTOR3 pos, dir; float col[3]; double range, umbra, penumbra; int kind = 0; };
	std::vector<Light> lights;
	std::vector<Flood> floods;
	void ReadLights (const std::string &src, const std::string *own); // (its thread: writes lights, floods and areas only)
	/// what holds each of them (BaseLamps.h)
	std::unique_ptr<VkMesh> lampMesh;
	std::vector<vklamps::Extent> lampSeen; // (of each group)
	bool LampsShown (std::vector<uint8_t> &groups) const;
	void MakeLamps ();
	struct Surveyed { std::string name; DWORD revision = 0, ground = 0; std::vector<vklamps::Lamp> asked, lamps; };
	static std::map<OBJHANDLE, Surveyed> surveyed;
	std::vector<Light> askedLights; // (until the lamps are taken)
	std::vector<Flood> askedFloods;
	/// lamps along its roads that have none (its file's: LAMPROW), and the ground its masts light evenly
	void RoadLamps ();
	std::vector<vklamps::GroundArea> areas;
	/// their light on the ground, summed (made when first near at night)
	void MakeLampMap ();
	void TakeLampMap (bool wait);
	bool lampMapMade = false; // (begun)
	class VkTexture *lampTex = nullptr;
	LampMapRef lampRef;
	bool Night () const;
	/// how dark it is at the base (0 day .. 1 night: the sun below the horizon)
	float NightFactor () const;
	OBJHANDLE hBase;
	DWORD revision = 0;
	std::string name; // [basebuilder] (read when made: a gone base is not asked)
	Scene *scene;
	std::vector<std::unique_ptr<VkMesh>> ground;     // rendered before shadows (runways, pads)
	std::vector<std::unique_ptr<VkMesh>> structures; // rendered after shadows (buildings)
	std::vector<RunwayGpu> runways; // (with markings)
	int rwFirst = 0, rwCount = 0;   // (in this frame's list)
	std::vector<PadGpu> pads;       // (with markings)
	// the generic buildings (BLOCK, HANGAR*, TANK), drawn by the client (the core's groups hidden):
	// instances of the base kit's shapes in the base frame (batches by shape), and the same as
	// a mesh (shadows, ray tracing, ray hits)
	struct BldBatch { int shape; uint32_t first, count; };
	std::vector<BldBatch> bldBatches;
	vkc::Buffer bldBuf;
	std::vector<std::unique_ptr<VkMesh>> bldMesh;
	// its trains (TRAIN1, TRAIN2: oapiGetBaseTrains; the core's groups hidden): the kit's
	// meshes (BaseKit/train_*) placed along their tracks, the cars moved by the sim
	// time (closed form: the core's Train::MoveCabin profile)
	enum { TR_GIRDER, TR_BEAM, TR_HCAR, TR_MBEAM, TR_MCAR, TR_N };
	struct Train { TRAINSPEC s; VECTOR3 dir; double len, ph, th; double step; std::vector<double> gy; /* (TRAIN1: the ground under its track every step [m]) */ };
	std::vector<Train> trains;
	std::unique_ptr<VkMesh> trMesh[TR_N];
	std::vector<std::pair<int, Mat4>> trStatic; // (mesh, model: base frame)
	struct TrainCar { int mesh; Mat4 model; double lampZ, lampY; };
	void ReadTrains ();
	/// the ground's height in the base frame at (x, z) (its elevation there and the curvature)
	double GroundY (double x, double z) const;
	/// the same with elevation tiles of its own (thread)
	struct Plain {
		Plain (OBJHANDLE hBase, bool thread);
		double Y (double x, double z) const;
		OBJHANDLE hp;
		double R, lng0, lat0;
		std::shared_ptr<std::vector<ElevationTile>> tiles;
	};
	void TrainCars (double t, std::vector<TrainCar> &cars) const;
	void ReadBuildings ();
	float BaseHour () const;
	int padFirst = 0, padCount = 0;
	bool padTint = false;           // (the pavers' tint found: the ground's colour, read from its tiles)
	void ReadPads ();
	std::vector<MarkGpu> marks;     // [basebuilder] M8: its roads and pieces' ground patches
	int markFirst = 0, markCount = 0;
	void ReadMarks ();
	void ReadRunways ();
	// (Make: how far it is)
	std::vector<std::pair<MESHHANDLE, bool>> toMake; // (its meshes; true: a structure)
	bool listed = false;
	size_t nMade = 0;
	int stage = 0;
	std::unique_ptr<Plain> heights; // (while it is made)
	// (last: their threads read the meshes, waited for before those go)
	std::future<void> readJob;
	struct LampJob { std::vector<vklamps::Lamp> lamps; std::vector<vklamps::Extent> seen; std::unique_ptr<VkMesh::Upload> mesh; Surveyed surveyed; };
	std::future<LampJob> lampJob;
	struct LampMapJob { vklamps::GroundMap map; VECTOR3 at[4]{}; double flux[4]{}; size_t lamps = 0, walls = 0; double ms = 0.0; };
	std::future<LampMapJob> lampMapJob;
};

namespace vksurf { class TileProbe; }

class VPlanet : public VObject {
public:
	VPlanet (OBJHANDLE hObj, Scene *scene, bool isStar);
	~VPlanet ();
	void Update () override;
	void Render (RenderPass pass) override;
	void RenderSky (int parts = SKY_UPDATE | SKY_DRAW) override;
	/// its sky is drawn: how far from the camera its air reaches [m] (else 0)
	double SkyReach () const;
	/// its sky over the bodies beyond its air drawn since RenderSky (Scene::Render)
	void RenderSkyVeil (float maxDepth = 1.0f);
	/// wholly beyond this distance from the camera [m] (not a star: its disc is the sky pass's own)
	/// (drawn from tiles: a sphere's mesh takes the air about the camera in its shader)
	bool Beyond (double dist) const { return !isStar && surface && camDist - size > dist; }
	/// its tiled cloud layer now, before the sky's veil, not in the transparent pass of this frame
	/// its cloud layer seen through the air of the camera's planet this frame (the sky's veil: Scene)
	void SetVeilAir (Atmosphere *a) { veilAir = a; }
	Atmosphere *Air () const { return atmosphere.get(); }
	bool IsStar () const { return isStar; }
	/// how far it reaches with its rings [m]
	double Extent () const { return ringNIdx ? size * std::max (1.0f, ringPrm[1]) : size; }
	void RenderShadow (ShadowMap &sm) override;
	void PrepareFrame () override;
	/// a frame of the loading's hold: loaded tiles accepted, the frame
	/// prepared; whether tiles, cities or scatter are still coming
	bool WarmUp (bool report = false);
	bool RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n) override;
	void CollectLights (std::vector<LightSource> &lights) override;
	void CollectLampMap (LampMapRef &ref, double &nearest) override;
	void CollectGroundMarks (std::vector<RunwayGpu> &rws, std::vector<PadGpu> &pads, std::vector<MarkGpu> &marks) override;
	Atmosphere *GetAtmosphere () override { return atmosphere.get(); }
	/// sunlight scattered by its rings onto a point (global frame): the
	/// irradiance (units of the sun's at normal incidence, rgb) and where it
	/// comes from on average (unit vector); false: no rings, or none lit in view
	bool RingLight (const VECTOR3 &at, const VECTOR3 &sunPos, float rgb[3], VECTOR3 &dir) const;
	/// tiled cloud layer (or nullptr) and its altitude [m]
	PlanetSurface *CloudLayer () const { return clouds.get(); }
	/// cloud decks of a gas giant (Config/VK/GasGiant), or null
	bool SurfaceInPrepass () const { return surfaceDepth; } // [basebuilder] M7: its terrain drawn into this frame's prepass
	const VolumetricClouds::Decks *Decks () const { return hasDecks ? &decks : nullptr; }
	/// its rings, when the camera is within its decks (drawn before their
	/// composite: beyond them)
	void RenderRingBehindDecks ();
	void RenderLayerBehindClouds ();
	double CloudAlt () const;
	/// reader of the ground's water mask (made on first use), or null: the body has none
	vksurf::TileProbe *MaskProbe ();
	/// reader of the ground's surface colour tiles (made on first use), or null: the body has none
	vksurf::TileProbe *SurfProbe ();

private:
	std::unique_ptr<vksurf::TileProbe> maskProbe;
	bool maskProbeInit = false;
	std::unique_ptr<vksurf::TileProbe> surfProbe;
	bool surfProbeInit = false;
	float colour[4];
	bool isStar;
	std::unique_ptr<Atmosphere> atmosphere;
	std::unique_ptr<PlanetSurface> surface; // tiled surface, if available
	std::unique_ptr<PlanetSurface> clouds;  // tiled cloud layer, if available
	Atmosphere *veilAir = nullptr;          // (the air its cloud layer is seen through this frame: SetVeilAir)
	std::vector<std::unique_ptr<VBase>> bases; // bases near the camera
	std::unique_ptr<VBase> coming;             // (one more, made over some frames)
	DWORD baseGen = 0;                         // [basebuilder] (the planet's base generation they were checked at)
	std::vector<std::string> rebuiltBases;     // [basebuilder] (dropped after an edit: logged when made again)
	DWORD terrainGen = 0;                      // [basebuilder] (the planet's terrain edits taken: surface remeshed there)
	std::unique_ptr<vkscatter::Gallery> gallery; // preview of the ground scatter assets (ORBITER_VK_SCATTER_GALLERY)
	std::unique_ptr<vkscatter::Field> field;     // the ground scatter around the camera
	bool fieldInit = false;
	bool groundSet = false; // (the atmosphere's ground and clouds: Update)
	std::unique_ptr<vkcity::Field> cities;       // the procedural cities around the camera
	bool citiesInit = false;
	void UpdateGallery ();
	class VkTexture *globalTex = nullptr;   // whole-sphere map (bodies without tiles)
	class VkTexture *groundTex[2] = {};     // ... its western and eastern hemispheres (atmosphere, cloud decks)
	VolumetricClouds::Decks decks;
	bool hasDecks = false;
	bool surfaceDepth = false; // (SurfaceInPrepass)
	bool DecksHide () const;                // the decks are drawn and the camera is below their clouds' top
	bool RingsBehindDecks () const;         // the camera in this planet's decks: its rings beyond them
	class VkTexture *ringTex = nullptr;
	class VkTexture *cloudTex = nullptr;    // legacy cloud layer
	double cloudAlt = 0.0;
	bool layerDrawn = false; // (the 2D cloud layer, this frame: RenderLayerBehindClouds)
	vkc::Buffer ringVtx, ringIdx;
	uint32_t ringNIdx = 0;
	float ringPrm[4] = {}, ringLegacy[4] = {}; // (Scene::DrawRing)
	std::vector<float> ringProfile;         // (RingLight: the rings' colour from the inner to the outer radius, linear rgb)
	void LoadLegacyTextures ();
	void BuildRing (double irad, double orad);
	void RenderRing ();
	void UpdateBases ();
	bool ShipNear ();
	int shipLook = 0;
	bool shipNear = false;
	void RenderGlow ();
	double terrainTop = -1.0;               // [m] above size no terrain reaches (RayHit's quick reject; -1: not yet known)
};

#endif // !__VOBJECTS_H
