// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Base - class for planetary surface bases

#ifndef __BASE_H
#define __BASE_H

#include <cstdint>
#include "Body.h"
#include "Nav.h"
#include "CollisionHull.h"
#include <future>
#include <vector>
#include <istream>
#include <string>

class Planet;
class PlanetarySystem;
class Vessel;
class VesselBase;
class Mesh;
class BaseObject;
class Base;
struct SurftileSpec;

typedef struct {
	Vector relpos;
	int status;           // 0=free, 1=occupied, 2=booked
	VesselBase *vessel;   // vessel assigned to pad
	Nav_VTOL *nav;        // pointer to NAV transmitter
} LpadSpec;

typedef struct {
	double lng1, lat1;    // runway end point 1 (and ILS reference point 1)
	double lng2, lat2;    // runway end point 2 (and ILS reference point 2)
	double appr1;         // approach angle to p1 (= angle to p2+pi) [rad]
	double length;        // runway length [m]
	Nav_ILS *ils1, *ils2; // ILS definitions (0 if N/A)
} RwySpec;

// =======================================================================
// Class Base

class Base: public Body {
	friend class VBase;

public:
	Base (char *fname, Planet *_planet, double _lng = 0, double _lat = 0);
	// create a Base from a config file
	// lng and lat are only used if not defined in the config file

	/// [basebuilder] A base from BASE-V2.0 text (a save's BEGIN_BASES entry),
	/// named _name (not the text's Name item); vkLights: the Vulkan client's
	/// lights for it (Config/VK/Bases lines; "" = the file there, as a stock base's)
	Base (const char *_name, Planet *_planet, std::istream &text, const std::string &vkLights, bool stock = false);

	/// [basebuilder] A stock base (from Config/, or a save's or a live edit
	/// of one: it keeps its name), not one a player made
	bool Stock () const { return stock; }
	/// [basebuilder] Made by the text constructor (a player's base, an edited
	/// stock base): its pieces clear the ground under them (GroundClearing)
	bool FromText () const { return fromText; }
	/// [basebuilder] Each Base made has its own (the client's visual of a base
	/// follows it: an edited base is a new Base)
	uint32_t Revision () const { return revision; }
	/// [basebuilder] Its VORs into (out of) the planet's list (Planet::AddBase,
	/// ReplaceBase, RemoveBase): the base owns them when they are out
	void RegisterVORs (NavManager &nm);
	void UnregisterVORs (NavManager &nm);
	/// [basebuilder] A pad's status and vessel, as an edited base's ships keep theirs
	void SetPadStatus (int pad, int status, VesselBase *vessel);
	inline DWORD nObj () const { return nobj; }

	/// [basebuilder] The BASE-V2.0 text it was made from (a stock base's: its file)
	const std::string &SourceText () const { return srcText; }
	/// [basebuilder] Its own Vulkan lights text ("" = none: Config/VK/Bases/<Name>.cfg)
	const std::string &VkLightsText () const { return vkLightsText; }

	virtual ~Base ();

	int Type () const { return OBJTP_SURFBASE; }

	void Setup();

	virtual void Update (bool force = false);

	virtual void Attach (Planet *_parent);
	// Add *this as a child to "_parent"

	const Planet *RefPlanet () const { return (Planet*)cbody; }
	// The planet the base is located on

	void EquPos (double &_lng, double &_lat) const
	{ _lng = lng, _lat = lat; }
	// Return equatoral coordinates

	inline double Elevation() const { return elev; }
	// Return mean base elevation (a floating base's: its altitude)

	/// Graded ground (BEGIN_GRADE: "x z length width bearing [plane [group]]"
	/// per line; centre in the base frame (x south, z east) [m], length along
	/// the bearing [deg from north]): the terrain within levelled to the
	/// data's mean there, or (plane 1) to the plane fitted to them (runways
	/// on a slope), blended back to the data's ground about it. Areas of one
	/// group (> 0) share a level: the mean over all of them. Landing pads in
	/// a level area take its level
	struct Grade { double x, z, len, wid, bearing; bool plane; int group; bool level = false; bool paved = true; int layer = 0; }; // (level: across it, a runway; paved: not a lakebed runway's bare ground; layer: [basebuilder] M8 1 a road, 2 a piece's ground patch - blended under the pads and other grades, TerrainDetail::PadLevel)
	const std::vector<Grade> &Grades () const { return grades; }
	/// Bare earth about the base (BareEarth = radius [blend], [m]; default
	/// none, blend 3000): the elevation data are surface models (trees,
	/// buildings: Cape Canaveral's canopy stood 5-10 m over its flat ground);
	/// within radius of the base the terrain is levelled to the ground under
	/// them (GroundFilter), blended back to the data over blend beyond it.
	/// Its pads and graded ground levelled to that ground too. Areas where
	/// the data stay (BEGIN_BAREEARTH_KEEP: "x z radius [blend]" per line,
	/// base frame [m]; the bare earth blended back in over blend beyond,
	/// default 200 m): ground built up on purpose, e.g. launch pads on their
	/// mounds, the pads' meshes and vessels' heights set on the data there
	double BareEarthRadius () const { return bareR; }
	double BareEarthBlend () const { return bareBlend; }
	struct BareKeep { double x, z, r, blend; };
	const std::vector<BareKeep> &BareEarthKeep () const { return bareKeep; }
	/// A place (equatorial) on its graded ground: a runway, its overruns and
	/// shoulders, a graded area (the sounds: paved)
	bool Paved (double lng, double lat) const;
	/// Its runways (up to n into spec, which may be null): their number
	DWORD GetRunways (RUNWAYSPEC *spec, DWORD n) const;
	/// Its generic buildings (BLOCK, HANGAR, HANGAR2, HANGAR3, TANK; up to n into spec): their number
	DWORD GetBuildings (BASEBUILDINGSPEC *spec, DWORD n) const;
	/// Its trains (TRAIN1, TRAIN2; up to n into spec): their number
	DWORD GetTrains (TRAINSPEC *spec, DWORD n) const;
	/// a generic texture's name (Config/Base.cfg) by its id (NameToId); null: none
	static const char *GenericTextureName (LONGLONG id);
	/// Its landing pad pad (0-based); false: none
	bool GetPadSpec (DWORD pad, PADSPEC *spec) const;
	/// [basebuilder] M8: its roads, then its pieces' ground patches (spec may be null); their count
	DWORD GetGroundMarks (GROUNDMARKSPEC *spec, DWORD n) const;
	/// [basebuilder] M8: the margin of its pieces' ground patches (GroundPatch; 0: none, or floating) [m]
	double GroundPatchMargin () const { return patchMargin; }
	/// how far its landing pad pad's mesh reaches from its centre [m] (0: none)
	double PadReach (DWORD pad) const;
	/// [basebuilder] how near its centre a touchdown takes the pad [m]: the
	/// stock 30 m, scaled with a pad larger than stock (stock pads unchanged)
	double PadTouchRadius (DWORD pad) const;

	inline bool Floating() const { return floating; }
	// A floating base (ALTITUDE in its file): an aerostat; its origin at its
	// altitude above the mean radius, its objects about it (not on the
	// ground). Its decks (BEGIN_DECKS: circles "x z radius height" in the
	// base frame) are the ground for vessels over them (ElevationManager::AddDeck)

	void Rel_EquPos (const Vector &relpos, double &_lng, double &_lat) const;
	// converts a base-relative position into longitude/latitude

	void Pad_EquPos (DWORD padno, double &_lng, double &_lat) const;
	// Return equatorial coordinates of landing pad 'padno'

	inline DWORD nPad() const { return npad; }
	inline LpadSpec *PadStatus (int padno) { return lspec+padno; }
	inline const LpadSpec *PadStatus (int padno) const { return lspec+padno; }
	// number of landing pads and pad status

	inline DWORD nRwy() const { return nrwy; }
	inline RwySpec *RwyStatus (DWORD rwyno) { return rwy+rwyno; }
	inline const RwySpec *RwyStatus (DWORD rwyno) const { return rwy+rwyno; }

	inline DWORD nNav() const { return nnav; }
	inline const NavManager &NavMgr() const { return navlist; }

	inline DWORD nVOR() const { return nvor; }
	inline Nav *VOR (DWORD i) { return vor[i]; }
	inline const Nav *VOR (DWORD i) const { return vor[i]; }

	int LandedAtPad (const Vessel *vessel) const;
	// returns padno at which 'vessel' is landed, or -1 if not

	int OccupyPad (Vessel *vessel, int pad = -1, bool forcepad = false);
	// Mark 'pad' as occupied by 'vessel'
	// if pad < 0, pick random free pad
	// return actual pad number, or -1 if no free pad
	// if forcepad=false and pad is occupied, pick random free pad

	int OccupyPad (Vessel *vessel, double _lng, double _lat);
	// select pad containing point (_lng,_lat) and mark as occupied.
	// return pad no, or -1 if pad not free or point not owned by any pad

	void ClearPad (Vessel *vessel);
	// mark the pad occupied by or reserved for 'vessel' as free

	int RequestLanding (Vessel *vessel, DWORD &padno);
	int RequestTakeoff ();
	// Request for landing/takeoff. Return value is result:
	// 1=denied, 2=still pending, 3=granted.
	// if landing clearance is given, padno contains allocated landing pad

	void ReportTakeoff (Vessel *vessel);
	// 'vessel' reports lift-off

	int ReportTouchdown (VesselBase *vessel, double vlng, double vlat);
	// 'vessel' reports touchdown at position (vlng,vlat)

	double CosSunAlt () const;
	// Return cosine of angle between surface normal and direction to
	// the sun (which is assumed in the centre of the global coord system)

	double FootprintRadius (bool runways = true) const;
	// distance of the farthest object, pad or runway end from the base centre [m]

	inline Vector SunDirection () const
	{ return (s1 ? tmul(s1->R, -s1->pos.unit()) : tmul (s0->R, -s0->pos.unit())); }
	// Return vector pointing towards sun (= world coordiate origin) in
	// base local coordinates

	inline const Vector *SunDirectionBuffered () const
	{ return &sundir; }
	// Return vector pointing towards sun (= world coordiate origin) in
	// base local coordinates.
	// This version returns a stored value that is updated in regular intervals

	inline Vector4 ShadowColor () const { return Vector4(0.0, 0.0, 0.0, 0.7); }
	// colour and transparency of shadows. Make this planet-specific

	DWORD GetTileList (const SurftileSpec **_tile) const;

	bool GetGenericTexture (LONGLONG id, SURFHANDLE &daytex, SURFHANDLE &nighttex) const;
	// return day and night textures for given texture id
	// if not found, returns false and sets both textures to NULL

	DWORD GetGenericTextureIdx (LONGLONG id) const;
	// return index of generic textures corresponding to 'id'

	/// Read the mesh files of its objects, for ms at a time, and (laid) then
	/// make those without one, laid on the ground's heights; true: all are
	/// there (else ExportBaseStructures makes the rest at once)
	bool ReadMeshes (double ms, bool laid) const;

	void ExportBaseStructures (Mesh ***mesh_us, DWORD *nmesh_us, Mesh ***mesh_os, DWORD *nmesh_os) const;
	// Export base structures as mesh lists.
	// Includes mesh objects as well as object primitives. Primitives are
	// compacted into a single mesh.
	// Mesh lists are separated into objects rendered under/above ground shadows

	void ExportShadowGeometry (Mesh ***mesh_shadow, double **elev, DWORD *nmesh_shadow) const;
	// Export base structures as mesh lists. This version only exports
	// "above shadow" objects, without textures and materials, and does not
	// restructure the object elements. Can be used for shadow projection
	// calculations

	const std::vector<collision::Hull> &CollisionHulls () const;
	// Collision hulls of the base's structures (base frame): the convex parts
	// of each object; flat objects (runways, pads, ground markings) and
	// moving ones are left out. Made in the background when first asked for
	// (empty until they are ready; cached on disk)

	/// [basebuilder] An old base (edited or deleted) kept as a shell until the
	/// session ends (handles held elsewhere stay readable): its objects,
	/// meshes and hulls freed; name, place, pads and beacons kept
	void ReleaseContents ();
	/// [basebuilder] An edited base: the old one's hulls used until its own are
	/// made (the parts it shares with the old one come from the cache)
	void AdoptInterimHulls (const Base &old);
	/// [basebuilder] its own hulls made (asks for them); parts: the objects
	/// with hulls, made: those decomposed (not from the cache)
	bool HullsReady (int *parts = nullptr, int *made = nullptr) const;
	/// [basebuilder] the hulls as they are now (none made yet: empty), nothing started
	const std::vector<collision::Hull> &CollisionHullsIfReady () const { return colHulls; }

	double CollisionRadius () const { CollisionHulls (); return colRadius; }
	// bounding radius of the collision hulls about the base's origin [m]

	inline bool MapObjectsToSphere() const { return bObjmapsphere; }
	// map base objects onto spherical planet surface?

	void DestroySurfaceTiles ();
	// Destroy the meshes and textures of the high-res surface tiles

	static void CreateStaticDeviceObjects ();
	static void DestroyStaticDeviceObjects ();

	void InitDeviceObjects ();
	void DestroyDeviceObjects ();
	// Load and free textures required by the planet's visual

private:
	void Load (std::istream &is, Planet *_planet, bool ok); // (both constructors: ok false = no file, a bare base)
	std::string srcText;           // [basebuilder] the BASE-V2.0 text it was made from
	std::string vkLightsText;      // [basebuilder] its own Vulkan lights ("" = none)
	//const Planet *planet;
	double rad, lng, lat;          // equatorial coords of the base
	double elev;                   // mean elevation of the base
	bool floating = false;         // a floating base (ALTITUDE)
	struct Deck { double x, z, r, h; };
	std::vector<Deck> decks;       // a floating base's decks (base frame)
	struct Strip { double x0, z0, x1, z1, w, h; };
	std::vector<Strip> strips;     // [basebuilder] M9: its walkways' strips of deck (base frame)
	std::vector<Grade> grades;     // graded ground (base frame)
	double patchMargin = 0.0;      // [basebuilder] M8 (GroundPatch)
	double bareR = 0.0, bareBlend = 3000.0; // bare earth about the base (BareEarth) [m]
	std::vector<BareKeep> bareKeep; // areas the bare earth leaves alone (base frame)
	Vector rpos;                   // base position in local planet frame
	Matrix rrot;                   // rotation matrix in local planet frame
	double objscale;               // size of "typical" base object (for camera-distance dependent render cutoff)
	bool bObjmapsphere;            // map base objects onto spherical planet surface?
	Vector rotvel;                 // base velocity as result of planet rotation in local planet coords (rotvel.y=0)

	DWORD npad;                    // number of landing pads
	int padfree;                   // number of available (unoccupied) pads
	LpadSpec *lspec;               // list of landing pads

	DWORD nrwy;                    // number of runways
	RwySpec *rwy;                  // list of runways

	DWORD nnav;                    // number of nav transmitters
	NavManager navlist;            // list of nav transmitters

	DWORD nvor;                    // number of associated VOR transmitters
	Nav **vor;                     // list of VOR transmitters
	bool vorRegistered = false;    // [basebuilder] (in the planet's list: the planet's to delete)
	bool stock = true;             // [basebuilder]
	bool fromText = false;         // [basebuilder]
	uint32_t revision;             // [basebuilder]

	BaseObject **obj;              // list of base objects
	DWORD nobj;                    // number of base objects

	mutable std::vector<collision::Hull> colHulls; // collision hulls of the structures
	mutable double colRadius = 0.0;
	mutable int colState = 0;      // 0: not asked for, 1: being made, 2: ready
	struct ColResult { std::vector<collision::Hull> hulls; int parts = 0, made = 0; }; // (made: parts decomposed, not from the cache)
	mutable std::future<ColResult> colFuture;
	mutable int colParts = 0, colMade = 0;

	mutable Mesh *genmsh_os, *genmsh_us; // meshes for generic base structures (above/below shadows)
	mutable Mesh **objmsh_os, **objmsh_us; // meshes for base structures (above/below shadows)
	mutable Mesh **objmsh_sh;              // meshes for shadow projection calculations
	mutable double *sh_elev;               // object elevation (for shadow projection calculation)
	mutable DWORD nobjmsh_os, nobjmsh_us, nobjmsh_sh; // list lenghts
	mutable bool objmsh_valid;
	mutable DWORD objRead = 0;             // (ReadMeshes: how far; beyond nobj: those without a file)

	SurftileSpec *tile;            // list of surface tiles
	DWORD ntilebuf;                // list length
	DWORD ntile;                   // number of surface tiles

	Vector sundir;                 // sun direction in base coordinates
	double sundir_updt;            // time of next buffered sun direction update

	// common resources
	static char **generic_mesh_name;         // list of names for generic meshes
	static Mesh *generic_obj_mesh;           // meshes for generic objects
	static int ngenericmesh;                 // number of generic meshes
	static char **generic_tex_name;          // list of names for generic textures
	static LONGLONG *generic_tex_id;         // list of generic texture ids (only uses first 8 characters of texture name!)
	static SURFHANDLE *generic_dtex;         // generic daytime textures
	static SURFHANDLE *generic_ntex;         // generic nighttime textures
	static int ngenerictex;                  // number of generic textures

	bool InitSurfaceTiles () const;
	// Initialise/destroy meshes and textures for high-res base surface tiles

	void ScanObjectMeshes () const;
	// Import object meshes from individual base objects
};

#endif // !__BASE_H