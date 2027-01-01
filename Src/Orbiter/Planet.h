// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Planet - Logical interface
//
// Notes: Planets (including moons) are assumed top level objects, i.e.
// parent = NULL. Therefore rpos = gpos
// The Attach method only defines the central body (cbody) without linking
// to it as a child.
// Planets can be updated either directly from their elements or dynamically
// from the graviational fields. (definition file option ELLIPTIC_ORBIT)
// Independently, the initial position can be defined by elements or directly
// by a position/velocity vector. (definition file option HAS_ELEMENTS)
// =======================================================================

#ifndef __PLANET_H
#define __PLANET_H

#include "Celbody.h"
#include "Nav.h"
#include "GraphicsAPI.h"
#include "Orbiter.h"
#include "TerrainDetail.h"
#include "GasGiant.h"
#include "WorldCard.h"
#include "GroundClearing.h"
#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
namespace scatter { class GroundScatter; class Cover; }
namespace cities { class CityMap; }
class GroundCeiling;
namespace sea { class Sea; }
#include <filesystem>
namespace fs = std::filesystem;

#define FILETYPE_MARKER 1

class PlanetarySystem;
class Star;
class Elements;
class Base;
class TileManager;
class SurfTile;
class CloudTile;
class ElevationManager;
class ProcTerrain;
template<class T> class TileManager2;

struct _finddata_t;

#pragma pack(push,1)

typedef struct {          // texture tile hierarchy element
	WORD nSubtile;        // number of children at next higher level
	bool bCover;          // children cover tile completely
	DWORD ChildFlag[4];   // subtile flags. bit0: subtile area contains land; bit1: subtile area contains water; bit2: subtile is present
	DWORD ChildIdx[4];    // texture indices for children ((DWORD)-1: child subtile not present)

	// the following fields are transient visibility flags which change
	// with each frame
	bool bVisibilityValid;// the visibility flags are up to date for current frame
	bool bVisible;        // the tile is visible
	bool bChildVis[4];    // child tile is visible in viewport
} TILESPEC;

#pragma pack(pop)

// bitflag masks for TILESPEC::ChildFlag
#define TILESPEC_ISOPAQUE 1        // tile area contains opaque regions
#define TILESPEC_ISTRANSPARENT 2   // tile area contains transparent regions
#define TILESPEC_TILEPRESENT 4     // child tile is present

typedef struct {
	double lng, lat, alt;
	char *site, *addr;
} GROUNDOBSERVERSPEC;

//typedef struct {
//	double lng, lat;
//	char *label[2];
//} USERLABELSPEC;

// =======================================================================
// Class Planet

class Planet: public CelestialBody {
	friend class VPlanet;
	friend class TileManager;
	template<class T> friend class TileManager2;

public:
	Planet (double _mass, double _mean_radius);
	// create a new planet

	Planet (char *fname);
	// create a planet from a config file

	virtual ~Planet ();

	void Setup ();

	int Type() const { return OBJTP_PLANET; }

	const void *GetParam (DWORD paramtype) const;

	void SetPsys (const PlanetarySystem *_psys)
	{ psys = _psys; }

	const PlanetarySystem *GetPsys () const
	{ return psys; }

	inline DWORD nNav() const { return nnav; }
	inline NavManager &NavMgr() { return navlist; }
	inline const NavManager &NavMgr() const { return navlist; }

	inline DWORD nBase() const { return nbase; }

	bool AddBase (Base *_base);
	// Add _base to planet's base list. Returns false if base with this name already exists

	/// [basebuilder] Removes and deletes one of its bases, and its VOR beacons
	/// from the planet's transmitters. False (nothing done): not its base, or
	/// a vessel holds one of its pads. (Vessels' radios tuned to its beacons
	/// are not told: remove bases before vessels exist, until M3)
	bool RemoveBase (Base *_base);
	/// [basebuilder] An edited base in its old one's place (nw null: the old
	/// one taken out); the old one is not deleted (BaseEdit frees it later)
	bool ReplaceBase (Base *old, Base *nw);
	/// [basebuilder] Changes with every base added, replaced or removed
	uint32_t BaseGeneration () const { return baseGeneration; }
	/// [basebuilder] The ground of an edited base made again, before the new
	/// one's Setup (old: what it was; either may be null): the old one's
	/// decks and dry land out, the levelled ground rebuilt, the ground scatter
	/// cleared on the new one; the area recorded
	/// (TerrainEditsSince). The new one's Setup within the elevation
	/// manager's BeginAreaEdit, EndAreaEdit
	void BaseGround (const Base *old, const Base *nw);
	/// [basebuilder] an edit that keeps a base's flat: the areas (unit vector, radius [m])
	/// about what changed (footprints, pads, graded ground; near ones merged); false: too many
	bool LocalGroundChanges (const Base *old, const Base *nw, bool oldClears, bool newClears,
		std::vector<std::pair<Vector, double>> &out) const;
	struct TerrainEdit { double lng, lat, radius; }; // [rad], [m]
	/// changes with every area of ground edited; the areas edited since gen
	uint32_t TerrainEditGeneration () const { return (uint32_t)terrainEdits.size (); }
	std::vector<TerrainEdit> TerrainEditsSince (uint32_t gen) const;
	const TerrainEdit *GetTerrainEdit (uint32_t i) const { return i < terrainEdits.size () ? &terrainEdits[i] : nullptr; }

	Base *GetBase (DWORD i) const { return baselist[i]; }
	// return the planet's i'th surface base (assuming all children are bases)

	Base *GetBase (const char *_name, bool ignorecase = false);
	const Base *GetBase (const char *_name, bool ignorecase = false) const;
	// return base 'name' or 0 if doesn't exist

	void ScanBases (char *path);
	// create surface bases by scanning config files in directory 'path'

	void BeginStateUpdate ();
	void EndStateUpdate ();
	void SyncStateBuffers () override;

	void Update (bool force = false);
	// Perform time step

	void ElToEcliptic (const Elements *el_equ, Elements *el_ecl) const;
	// Transforms orbital elements from planet equatorial
	// reference to ecliptic reference

	inline bool HasAtmosphere() const { return AtmInterface != 0; }
	/// a gas giant (GasGiant.h): deep atmosphere, winds, no solid surface
	inline const GasGiant *GetGasGiant () const { return gasgiant.get(); }
	inline bool HasSurface () const { return !gasgiant; }
	/// [basebuilder] M7: ground for vessels somewhere: a surface, or a gas
	/// giant's floating bases' decks (its deck-only ElevationManager)
	bool HasGround () const;
	/// [basebuilder] M7: the manager a floating base's decks go to (made
	/// deck-only for a gas giant on its first floating base)
	ElevationManager *DeckGround ();
	inline const ATMCONST *AtmParams () const { return (AtmInterface ? &atm : 0); }
	// atmospheric parameters

	bool GetAtmParam (double alt, double lng, double lat, ATMPARAM *prm) const;
	// returns atmospheric parameters as a function of altitude from mean radius and
	// geographic position

	/// how a value of it is known ("mass", "size", "temperature", "air",
	/// "surface", "rotation"): the config's Estimated and Assumed lists
	worldcard::Source SourceOf (const char *what) const;
	/// what its ground is, in words (config: Surface; "" not said)
	const std::string &SurfaceText () const { return surfaceText; }
	/// its mean [K] (config: SurfaceTemp; 0 not said)
	double SurfaceTemp () const { return surfTemp; }
	/// whether the air's temperature is known, not a default
	bool AtmTempKnown () const { return AtmInterface > 1 || atmTempSet; }

	inline double AtmSoundSpeed (double T) const
	{ return (AtmInterface ? sqrt (atm.gamma * atm.R * T) : 0.0); }
	// returns speed of sound as a function of absolute temperature

	inline double AtmRadLimit () const { return atm.radlimit; }
	inline double AtmAltLimit () const { return atm.altlimit; }
	inline double MaxElevation () const { return maxelev; } // (as configured)
	inline double AtmAttenuationLimit () const { return atm_attenuationalt; }
	inline double AtmHazeRange () const { return hazerange; }
	inline double AtmHazeShift () const { return hazeshift; }
	inline double AtmHazeDensity () const { return hazedens; }
	inline const Vector &AtmHazeColor () const { return hazecol; }
	inline double ShadowDepth () const { return shadowalpha; }
	inline double CloudRotationAngle () const { return cloudrot; }
	inline float CloudShadowDepth () const { return cloudshadowcol; }
	inline DWORD MaxPatchLevel() const { return max_patch_level; }
	inline double BBExcess() const { return bb_excess; }
	inline double ElevationResolution() const { return elev_res; }
	inline bool TerrainDetailOn() const { return detail_on; }
	inline const TerrainDetail::Overrides &TerrainDetailCfg() const { return detail_cfg; }
	inline int LabelFormat() const { return label_version; }
	inline const oapi::GraphicsClient::LABELTYPE *LabelLegend() const { return labelLegend; }
	inline int NumLabelLegend() const { return nLabelLegend; }

	void SetLabelActive(int i, bool active)
	{ if (i >= 0 && i < nLabelLegend) labelLegend[i].active = active; }

	Vector GroundVelocity (double lng, double lat, double alt=0.0, int frame=2);
	Vector WindVelocity (double lng, double lat, double alt, int frame=0, WindPrm *prm=NULL, double *windspeed=NULL);
	/// the wind of the layers at altitude alt (surface frame), enabled or not
	Vector LayeredWind (double alt) const;
	// returns a velocity vector in local planet coordinates for ground/air at a point given
	// in equatorial coordinates

	bool CloudParam (double &_cloudalt) const
	{ _cloudalt = cloudalt; return bHasCloudlayer; }

	double Elevation (double lng, double lat) const;
	/// [basebuilder] M7: the ground under something alt [m] over the mean radius (ElevationManager::ElevationUnder)
	double ElevationUnder (double lng, double lat, double alt) const;
	/// [basebuilder] M7: the ground's own height: the terrain and decks lying on it (not one
	/// floating over it) - a ground base's, a stand's, a stack's [m]
	double GroundElevation (double lng, double lat) const;
	/// [basebuilder] M9: the terrain alone at a point, no deck (0: no ground); a
	/// ground base and its objects stand on it (a launch mount's table, a deck,
	/// must not lift them)
	double TerrainElevation (double lng, double lat) const;
	// returns surface elevation at lng/lat w.r.t. planet radius (size)

	GROUNDOBSERVERSPEC const *GetGroundObserver (char *site, char *addr) const;
	GROUNDOBSERVERSPEC const *GetGroundObserver (int idx) const { return observer[idx]; }
	int nGroundObserver() const { return nobserver; }
	// return the location of a ground observer site

	void InitDeviceObjects ();
	void DestroyDeviceObjects ();
	// Load and free textures required by the planet's visual

	TileManager *TileMgr() const { return tmgr; }
	TileManager2<SurfTile> *SurfMgr2() const { return smgr2; }
	ElevationManager *ElevMgr() const { return emgr; }
	/// Paved ground at a point: a floating deck, a landing pad's dry land,
	/// a base's graded ground (its runways with their overruns and
	/// shoulders, graded areas). Contacts sound paved there; no tracks
	bool Paved (double lng, double lat) const;
	/// procedural relief (no elevation data: the exoplanets), or null
	const ProcTerrain *ProcSurface () const { return proc_.get(); }
	/// rocks and vegetation on the ground (GroundScatter.h; null if the planet has none)
	scatter::GroundScatter *Scatter() const;
	/// Read it on a thread; whether it is there (Scatter waits for it if not)
	bool ScatterAhead () const;
	/// What the ground at a place [rad] is made from (its city's map) is there: a ship put there or the camera
	/// moved there waits for nothing. If not, a thread reads it: ask again
	bool GroundAhead (double lat, double lng) const;
	/// (as Scatter, without making it: any thread)
	scatter::GroundScatter *ScatterIfMade () const { return scatterReady ? scatter_.get() : nullptr; }
	/// the ground's cover read from the surface texture and water mask tiles
	/// (a vessel's contacts: what it stands on; made on first use, its own
	/// tile cache - not the scatter's)
	scatter::Cover *GroundCover () const;
	/// clear the ground scatter around a point (planet frame) where a vessel
	/// is placed on the ground (kept until the scatter is made)
	void ClearScatter (const Vector &p, double radius);
	/// [basebuilder] the ground text-made bases' pieces clear (any thread)
	GroundClearing &Clearing () const;
	/// [basebuilder] M5: the Config/ file a stock base was made from (as the
	/// Base file constructor takes it, and the place the planet's list gave
	/// it: 0 0 = the file's own); false: none (not a stock base's name)
	struct StockFile { std::string path; double lng = 0.0, lat = 0.0; };
	bool StockBaseFile (const std::string &name, StockFile &out) const;
	/// [basebuilder] scatter and city cells about a point made again (no clearing added)
	void InvalidateGround (const Vector &p, double radius);
	const std::vector<std::pair<Vector,double>> &ScatterClearings () const { return scatterClear; }
	/// procedural cities (Cities.h; null if the planet has none)
	cities::CityMap *Cities() const;
	/// the sea (Sea.h; null if the planet has none)
	sea::Sea *GetSea() const;
	/// the highest places of its ground, for contacts (GroundCull.h; main thread)
	GroundCeiling *Ceiling() const;
	/// The ground under a point for contacts: as ElevationManager::Elevation
	/// (terrain, decks), but under open water the seabed (normal: up)
	double SolidElevation (double lat, double lng, int reqlvl = 0, std::vector<ElevationTile> *tilecache = 0, Vector *normal = 0, double under = 1e30) const;
	TileManager2<CloudTile> *CloudMgr2() const { return cmgr2; }
	void ForEach(int type, std::function<void(const fs::directory_entry&)> callback) {
		extern Orbiter* g_pOrbiter;
		fs::path path;
		std::string ext;
		switch (type) {
		case FILETYPE_MARKER:
			ext = ".mkr";
			if (labelpath) path = labelpath;
			else           path = fs::path(g_pOrbiter->Cfg()->CfgDirPrm.ConfigDir) / name / "Marker";
			break;
		}
		std::error_code ec;
		for (const auto& entry : fs::directory_iterator(path, ec)) {
			if (entry.path().extension().string() == ext) {
				callback(entry);
			}
		}
	}

	//USERLABELSPEC const *GetUserLabel (int idx) const { return userlabel+idx; }
	//int nUserLabel () const { return nuserlabel; }
	//struct LABELLIST {
	//	int length;
	//	int colour;
	//	int shape;
	//	float size;
	//	float distfac;
	//	bool active;
	//};
	oapi::GraphicsClient::LABELLIST *LabelList (int *nlist = 0) const { if (nlist) *nlist = nlabellist; return labellist; }
	void ScanLabelLists (std::ifstream &cfg);
	// read surface label lists as defined in config file

	void ScanLabelLegend();

	void ActivateLabels(bool activate);

protected:

	int AtmInterface;        // atmospheric data interface:
	                         // 0: no atmosphere
	                         // 1: use simple exponential profile
							 // 2: use obsolete <Planet>_AtmPrm module function
	                         // 3: use CELBODY::clbkAtmParam interface
	                         // 4: use CELBODY2::clbkAtmParam interface
	ATMCONST atm;            // atmospheric parameters	
	double atmTemp = 288.16; // [K] of an atmosphere defined by its config (AtmTemperature)
	std::string estimated, assumed, surfaceText;
	double surfTemp = 0.0;
	bool atmTempSet = false;
	double atm_attenuationalt; // altitude limit for calculation of light attenuation on vessels (should be moved into ATMCONST!)

	bool bHasCloudlayer;     // planet has separate cloud layer
	bool bBrightClouds;      // oversaturate cloud brightness?
	bool bCloudMicrotex;     // use micro-textures for clouds
	bool bWaterMicrotex;     // use micro-textures for water surfaces ("specular ripples")
	double cloudalt;         // altitude of cloud layer
	double cloudrot;         // cloud layer rotation state
	double cloud_micro_alt0, cloud_micro_alt1; // altitude range for cloud micro textures
	double hazerange;        // bleed-in factor of horizon haze into planet disc (0-0.9, 0=none)
	double hazeshift;        // shift of horizon haze reference radius (units of planet radius, default=0)
	double hazedens;         // horizon haze density factor
	Vector hazecol;          // horizon haze colour
	Vector tintcol;          // atmospheric tint colour
	double minelev;          // minimum elevation as read from config file
	double maxelev;          // maximum elevation as read from config file
	double crot_t, crot_offset; // cloud layer rotation time and offset
	double shadowalpha;      // depth of object shadows (1=black, 0=none)
	double shadowcol;        // depth of object shadows (0=black, 1=none) OBSOLETE
	float cloudshadowcol;    // depth of cloud shadows (0=black, 1=none)
	bool bHasRings;          // planet has ring system
	double ringmin, ringmax; // inner/outer ring radii
	double horizon_excess;   // specifies how far beyond the sphere-based horizon to render tiles (to avoid mountains to disappear) 0..infty
	double bb_excess;        // specifies how much to inflate the bounding box (1=double each side)
	FogParam fog;            // distance fog render parameters
	static bool bEnableWind; // allow atmospheric wind effects
	std::unique_ptr<GasGiant> gasgiant;
	oapi::GraphicsClient::LABELTYPE *labelLegend;  // label type legend (label_version >= 2)
	int nLabelLegend;        // number of entries in legend

private:
	void AddObserverSite (double lng, double lat, double alt, char *site, char *addr);
	// add the position of a surface observer camera to the list

	const PlanetarySystem *psys; // system the planet belongs to

	DWORD nbase;
	Base **baselist;
	uint32_t baseGeneration = 0; // [basebuilder]
	std::vector<TerrainEdit> terrainEdits; // [basebuilder] (every one: the count is the generation)
	// list of surface bases

	int nnav;
	NavManager navlist;
	// list of nav transmitters

	int nobserver;
	GROUNDOBSERVERSPEC **observer;

	oapi::GraphicsClient::LABELLIST *labellist;
	int nlabellist;
	char *labelpath;

	DWORD max_patch_level;
	// resolution limit for sphere patch representation of planet's visual (<= 10)

	int min_cloud_level;
	int max_cloud_level;
	// separate cloud layer is rendered from this resolution

	LPDIRECTDRAWSURFACE7 *cloudtex;   // textures for cloud layer - TODO: replace with SURFHANDLE!
	int ncloudtex;

	LPDIRECTDRAWSURFACE7 *ringtex;    // textures for ring system (if bHasRings) - TODO: replace with SURFHANDLE!
	int nringtex;

	int tmgr_version;                 // which tile manager?
	int cmgr_version;                 // which cloud manager?
	int label_version;				  // what method to render surface labels?
	TileManager *tmgr;                // surface tile manager (legacy)
	TileManager2<SurfTile> *smgr2;    // surface tile manager
	TileManager2<CloudTile> *cmgr2;   // cloud layer manager
	ElevationManager *emgr;           // elevation manager
	double elev_res;                  // target elevation resolution [m]
	bool detail_on;                   // procedural terrain detail
	TerrainDetail::Overrides detail_cfg; // its parameters from the configuration file
	std::unique_ptr<ProcTerrain> proc_;  // procedural relief (SurfaceClass)
	mutable std::unique_ptr<scatter::GroundScatter> scatter_;
	mutable std::future<std::unique_ptr<scatter::GroundScatter>> scatterJob; // (ScatterAhead)
	mutable bool scatterInit = false;
	mutable std::atomic<bool> scatterReady{ false };
	mutable std::unique_ptr<scatter::Cover> cover_;
	mutable bool coverInit = false;
	mutable std::unique_ptr<cities::CityMap> cities_;
	int citiesFor = -1; // [s] (Update: the ships' cities last looked for)
	mutable std::atomic<cities::CityMap*> citiesMade{ nullptr }; // (Update: only once there are)
	mutable std::once_flag citiesOnce; // (TerrainDetail asks from the client's threads)
	mutable std::unique_ptr<sea::Sea> sea_;
	mutable std::unique_ptr<GroundCeiling> ceiling;
	mutable std::once_flag seaOnce;
	std::vector<std::pair<Vector,double>> scatterClear;
	mutable std::unique_ptr<GroundClearing> clearing_; // [basebuilder]
	std::map<std::string, StockFile> stockFiles;       // [basebuilder] (stock bases' files, by name)
	mutable std::once_flag clearingOnce;
};

#endif // !__PLANET_H