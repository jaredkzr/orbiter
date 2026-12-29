// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Planet surfaces from tiled quadtree layers (Orbiter 2016 format):
// level-of-detail selection, background tile loading, elevation meshes
// =======================================================================

#ifndef __PLANETSURFACE_H
#define __PLANETSURFACE_H

#include "VkContext.h"
#include "VkMath.h"
#include "TileArchive.h"
#include "PolarAlbedo.h"
#include <atomic>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class Scene;
class VkTexture;
class TextureManager;

/// The tile layers of one planet, shared with the loader thread
struct PlanetLayers {
	std::unique_ptr<TileLayer> surf, mask, elev, elevMod;
	std::atomic<bool> alive{ true };
	std::future<PolarAlbedo> polarJob; // (airless bodies with a texture of photographs: their poles)
};

/// Elevation grid of one tile: 259x259 heights [m], rows from south to
/// north, columns from west to east, with a one-node padding border
struct ElevGrid {
	static constexpr int N = 259;
	std::vector<float> h;
	float emin = 0.0f, emax = 0.0f;
};

/// Background thread reading and decompressing tiles
class TileLoader {
public:
	enum Kind { SURF, MASK, ELEV };
	struct Request {
		std::shared_ptr<PlanetLayers> planet;
		Kind kind;
		int lvl, ilat, ilng;
	};
	struct Result {
		Request req;
		bool ok = false;
		std::vector<uint8_t> data;  // texture file (SURF, MASK)
		ElevGrid elev;              // ELEV
	};

	TileLoader ();
	~TileLoader ();
	void Push (Request &&req);
	/// Take a finished request of the given planet
	bool Pop (Result &res, const PlanetLayers *owner);
	/// Discard all requests of a planet
	void Drop (const PlanetLayers *owner);
	size_t Outstanding () const { return outstanding; }

private:
	void Run ();
	void Process (const Request &req, Result &res);
	std::thread thread;
	std::mutex mtx;
	std::condition_variable cv;
	std::deque<Request> queue;
	std::deque<Result> done;
	std::atomic<size_t> outstanding{ 0 };
	bool quit = false;
};

/// Worker threads making tile meshes in the background (PlanetSurface):
/// tasks of an owner run in the order given; Drop removes an owner's
/// queued tasks and waits for its running ones
class MeshWorkers {
public:
	MeshWorkers ();
	~MeshWorkers ();
	void Push (const void *owner, std::function<void ()> task);
	void Drop (const void *owner);
	unsigned Threads () const { return (unsigned)threads.size (); }
private:
	void Loop ();
	std::vector<std::thread> threads;
	std::mutex mtx;
	std::condition_variable cv, idle;
	std::deque<std::pair<const void*, std::function<void ()>>> queue;
	std::vector<const void*> running; // (the owners of the tasks being run)
	bool quit = false;
};

/// Shared GPU resources for rendering tiles (owned by the scene)
class TileRenderer {
public:
	static constexpr int GRID = 64; // quads per tile edge (tile_mesh.comp's G)

	bool Init (vkc::Context *ctx, TextureManager *texmgr, VkDescriptorSetLayout frameLayout, VkDescriptorSetLayout atmLayout);
	void Shutdown ();
	TileLoader &Loader () { return *loader; }
	MeshWorkers &Meshers () { return *meshers; }
	MeshWorkers *MeshersIf () { return meshers.get (); }
	VkPipeline Pipeline () const { return pipeline; }
	VkPipeline SitePipeline () const { return sitePipeline; }
	VkPipeline CloudPipeline () const { return cloudPipeline; }
	VkPipeline DepthPipeline () const { return depthPipeline; }
	VkPipelineLayout Layout () const { return layout; }
	/// the ground materials (groundmat.glsl): 0 colours, 1 normals (stand-ins without them)
	VkDescriptorSet GroundSet (int i) const;
	bool GroundMaterials () const { return groundMats; }
	/// tile meshes with the terrain detail made on the GPU (tile_mesh.comp;
	/// null without double precision or buffer device addresses)
	VkPipeline MeshPipeline () const { return meshPipe; }
	VkPipelineLayout MeshLayout () const { return meshLayout; }
	VkBuffer IndexBuffer () const { return ibuf.buffer; }
	/// surface tiles (not cloud layers) with compact vertices (PlanetSurface::Pack;
	/// ORBITER_VK_TILE_COMPACT=0: NTVERTEX and the detail stream, 56 bytes)
	bool Compact () const { return compact; }
	/// The tile grid taking every 2^c-th column (c < NCOLS): its indices
	/// from first, gridCount without the skirts (which come last), count
	/// with them; and every 2nd row and column of it (at most every GRID-th),
	/// without skirts, for the ray tracing scene (rtFirst even: whole 32-bit
	/// words)
	static constexpr int NCOLS = 7;
	struct Grid { uint32_t first, gridCount, count, rtFirst, rtCount; };
	const Grid &Columns (int c) const { return grids[c]; }
	/// Thinned for the view (PlanetSurface::Select): of the grid taking
	/// every 2^c-th column, every 2^r-th row and 2^q-th of its columns
	/// (r < NDEC, c + q < NDEC + 2); the tile's edges keep all their nodes
	/// (fans), so that it meets its neighbours whatever these take. No ray
	/// tracing grids (the Columns' are used)
	static constexpr int NDEC = 4;
	const Grid &Thinned (int c, int r, int q) const { return r || q ? thinned[c][r][q] : grids[c]; }
	/// a coarse grid with skirts (every 4th node: for small views)
	uint32_t CoarseFirstIndex () const { return coarseFirst; }
	uint32_t CoarseIndexCount () const { return coarseCount; }

private:
	vkc::Context *ctx = nullptr;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	VkPipeline pipeline = VK_NULL_HANDLE;
	VkPipeline sitePipeline = VK_NULL_HANDLE; // tile pipeline with the site-scale materials compiled in (F3)
	VkPipeline cloudPipeline = VK_NULL_HANDLE;
	VkPipeline depthPipeline = VK_NULL_HANDLE; // ambient occlusion prepass
	VkPipeline meshPipe = VK_NULL_HANDLE;
	VkPipelineLayout meshLayout = VK_NULL_HANDLE;
	vkc::Buffer ibuf;
	Grid grids[NCOLS]{};
	Grid thinned[NCOLS][NDEC][NDEC]{};
	uint32_t coarseFirst = 0, coarseCount = 0;
	std::unique_ptr<TileLoader> loader;
	std::unique_ptr<MeshWorkers> meshers;
	bool compact = false;
	VkTexture *groundTex[2] = {}; // (the texture manager's)
	bool groundMats = false;
};

class PlanetSurface {
public:
	/// all surfaces' tile meshes and textures [bytes]
	static size_t TileBytes ();
	/// Returns nullptr if the planet has no tiled surface data. With clouds,
	/// the surface is the planet's cloud layer.
	static std::unique_ptr<PlanetSurface> Create (OBJHANDLE hPlanet, Scene *scene, bool clouds = false);
	~PlanetSurface ();

	/// Accept loaded tiles (call before rendering)
	void Update ();
	/// Meshes of the view still being made (the loading's hold: VulkanClient::WarmUp)
	bool Busy () const;
	/// (what keeps it busy, for the log)
	std::string BusyText () const;
	/// Tile selection, data requests and mesh updates, once per frame
	/// (outside rendering scopes); called by the render functions if needed
	void Prepare ();
	void Render (class Atmosphere *atm);
	/// a cloud layer's opacity (a gas giant's: fading out as its cloud decks
	/// fade in over it)
	float layerAlpha = 1.0f;
	double drawScale = 1.0; ///< a cloud layer: its radius as drawn (Scene: continuing the volumetric clouds near the camera)
	/// opaque surface into the ambient occlusion prepass
	void RenderDepth ();
	/// terrain tiles near the shadow region into a shadow map
	void RenderShadow (class ShadowMap &sm);
	/// cloud tiles into the volumetric clouds' coverage map (pipeline bound
	/// by the caller); toMap: planet frame -> map clip space
	void RenderCoverage (const Mat4 &toMap, VkPipelineLayout layout, const VECTOR3 &mapCentre, double mapRadius);
	/// level 4 root texture of the western (0) or eastern (1) hemisphere
	/// The colour that takes the place of the photographs' shadows about an
	/// airless body's poles, linear, w: 1 the north, 2 the south, 3 both (0:
	/// none, or not known yet)
	const float *PolarColour ();
	VkTexture *RootTexture (int i) const { TakeRoots (); return root[i] ? root[i]->surf : nullptr; }
	/// The roots are in (a procedural planet's, made in the background:
	/// taken now if they are done, or if the planet is near enough to be
	/// seen - then waited for). False while they are still being made for a
	/// planet out of sight: its frame preparation and drawing are skipped
	/// (the loading's hold had waited a second for all the exoplanets')
	bool RootsIn ();
	/// [basebuilder] The ground changed within radius [m] of (lng, lat) [rad]
	/// (a base edited): the tiles meeting it remeshed (their meshes kept
	/// until the new ones are made)
	void InvalidateArea (double lng, double lat, double radius);
	/// the tile layers (shared with the loader thread; SurfaceQuery reads masks through them)
	const std::shared_ptr<PlanetLayers> &Layers () const { return layers; }

private:
	struct Node {
		int lvl, ilat, ilng;
		Node *parent = nullptr;
		std::unique_ptr<Node> child[4];
		double latmin, latmax, lngmin, lngmax;
		VECTOR3 centre;       // tile centre on the mean sphere, planet frame
		double angRadius;     // angular radius of the tile [rad]
		double size = 0.0;    // SplitSize
		double cosLat = 1.0;  // cos of the latitude farthest from the equator
		Node *elevNode = nullptr; // the tile its mesh's elevation data is requested from (an ancestor or itself)
		int cols = 0;         // grid columns taken: every 2^cols-th (TileRenderer::Columns)
		float vscale = 1.0f;  // compact vertices: their scale [m] (Pack)
		VECTOR3 vorg{};       // ... and their origin, relative to the centre
		// thinned for the view this frame (TileRenderer::Thinned): every 2^decR-th
		// row, 2^decQ-th of the columns; by the mesh's largest deviation [m]
		// from it taking every 2nd, 4th, 8th row (0-2) or column (3-5)
		int decR = 0, decQ = 0;
		float decErr[6] = { 1e30f, 1e30f, 1e30f, 1e30f, 1e30f, 1e30f };
		VkTexture *surf = nullptr, *mask = nullptr;
		uint32_t texBytes = 0; // (their size: Retain's budget)
		/// DrawNode's per-tile values, the same in all of a frame's passes
		/// (prepass, probe, colour): worked out once a frame
		struct DrawCache {
			uint64_t frame = ~0ull;
			VkTexture *surf = nullptr, *mask = nullptr; // (mask: white if none)
			bool hasMask = false;
			float surfUV[4], maskUV[4], morph[4], refF[4], refRel[4];
			int32_t refI[4];
		};
		std::unique_ptr<DrawCache> dc;
		std::shared_ptr<const ElevGrid> elev; // (shared with mesh jobs in the background)
		uint8_t surfState = 0, maskState = 0, elevState = 0; // 0: unknown, 1: requested, 2: loaded, 3: missing
		vkc::Buffer vbuf;
		uint32_t nVtx = 0;
		uint64_t rtId = 0;    // ray tracing geometry id of vbuf
		uint32_t rtVersion = 0;
		int meshElevLvl = -1; // level of the elevation tile the mesh was built from (0: sphere)
		bool meshDetailed = false; // the mesh has the terrain detail's geometry
		bool sea = false;          // the mesh is flat at the sea's level all over (AddRTClusters)
		int vessel = -1;      // nearest vessel on the ground (groundVessels)
		double pixPerRad = 1.0; // the screen scale its split went by (smaller out of view: Select)
		double viewPixPerRad = 1.0; // the view's scale if it is in view, else the scale out of view (its children's: Select)
		float detailSpacing = 0.0f; // terrain detail: node spacing of the elevation data [m]
		float detailLmesh = 0.0f;   // shortest detail wavelength in the mesh [m]
		uint64_t lastUsed = 0;
		double usedTime = 0.0; // [s] steady clock when last selected (lastUsed: the frame)
		uint64_t meshJob = 0;  // the mesh job in the background (MeshJob::gen), 0: none
		bool drawn = false;   // in this frame's draw list (lastUsed: this frame)
		bool hidden = false;  // beyond the horizon (lastUsed: this frame)
		uint32_t rtTris = 0;  // ray tracing triangles of the tiles drawn of this one and its descendants
		uint64_t rtCluster = 0; // ray tracing key of the cluster of drawn tiles under this one
		uint64_t rtSig = 0, rtChanged = 0; // (the tiles under it: their signature, the frame it last changed)
	};
	uint64_t preparedFrame = ~0ull;
	/// tiles thinned for the view (ORBITER_VK_TILE_THIN=0: not)
	bool thinning = !getenv ("ORBITER_VK_TILE_THIN") || atoi (getenv ("ORBITER_VK_TILE_THIN")) != 0;

	PlanetSurface (OBJHANDLE hPlanet, Scene *scene, std::shared_ptr<PlanetLayers> layers, bool clouds);
	/// the roots' tiles as read (any thread), then taken in (textures: the
	/// main thread). A procedural planet's are made on a thread of their
	/// own from the constructor (a third of a second each: the exoplanets'
	/// added seconds to every load), taken in at the first use
	struct RootData {
		std::vector<uint8_t> surf[2], mask[2];
		bool surfOk[2] = {}, maskOk[2] = {}, elevOk[2] = {};
		ElevGrid elev[2];
	};
	static RootData ReadRoots (const std::shared_ptr<PlanetLayers> &layers);
	void ApplyRoots (RootData &d) const;
	PolarAlbedo polar;
	float polarColour[4] = { 0, 0, 0, 0 };
	mutable std::future<RootData> rootJob;
	void TakeRoots () const { if (rootJob.valid ()) { RootData d = rootJob.get (); ApplyRoots (d); } }
	Node *NewNode (int lvl, int ilat, int ilng, Node *parent);
	void FreeNode (Node *n);
	/// the subtrees under n not used since tmin [s] released
	void PruneChildren (Node *n, double tmin);
	/// the tiles out of the selection kept or released (time, memory budget)
	void Retain ();
	/// a tile's size for the level of detail [m]: split where it would cover more than splitPixels
	double SplitSize (const Node *n) const;
	/// returns rtTris (the tiles drawn of n and its descendants: their ray tracing triangles)
	/// covered: the tiles drawn of n and its descendants have their meshes
	uint32_t Select (Node *n, bool &covered);
	void Request (Node *n, TileLoader::Kind kind);
	Node *Find (int lvl, int ilat, int ilng) const;
	const Node *ElevSource (const Node *n) const;
	double SampleElev (const Node *src, double lat, double lng) const;
	/// elevation with procedural detail down to wavelength lmin [m]
	/// (oapiSurfaceDetail); amp, fade: receive the noise amplitude factor
	/// and the crater fade factor
	double SurfaceElev (const Node *src, double lat, double lng, double lmin, double *amp = nullptr, double *fade = nullptr, double *playa = nullptr) const;
	/// An elevation tile as the mesh jobs see it (a node's data and extent,
	/// the grid shared: the node may go while the job runs)
	struct ElevSrc {
		std::shared_ptr<const ElevGrid> elev;
		double latmin, latmax, lngmin, lngmax;
		int lvl;
	};
	static ElevSrc SrcOf (const Node *n) { return { n->elev, n->latmin, n->latmax, n->lngmin, n->lngmax, n->lvl }; }
	template <class S> double SampleElevT (const S *src, double lat, double lng) const;
	/// what to add to the elevation of a mesh's border node beyond the edge
	/// of its elevation tile (i, j: -1 .. GRID + 1; 0 for all others)
	template <class S, class T> double BorderElevT (const S *src, const T *n, int i, int j) const;
	template <class S> double SurfaceElevT (const S *src, double lat, double lng, double lmin, double *amp, double *fade, double *playa, double lmesh = -1.0) const;
	/// A tile as the mesh jobs see it
	struct TileGeo {
		int lvl, ilat, ilng;
		double latmin, latmax, lngmin, lngmax;
		VECTOR3 centre;
		double angRadius;
		int cols;
		bool parent;  // (a child: morph targets)
	};
	static TileGeo GeoOf (const Node *n) { return { n->lvl, n->ilat, n->ilng, n->latmin, n->latmax, n->lngmin, n->lngmax, n->centre, n->angRadius, n->cols, n->parent != nullptr }; }
	/// a mesh's data, made on worker threads (ComputeMesh: no GPU calls) and
	/// uploaded after (ApplyMesh)
	struct MeshData {
		std::vector<NTVERTEX> vtx;
		std::vector<float> amp;
		float detailSpacing = 0.0f, detailLmesh = 0.0f;
		int elevLvl = 0;
		bool detailed = false;
		bool sea = false;    // flat at the sea's level all over (Node::sea)
		float decErr[6];     // (as Node::decErr)
		std::vector<uint32_t> packed; // compact vertices (Pack), their scale and origin
		float scale = 1.0f;
		VECTOR3 org{};
	};
	/// detailed: with the terrain detail's geometry (else only its shading);
	/// src, psrc: the tile's and its parent's elevation data (null: none)
	void ComputeMesh (const TileGeo *n, const ElevSrc *src, const ElevSrc *psrc, bool detailed, MeshData &md) const;
	void ApplyMesh (Node *n, MeshData &md);
	/// MeshData::decErr from the grid's vertices (every 2^cols-th column drawn)
	static void DecimationErrors (const NTVERTEX *vtx, int cols, float err[6]);
	/// the thinning of a tile drawn (Select)
	void ChooseThinning (Node *n, double dist, double ppr) const;
	/// a mesh made on the GPU (tile_mesh.comp): its record (as the shader's
	/// Job) and the inputs per grid point, made on the CPU
	struct GpuJob {
		int32_t refI[4];     // reference point d0 R (d0: the centre's direction) [m]: integer part,
		float refF[4];       // fraction; w: radius
		float ll[4];         // centre latitude, longitude, row and column steps [rad]
		float off[4];        // top row and left column offsets from the centre, latitude limits relative to it [rad]
		float d0[4];
		uint64_t outAddr, ptsAddr;
		float sp[4], misc[4];
		uint64_t errAddr;    // the mesh's decimation errors (Node::decErr), host memory
		uint64_t cmp;        // compact vertices: scale [m] (float bits), 1 << 32; 0: NTVERTEX
	};
	// GPU meshes' decimation errors, read in the frame slot's next use:
	// per slot a buffer, and the tiles (by place and mesh version)
	struct ErrPending { int lvl, ilat, ilng; uint32_t ver; };
	vkc::Buffer errBuf[vkc::FRAMES_IN_FLIGHT];
	std::vector<ErrPending> errPending[vkc::FRAMES_IN_FLIGHT];
	/// a point d R split into integer metres and the fraction (single
	/// precision lattices in the shaders: detailcore.glsl's DetPoint)
	void SplitPoint (const VECTOR3 &D, int32_t I[3], float F[3]) const;
	void PrepareGpuMesh (const TileGeo *n, const ElevSrc *src, const ElevSrc *psrc, GpuJob &job, std::vector<float> &pts, MeshData &md) const;
	/// Meshes made in the background (MeshWorkers): a job per tile, its
	/// inputs copied (the tile may go meanwhile); the results applied by
	/// Prepare under a budget per frame (the nearest first), each to its
	/// tile if it is still there and still waiting for it (Node::meshJob)
	enum JobKind { JOB_PLAIN, JOB_GPU };
	struct MeshJob {
		uint64_t gen;
		JobKind kind;
		bool detailed;
		TileGeo geo;
		bool hasSrc, hasPsrc;
		ElevSrc src, psrc;
	};
	struct MeshResult {
		MeshJob job;
		MeshData md;
		GpuJob gj;
		std::vector<float> pts;
	};
	bool SubmitMesh (Node *n, JobKind kind, bool detailed);
	std::mutex meshMtx;
	std::deque<MeshResult> meshDone; // (finished, waiting to be applied)
	std::condition_variable meshCv;
	std::atomic<int> meshOutstanding{ 0 }; // (submitted, not yet applied)
	uint64_t meshGen = 0;
	int needMeshes = 0;        // tiles of this frame's selection waiting for a mesh (Prepare)
	int pendingLoads = 0;      // its tile requests in the loader
	int renderedFrames = 0;    // (ORBITER_VK_HOLE_LOG)
	bool detailWarm = false;   // (the core's terrain detail initialised, on the main thread)
	/// the vertex buffer of a tile (made if needed), and its size [bytes]
	void EnsureVertexBuffer (Node *n);
	bool Compact () const { return tr->Compact () && !clouds; }
	static constexpr size_t COMPACT_VTX = 24; // [bytes] (Pack)
	VkDeviceSize MeshBytes () const
	{
		const size_t V = TileRenderer::GRID + 1, nv = V * V + 4 * V;
		return nv * (Compact () ? COMPACT_VTX : sizeof(NTVERTEX) + 6 * sizeof(float));
	}
	/// Compact vertices (24 bytes, tile_mesh.comp the same): position and morph
	/// target snorm16 relative to org in scale (the morph's w: the crater fade),
	/// octahedral normal snorm16, noise amplitude and playa weight halves; the
	/// texture coordinates from the vertex's place (tilevertex.glsl)
	static void Pack (const std::vector<NTVERTEX> &vtx, const std::vector<float> &amp, std::vector<uint32_t> &out, float &scale, VECTOR3 &org);
	/// whether a tile may be in the camera's view
	bool InView (const Node *n) const;
	/// texture of a tile: its own, or the matching part (uv: offset, scale) of its nearest ancestor's
	static VkTexture *TexFor (const Node *n, VkTexture *Node::*member, float uv[4]);
	void DrawNode (Node *n, bool prepass = false);
	void DrawCacheFill (Node *n, Node::DrawCache &dc);
	/// all drawn tiles into the ray tracing scene, in clusters (with those
	/// out of view: they cast shadows into it)
	void AddRTClusters (Node *n, class RTScene *rt, bool churn = false);
	void GatherDrawn (Node *n, std::vector<Node*> &out) const;
	/// the tiles the environment probe draws (seen from pc, planet frame):
	/// the first as coarse as its resolution needs that has a mesh, else
	/// down to those drawn; those without one noted (probeNeed)
	void ProbeCut (Node *n, const VECTOR3 &pc, std::vector<Node*> &out);
	struct NodeKey { int lvl, ilat, ilng; };
	std::vector<NodeKey> probeNeed; // tiles the probe would draw, without a mesh (made a few a frame)
	std::vector<Node*> probeList;
	void BindVertices (const Node *n);

	OBJHANDLE hPlanet;
	Scene *scene;
	vkc::Context *ctx;
	TextureManager *texmgr;
	TileRenderer *tr;
	std::shared_ptr<PlanetLayers> layers;
	std::unique_ptr<Node> root[2];
	bool clouds;
	double radius;        // radius of the rendered sphere (mean radius, or cloud layer radius)
	double maxElev = 0.0;
	int maxLevel = 18;
	double meshTime = 0.0; int meshCount = 0; // (ORBITER_VK_TILE_DEBUG)
	int dbgNew = 0, dbgFreed = 0, dbgRbNew = 0, dbgRbElev = 0, dbgDetail = 0; // (ORBITER_VK_TILE_DEBUG: the tree's churn)
	double splitPixels = 300.0; // split tiles that cover more than this on screen
	double lodScale = 1.0;      // that raised by this over the tile budget (a zoomed view)
	double splitEff = 300.0;    // splitPixels * lodScale (this frame)
	int elevMode = 1;     // interpolation of the elevation data as in the core: 1 linear, 2 cubic spline
	bool detail = false;  // procedural terrain detail (oapiSurfaceDetail)
	SURFDETAILPARAM detailPrm{}; // its parameters
	int groundWorld = 0;  // the kind of world for the ground materials (groundmat.glsl; 0: none)
	uint64_t frame = 0;
	double frameTime = 0.0; // [s] steady clock at this frame's selection
	size_t nMeshes = 0;     // nodes holding a mesh (the tree's video memory, ~0.25 MB each)
	int requestsThisFrame = 0;

	// per-frame camera state in the planet frame
	VECTOR3 ppos{};      // planet global position
	MATRIX3 prot{};      // planet rotation (planet frame -> global)
	VECTOR3 camLocal{};  // camera position, planet frame
	double camDist = 0.0;
	double pixPerRad = 1.0;
	double pixPerRadOut = 1.0; // (out of view: at most a FOV_OUT view's)
	VECTOR3 camLast{};   // camLocal of the last frame
	double camSpeed = 0.0; // the camera's speed over the ground [m/s of simulation time] (Select: tiles no finer than it crosses in MOTION_TIME)
	double minSplit = 0.0; // [m] tiles this small not split (the camera's motion)
	std::vector<Node*> drawList;
	std::vector<Node*> buildList; // (tiles due to replace their parent once all four have meshes: made, not drawn)
	// a point the tiles' distances are taken from (Select), per frame: the
	// camera, vessels near the ground
	struct From { VECTOR3 p, u; double r, lat, lng, cosLat; };
	From MakeFrom (const VECTOR3 &p) const;
	/// a lower bound of the distance of the tile's points from f (cang: the
	/// cosine of the angle between the tile's centre and f's direction)
	double LowerDist (const Node *n, const From &f, double cang, double emin, double emax) const;
	From fromCam;
	std::vector<From> fromVessels;
	double vesselRmin = 0.0; // [m] the nearest of them to the planet's centre (Select's chord bound)
	double horizon = 0.0; // [rad] beyond which tiles are hidden (with the highest mountains); <0: none
	std::vector<VECTOR3> groundVessels; // positions of vessels near the ground, planet frame (finest tiles under them)
	std::vector<double> groundTile;     // [m] the finest tile under each (by the camera's distance)
};

#endif // !__PLANETSURFACE_H
