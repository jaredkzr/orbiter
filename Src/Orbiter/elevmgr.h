// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#ifndef __ELEVMGR_H
#define __ELEVMGR_H

#include "windows.h"
#include "Vecmat.h"
#include "ZTreeMgr.h"
#include <vector>
#include <memory>
#include <atomic>

class CelestialBody;

struct ElevationTile {
	ElevationTile() { 
		data = nullptr;
		Clear();
	}
	~ElevationTile() { if (data) delete []data; }

	void Clear() { 
		if (data) delete[]data; 
		data = nullptr;
		mgr = nullptr;
		lvl = tgtlvl = 0;
		latmin = latmax = 0.0;
		lngmin = lngmax = 0.0;
		emin = emax = 0.0;
		last_access = 0.0;
		lat0 = lng0 = 0;
		ilat = ilng = 0;
		quadrants = 0;
		celldiag = false;
		nmlidx = 0;
	}

	INT16 *data;
	int lvl, tgtlvl;
	double latmin, latmax;
	double lngmin, lngmax;
	double emin, emax;
	double last_access;
	int lat0, lng0;
	int ilat, ilng;
	int quadrants;
	bool celldiag;
	int nmlidx;
	const class ElevationManager* mgr;
};

/// [basebuilder] M7: no ground at all (a gas giant's deck-only manager, off its decks) [m]
const double NO_GROUND = -1e9;

class ElevationManager {
public:
	ElevationManager (const CelestialBody *_cbody);
	/// [basebuilder] M7: only decks for ground (a gas giant with floating
	/// bases): the terrain is NO_GROUND everywhere
	void SetDeckOnly () { deckOnly = true; }
	bool DeckOnly () const { return deckOnly; }
	~ElevationManager();
	double Elevation (double lat, double lng, int reqlvl=0, std::vector<ElevationTile> *tilecache = 0, Vector *normal=0, int *lvl=0) const;
	/// [basebuilder] M7 (Elevation: never NO_GROUND - 0 there; ElevationUnder: NO_GROUND
	/// where a deck-only manager has no deck under the asker)
	/// [basebuilder] M7: the ground under something alt [m] over the mean
	/// radius: the terrain and the decks no more than DECK_REACH over it (a
	/// deck is ground for what is on or over it, not for what is under it)
	/// counts the changes to the ground (decks, strips, bases' levels)
	unsigned Revision () const { return revision; }
	/// A number no other one has had (tile caches kept beyond a session)
	unsigned Serial () const { return serial; }
	double ElevationUnder (double lat, double lng, double alt, int reqlvl=0, std::vector<ElevationTile> *tilecache = 0, Vector *normal=0, int *lvl=0) const;
	static constexpr double DECK_REACH = 50.0;
	/**
	* \brief Synthesize an elevation tile by interpolating from the parent
	* \param ilat latitude index of target tile
	* \param ilng longitude index of target tile
	* \param lvl resolution level of target tile
	* \param pilat latitude index of source tile
	* \param pilng longitude index of source tile
	* \param plvl resolution level of source tile
	* \param pelev source tile data
	* \param [out] elev target tile data
	* \param emean if != 0, receives mean elevation
	* \note Requires lvl > plvl. The parent tile parameters must be an actual parent of the target (i.e. target covers a sub-area of the parent)
	*/
	void ElevationGrid (int ilat, int ilng, int lvl, int pilat, int pilng, int plvl, INT16 *pelev, float *elev, double *emean=0) const;
	void ElevationGrid(int ilat, int ilng, int lvl, int pilat, int pilng, int plvl, INT16* pelev, INT16* elev, double* emean = 0) const;
	/// procedural terrain detail (nullptr if off)
	const class TerrainDetail *Detail () const;
	/// the data alone: without the procedural detail and the graphics
	/// client's filter (clbkFilterElevation); with a tile cache of its
	/// own, safe on another thread
	void SetNoDetail ();
	/**
	* \brief A deck of a floating base: inside the circle about (lat, lng)
	*   the ground (for vessels, Elevation) is at least elev; not in the
	*   terrain's meshes
	* \param radius [m]
	* \param elev above the mean radius [m]
	*/
	void AddDeck (double lat, double lng, double radius, double elev, const void *owner = nullptr);
	/// [basebuilder] M9: a strip of deck (an aerostat walkway): within width/2 of
	/// the line from (lat0, lng0) to (lat1, lng1), between its ends, the ground
	/// is at elev for what is on or over it (as a deck)
	void AddStrip (double lat0, double lng0, double lat1, double lng1, double width, double elev, const void *owner = nullptr);
	/// the highest deck covering (lat, lng) [m above the mean radius], or -1e10 if none
	double DeckElevation (double lat, double lng) const;
	/**
	* \brief Ground a base has made: a landing pad on a coast - inside the
	*   circle about (lat, lng) no water (the sea: Sea::At), whatever the
	*   terrain's data and the water mask say
	* \param radius [m]
	*/
	void AddDryLand (double lat, double lng, double radius, const void *owner = nullptr);
	/// [basebuilder] An owner's (a base's) decks and dry land taken out. Between
	/// BeginAreaEdit and EndAreaEdit, changes go to a copy published at the
	/// end (threads reading the elevation see the old set or the new one);
	/// outside them (at load) they are made in place
	void RemoveOwner (const void *owner);
	/// [basebuilder] the detail's levelled ground about an edited base made again (TerrainDetail::RebuildBase)
	void RebuildBase (const class Base *old, const class Base *nw);
	void BeginAreaEdit ();
	void EndAreaEdit ();
	bool DryLand (double lat, double lng) const;

	/// nodes per tile side of RefTile's data (a border of one node before and two after)
	static int RefStride ();
	/**
	* \brief An elevation tile of the data alone (with its modifications; no
	*   detail, no client filter) at file level lvl, in metres: row length
	*   RefStride(), row 0 and column 0 the border node before the tile's
	*   south-west node (rows south to north). Where the tile does not exist it
	*   is made from the finest existing ancestor, as the meshes' elevation
	*   is. Thread safe.
	* \param lvl file level (at least 5)
	* \param ilat, ilng tile indices (from the north pole, from -180 degrees)
	* \param out receives RefStride()^2 values
	* \return false if there is no data (no elevation, or no tile at any level)
	*/
	bool RefTile (int lvl, int ilat, int ilng, std::vector<float> &out) const;

protected:
	int  Quadrant(double lat, double lng, int lvl) const;
	bool TileIdx (double lat, double lng, int lvl, int *ilat, int *ilng) const;
	INT16 *LoadElevationTile (int lvl, int ilat, int ilng, double tgt_res) const;
	/// a tile as it is in the files (scaled to tgt_res, gaps filled), its rows not averaged towards the poles
	INT16 *LoadRawElevationTile (int lvl, int ilat, int ilng, double tgt_res) const;
	/// LoadElevationTile and LoadElevationTile_mod at the body's resolution,
	/// through the tiles shared by its managers (a copy; nullptr: none)
	INT16 *LoadSharedTile (int lvl, int ilat, int ilng) const;
	bool LoadElevationTile_mod (int lvl, int ilat, int ilng, double tgt_res, INT16 *elev) const;
	bool HasElevationTile(int lvl, int ilat, int ilng) const;
	/// the terrain alone (Elevation without the decks)
	double Terrain (double lat, double lng, int reqlvl, std::vector<ElevationTile> *tilecache, Vector *normal, int *lvl) const;

private:
	const CelestialBody *cbody;
	int maxlvl = 0;
	int mode = 0;  // elevation mode (0=no elevation, 1=linear interpolation, 2=cubic interpolation)
	double elev_res = 1;  // elevation resolution [m]
	DWORD tilesource = 2; // bit 1: try loading from cache, bit 2: try loading from archive
	ZTreeMgr *treeMgr[5];
	bool bDirExists, bModExists;
	bool hasData = true; // elevation tiles (archive or directory); else flat, with the detail on it
	const class ProcTerrain *proc = nullptr; // procedural relief (no data)
	mutable std::vector<ElevationTile> *local_cache = nullptr;
	mutable std::unique_ptr<class TerrainDetail> detail;
	mutable bool detailInit = false;
	bool dataOnly = false; // (SetNoDetail)
	bool deckOnly = false; // (SetDeckOnly)
	struct Deck { double lng, slat, clat, cosr, elev; const void *owner; double r; };
	struct Strip { Vector p0, p1; double halfw, elev; const void *owner; }; // (p0, p1: unit vectors, planet frame)
	struct Areas {
		std::vector<Deck> decks; // (AddDeck)
		std::vector<Deck> dry;   // (AddDryLand: elev unused)
		std::vector<Strip> strips; // (AddStrip)
	};
	/// a strip's ground at a point (unit vector u): elev, or false off it
	bool OnStrip (const Strip &s, const Vector &u) const;
	std::atomic<unsigned> revision{ 0 };
	const unsigned serial = NextSerial ();
	static unsigned NextSerial () { static std::atomic<unsigned> n{ 0 }; return ++n; }
	Areas *Editable (); // (the set changes go to)
	std::atomic<const Areas*> areas;                   // the published set
	std::vector<std::unique_ptr<Areas>> areaSets;      // (every set published: freed with the manager)
	std::unique_ptr<Areas> staging;                    // (BeginAreaEdit: the copy changed)
};

#endif // !__ELEVMGR_H