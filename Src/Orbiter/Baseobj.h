// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#ifndef __BASEOBJ_H
#define __BASEOBJ_H

#include "D3dmath.h"
#include "D3d7util.h"
#include "Shadow.h"
#include <vector>

#define OBJSPEC_EXPORTMESH         0x0001 // object exports mesh
#define OBJSPEC_EXPORTVERTEX       0x0002 // object exports vertex groups
#define OBJSPEC_EXPORTSHADOW       0x0004 // object exports its shadows (or parts of it)
#define OBJSPEC_RENDERBEFORESHADOW 0x0008 // object wants to render itself completely or partly before shadows
#define OBJSPEC_RENDERAFTERSHADOW  0x0010 // object wants to render itself completely or partly after shadows
#define OBJSPEC_RENDERSHADOW       0x0020 // object wants to render its own shadow completely or partly
#define OBJSPEC_UPDATEVERTEX       0x0040 // object needs to update itself dynamically
#define OBJSPEC_LPAD               0x0080 // object is a landing pad
#define OBJSPEC_RWY                0x0100 // object is a runway
#define OBJSPEC_UNDERSHADOW        0x0200 // render under shadows (can be overridden by individual groups)
#define OBJSPEC_EXPORTSHADOWMESH   0x0400
#define OBJSPEC_OWNSHADOW          0x0800 // meshobjects only: use mesh group flags for selecting shadow
#define OBJSPEC_WRAPTOSURFACE      0x1000 // meshobjects only: wrap mesh to elevated surface (e.g. taxiways)

// ======================================================================================
// Atomic objects for surface bases

/// pavement textures of runways and pads (RunwayConcrete, RunwayAsphalt,
/// PadPavers: Utils/runway/make_pavement.py): slabs this size [m], this many a side
constexpr float PAVE_SLAB = 7.62f;
constexpr int PAVE_TEXSLABS = 4;

class Base;
class Mesh;

class BaseObject {
public:
	BaseObject (const Base *_base);
	virtual ~BaseObject() = default;

	const Vector &RelPos () const { return relpos; }
	// object position relative to the base frame

	virtual int Read (std::istream &is);
	// read object description from stream and return error flag (0=ok)

	virtual int ParseLine (const char *label, const char *value) { return 0; }
	// interpret a label/value pair read from the object description

	virtual DWORD GetSpecs() const { return 0; }

	virtual void Setup();
	// Initialisation after reading (but before activation)

	virtual void Activate () {};              // initialise object
	virtual void Deactivate() {};             // hibernate

	int nGroup() { return ngrp; }
	// number of exported vertex groups

	virtual bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow) { return false; }
	// Returns specs for exported group 'grp': length of vertex and index lists,
	// texture id and flag to indicate whether group should be rendered before shadows
	// Only objects which set OBJSPEC_EXPORTVERTEX need to implement this

	virtual void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs) {}

	/// A generic building's description (BLOCK, HANGAR, HANGAR2, HANGAR3, TANK:
	/// oapiGetBaseBuildings; spec may be null); false: not one
	virtual bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const { return false; }

	/// A train's description (TRAIN1, TRAIN2: oapiGetBaseTrains; spec may be
	/// null); false: not one
	virtual bool GetTrainSpec (TRAINSPEC *spec) const { return false; }
	// Allow the object to export its groups into vertex list vtx and index list idx
	// On call, idx_ofs is the current total length of the index list and should be
	// updated by the function
	// Only objects which set OBJSPEC_EXPORTVERTEX need to implement this

	virtual Mesh *ExportMesh () { return NULL; }
	// Allow the object to export its visual as a mesh.

	virtual Mesh *ExportShadowMesh (double &elev) { elev = 0.0; return NULL; }

	virtual bool GetShadowSpec (DWORD &nvtx, DWORD &nidx)
	{ return false; }
	// Returns specs for exported shadow mesh
	// Only objects which set OBJSPEC_EXPORTSHADOW need to implement this

	virtual void ExportShadow (VERTEX_XYZ *vtx, WORD *idx) {}
	// Allow the object to export its shadow (or part of it).
	// Note that vtx need not be initialised at this point, but objects should store
	// the pointer for use in UpdateShadow
	// Only objects which set OBJSPEC_EXPORTSHADOW need to implement this

	virtual void Update () {}
	// allow object to update itself (but not its shadows). Only needs to be implemented
	// for objects which set OBJSPEC_UPDATEVERTEX

	virtual void UpdateShadow (Vector &fromsun, double az) {}
	// update shadow vertices according to shadow vector 'fromsun' (azimuth angle 'az')
	// Note that this function is for updates according to changes in sun position.
	// Fast changing shadows due to dynamic objects should be updated in 'Update'

	virtual void Render (LPDIRECT3DDEVICE7 dev, bool day=true) {}
	// Object renders itself or part of itself. Only objects which set
	// OBJSPEC_RENDERBEFORESHADOW and/or OBJESPEC_RENDERAFTERSHADOW need to implement this

	virtual void RenderShadow (LPDIRECT3DDEVICE7 dev) {}
	// Object renders its own shadow or part of it.
	// Only objects which set OBJSPEC_RENDERSHADOW need to implement this

	const Vector &EquPos () const { return equpos; }
	// Returns the equatorial position of the reference point
	// The radius value includes ground elevation
	// x=lng [rad], y=lat [rad], z=radius [m]

	D3DVALUE ElevCorrection (D3DVALUE px, D3DVALUE pz);
	// Calculate elevation (y) correction as a result of sphere curvature
	// for position px, pz.

	void MapToCurvature (NTVERTEX *vtx, int nvtx);
	// map the vertices in vtx from a flat plane onto the planet curvature, given their position
	// and the radius of the planet. This maps on a vertex basis, not the whole object.

	void MapToAltitude (NTVERTEX *vtx, int nvtx);
	// map the vertices in vtx from a spherical surface to actual elevated surface, given their
	// position. This maps on a vertex basis, not the object as a whole

	static BaseObject *Create (const Base *_base, std::istream &is);
	// read a new BaseObject from a stream

protected:
	void ParseError (const char *msg) const;
	// Log a parse error

	const Base *base; // pointer to associated surface base
	int ngrp;         // number of mesh groups used by the object
	/// (the generic buildings' GetBuildingSpec: type, wall height, textures (ids, repeats) and their number, tank segments)
	void FillBuildingSpec (BASEBUILDINGSPEC *spec, int type, double wallh, const LONGLONG *texid, const D3DVALUE *tus, const D3DVALUE *tvs, int ntex, int nstep = 0) const;

	Vector relpos;    // object position relative to basis frame
	Vector equpos;    // object position in equatorial frame: x=lng [rad], y=lat [rad], z=radius [m]
	Vector scale;     // object scaling factors
	double rot;       // rotation around vertical axis
	double elev;      // elevation of reference point above mean radius [m]
	double yofs;      // vertical translation of reference point against base reference
};

// ======================================================================================
// Generic mesh

class MeshObject: public BaseObject {
public:
	MeshObject (const Base *_base);
	~MeshObject ();
	int ParseLine (const char *label, const char *value);
	int Read (std::istream &is);
	DWORD GetSpecs() const { return specs; }
	void Setup();
	void Activate ();
	void Deactivate();
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportMesh ();
	Mesh *ExportShadowMesh (double &elev);
	void UpdateShadow (Vector &fromsun, double az);
	void Render (LPDIRECT3DDEVICE7 dev, bool day=true);
	void RenderShadow (LPDIRECT3DDEVICE7 dev);
	
private:
	bool LoadMesh (char *fname); // load mesh into local buffer
	DWORD specs;      // object specs as returned by GetSpecs()
	char *fname;      // mesh file name
	LONGLONG texid;   // overall texture
	bool undersh;     // render mesh before shadows?
	bool preload;     // load mesh at program start?
	bool rendershadow;
	bool ownmat;
	float ax, az;
	Mesh *mesh;	
};

// ======================================================================================
// "5-sided block" (no floor) used as simple building etc.

class Block: public BaseObject {
public:
	Block (const Base *_base);
	~Block ();
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const;
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	//bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	//void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	//void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	LONGLONG  texid[3];   // texture ids
	D3DVALUE  tuscale[3], tvscale[3]; // texture scaling factors
	struct DYNDATA {
		D3DVALUE *databuf;    // some geometry data
		//D3DVERTEX *gv0;       // location of exported vertices for group 0
		//VERTEX_XYZ *shvtx;    // location of exported shadow
	} *dyndata;               // lives only during activation
};                        

// ======================================================================================
// class Hangar: a block with a barrel roof

class Hangar: public BaseObject {
public:
	Hangar (const Base *_base);
	~Hangar ();
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const;
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	//bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	//void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	//void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	LONGLONG  texid[3];   // texture ids
	D3DVALUE  tuscale[3], tvscale[3]; // texture scaling factors
	struct DYNDATA {
		NTVERTEX *Vtx;       // block vertices
		//VERTEX_XYZ *shvtx;    // location of exported shadow
	} *dyndata;
};

// ======================================================================================
// class Hangar2: a block with a tent-shaped roof

class Hangar2: public BaseObject {
public:
	Hangar2 (const Base *_base);
	~Hangar2 ();
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const;
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	//bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	//void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	//void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	D3DVALUE  roofh;      // roof height from base to ridge
	LONGLONG  texid[3];   // texture ids
	D3DVALUE  tuscale[3], tvscale[3]; // texture scaling factors
	struct DYNDATA {
		NTVERTEX *Vtx;      // block vertices
		//VERTEX_XYZ *shvtx;   // location of exported shadow
	} *dyndata;
};

// ======================================================================================
// class Hangar3: hangar-type building with barrel roof reaching to the ground
// and recessed entry

class Hangar3: public BaseObject {
public:
	Hangar3 (const Base *_base);
	~Hangar3 ();
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const;
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	//bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	//void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	//void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	LONGLONG  texid[3];   // texture ids
	D3DVALUE  tuscale[3], tvscale[3]; // texture scaling factors
	struct DYNDATA {
		NTVERTEX *Vtx;      // block vertices
		//VERTEX_XYZ *shvtx;   // location of exported shadow
	} *dyndata;
};

// ======================================================================================
// class Tank: a vertical cylinder without a base face

class Tank: public BaseObject {
public:
	Tank (const Base *_base);
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetBuildingSpec (BASEBUILDINGSPEC *spec) const;
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	//bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	//void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	//void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	LONGLONG  texid[2];   // texture ids
	D3DVALUE  tuscale[2], tvscale[2]; // texture scaling factors (mantle and top)
	DWORD     nstep;      // segments for circle
	struct DYNDATA {
		NTVERTEX *Vtx;      // block vertices
	} *dyndata;
};

// ======================================================================================
// class Lpad: base class for landing pads
//
// A pad's surface: pavement (a texture of slabs 25 ft square: concrete,
// RunwayConcrete, on Earth; slabs of sintered regolith, PadPavers,
// elsewhere), its markings described for the graphics client to draw
// (oapiGetBasePadSpec: a perimeter stripe, a touchdown circle, the pad's
// number; ring lights at night). Lines of an LPADx block:
//   STYLE classic        the pad's own texture (TEX) as it was laid out
//   SURFACE concrete|pavers
// The mesh's texture coordinates: across the pad in units of the pavement
// texture (PAVE_TEXSLABS slabs a side; u along the pad's x, v its z, 0 at
// its centre); its group flagged MESHGRP_PAD (UsrFlag 0x20)

class Lpad: public BaseObject {
public:
	Lpad (const Base *_base);
	void SetPadno (DWORD no) { padno = no; }
	DWORD GetPadno () const { return padno; }
	const Vector &GetPos () const { return relpos; }
	const float GetILSfreq () const { return ILSfreq; }
	/// how far the pad reaches from its centre [m] (the octagon's corners, scaled)
	double Radius () const { return 41.85 * fabs (scale.x); }
	/// how far its mesh reaches from its centre [m] (the octagon's rim, the square's corners)
	double Reach () const { return (shape == PADSHAPE_OCTAGON ? 45.3 : 56.57) * fabs (scale.x); }
	/// [basebuilder] its size against a stock pad's (1: stock size)
	double Scale () const { return fabs (scale.x); }
	/// markings described (not STYLE classic): drawn by the client, the pavement tiled
	bool Marked () const { return !classic && !Raised (); }
	/// [basebuilder] M9: a launch mount's pad (RAISED h r): drawn by nothing
	/// (its mount is), its top a deck of radius RaisedR, RaisedH over its ground
	bool Raised () const { return raisedR > 0.0; }
	double RaisedH () const { return raisedH; }
	double RaisedR () const { return raisedR; }
	/// the ground under it (after Setup) [m over the mean radius]
	double GroundElev () const { return elev; }
	void GetSpec (PADSPEC *spec) const;

protected:
	DWORD padno;         // pad number
	float ILSfreq;       // frequency of pad's VTOL ILS signal transmitter [MHz]
	int shape;           // PADSHAPE_xxx
	bool classic = false;
	int surface = -1;    // PADSURF_xxx (-1: by the body: concrete on Earth, pavers elsewhere)
	double raisedH = 0.0, raisedR = 0.0; // [basebuilder] M9 (RAISED)
	/// STYLE, SURFACE, RAISED (the subclasses' ParseLine)
	void ParseCommon (const char *label, const char *value);
	int Surface () const;
	// (Marked: the mesh in the pad's frame, its texture coordinates in metres)
	std::vector<NTVERTEX> mvtx;
	std::vector<WORD> midx;
	void BuildMarked ();
	bool MarkedGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid, bool &undershadow, bool &groundshadow);
	void ExportMarkedGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
};

// ======================================================================================
// class Lpad01: octagonal landing pad

class Lpad01: public Lpad {
	friend class Lpad; // (its rim's template: the marked mesh's)
public:
	Lpad01 (const Base *_base);
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_LPAD; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);

private:
	LONGLONG texid;      // texture id
	static NTVERTEX Vtx[44]; // vertex template
	static WORD Idx[144];     // index template
};

// ======================================================================================
// class Lpad02: square landing pad

class Lpad02: public Lpad {
public:
	Lpad02 (const Base *_base);
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_LPAD; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);

private:
	LONGLONG texid;      // texture id
	static NTVERTEX Vtx[28]; // vertex template
	static WORD Idx[60];      // index template
};

// ======================================================================================
// class Lpad02a: square landing pad (variation)

class Lpad02a: public Lpad {
public:
	Lpad02a (const Base *_base);
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_LPAD; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);

private:
	LONGLONG texid;      // texture id
	static NTVERTEX Vtx[37]; // vertex template
	static WORD Idx[96];      // index template
};

// ======================================================================================
// class BeaconArray: line of emissive spheres (implemented as billboards) for
// runway lighting etc.

class BeaconArray: public BaseObject {
public:
	BeaconArray (const Base *_base);
	DWORD GetSpecs() const { return OBJSPEC_RENDERAFTERSHADOW | OBJSPEC_UPDATEVERTEX; }
	int Read (std::istream &is);
	void Render (LPDIRECT3DDEVICE7 dev, bool day=true);
	void Update ();
	void Activate ();
	void Deactivate();

private:
	D3DVECTOR end1, end2;
	DWORD count;
	double size;
	Vector *Pos;
	POSTEXVERTEX *Vtx;
	WORD *Idx;
	DWORD nVtx, nIdx;
	LPDIRECTDRAWSURFACE7 tex;  // texture to use
	float col_r, col_g, col_b; // beacon colour
	D3DMATERIAL7 *lightmat;
};

// ======================================================================================
// class Runway: mesh for runway (no lighting)
//
// Its surface either as a texture laid out along it (RWTEX, NRWSEG, RWSEGi:
// the texture's rectangles), or, with MARKINGS, its pavement (a texture
// of slabs 25 ft square: RunwayConcrete, RunwayAsphalt, or RWTEX) and its
// markings described for the graphics client to draw (oapiGetBaseRunways):
//   MARKINGS precision|nonprecision|visual|none|lakebed
//                        (lakebed: marked out on the bare ground of a dry
//                        lake in dark lines - edges, thresholds, centreline,
//                        designators; no pavement, the terrain shows)
//   DESIG <d1> <d2>      designators at END1 (landing towards END2) and END2
//                        (default: from the true heading, two digits)
//   OVERRUN <m1> [<m2>]  paved beyond the thresholds at END1, END2 [m]
//                        (blast pads: chevrons; default 0)
//   SURFACE concrete|asphalt [<m>]  asphalt: concrete this far past each
//                        threshold [m] (default 0)
// The mesh's texture coordinates: across and along it in units of the
// texture, TEXSLABS slabs a side (u: 0 on the centreline, to the right looking
// from END1 to END2; v: 0 at END1); its groups flagged MESHGRP_RUNWAY
// (UsrFlag 0x10)

class Runway: public BaseObject {
	friend class Base;
public:
	Runway (const Base *_base);
	~Runway ();
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_RWY; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	int Read (std::istream &is);
	void Activate ();
	void Deactivate();
	const float GetILSfreq (int i) const { return ILSfreq[i]; }
	/// markings described (MARKINGS): drawn by the client, the pavement tiled
	bool Marked () const { return markings >= 0; }
	/// marked out on bare ground (MARKINGS lakebed): no pavement
	bool Unpaved () const { return markings == RWMARK_LAKEBED; }
	void GetSpec (RUNWAYSPEC *spec) const;

	static constexpr float SLAB = PAVE_SLAB;      // [m] a slab of the pavement (25 ft)
	static constexpr int TEXSLABS = PAVE_TEXSLABS; // slabs a side of the pavement textures

private:
	int markings = -1;        // RWMARK_xxx; -1: none described (RWSEG layout)
	char desig[2][4] = {};    // designators at END1, END2 ("": from the heading)
	float overrun[2] = {};    // [m]
	int surface = RWSURF_CONCRETE;
	float concreteEnds = 0.0f; // [m] (asphalt)
	struct MarkedGroup { LONGLONG tex; std::vector<NTVERTEX> vtx; std::vector<WORD> idx; };
	std::vector<MarkedGroup> mgrp; // (Marked: the mesh, a group per texture)
	void ActivateMarked ();

	D3DVECTOR end1, end2;
	float ILSfreq[2];
	DWORD nrwseg;      // number of texture segments in runway mesh
	struct RWSEG {                   // runway segment specs
		DWORD subseg;                // number of sub-segments
		D3DVALUE len;                // segment length (1=full runway)
		D3DVALUE tu0, tu1, tv0, tv1; // segment texture coordinates
	} *rwseg;
	D3DVALUE width;    // runway (half-)width [m]
	LONGLONG texid[1]; // texture ids
	struct DYNDATA {
		DWORD nRwVtx;        // number of vertices for runway mesh
		DWORD nRwIdx;        // number of indices for runway mesh
		NTVERTEX *RwVtx;    // list of runway vertices
		WORD *RwIdx;         // list of runway indices
	} *dyndata;
};

// ==============================================================================
// class RunwayLights: standard lighting for runways (using the same techniques
// as BeaconArray)

class RunwayLights: public BaseObject {
public:
	RunwayLights (const Base *_base);
	~RunwayLights ();
	void Setup ();
	DWORD GetSpecs() const { return OBJSPEC_RENDERAFTERSHADOW | OBJSPEC_UPDATEVERTEX; }
	int Read (std::istream &is);
	void Render (LPDIRECT3DDEVICE7 dev, bool day=true);
	void Update ();
	void Activate ();
	void Deactivate ();

private:
	void VertexArray (DWORD count, const Vector &cpos, const Vector &pos, const Vector &ofs, double size, POSTEXVERTEX *&Vtx);
	// Calculates the billboard vertices for an array of 'count' beacons, starting at 'pos', each offset from the previous
	// by 'ofs'. cpos is camera position, 'size' is beacon size, 'Vtx' is the result
	// The Vtx pointer is moved past the end of the current list on return

	D3DVECTOR end1, end2;
	DWORD count1;   // number of side line beacons
	D3DVALUE width; // runway (half-)width [m]
	struct VASIDATA {                 // parameters for Visual Approach Slope Indicator (VASI)
		float apprangle;              //    designated approach angle
		float lightsep;               //    separation between red and white indicator lights
		float ofs;                    //    offset of red lights from runway end
	} *vasi;
	struct PAPIDATA {                 // parameters for Precision Approach Path Indicator (PAPI)
		float apprangle;              //    designated approach angle
		float aperture;               //    aperture (angular sensitivity)
		float ofs;                    //    offset from runway end
	} *papi;
	struct DYNDATA {
		DWORD nb_centre, nb_side, nb_approach, nb_end; // number of lights: runway centre, runway side, approach path, runway end
		DWORD nb_vasi_w, nb_vasi_r;                    // number of white and red VASI approach indicators (if any)
		DWORD nb_tot, nb_white_night, nb_white_day, nb_red; // number of lights: total, white, red
		Vector ref1; // reference point 1 (=end1)
		Vector ref2; // reference point 2 (=end2)
		Vector dir;  // unit vector from ref1 to ref2
		Vector nml;  // horizontal unit vector perpendicular to dir
		Vector ofs1; // offset vector between centerline lights
		Vector ofs3; // offset from centerline to runway edge
		Vector ofs4; // offset from centerline to VASI white lights
		Vector ofs5; // offset from centerline to VASI red lights
		double vasi_ry, vasi_wy; // VASI red/white light elevation
		int flashpos; // position of flashing approach light
		double flashtime; // time of next strobe light change
		const double *csun; // pointer to cosine of sun altitude in parent vbase
		bool night;       // skip runway center and side lines during daytime
		POSTEXVERTEX *Vtx, *Vtx_white_night, *Vtx_white_day, *Vtx_red, *Vtx_PAPI;
		WORD *Idx, *Idx_white_night, *Idx_white_day, *Idx_red, *Idx_PAPI_w, *Idx_PAPI_r;
		DWORD nVtx, nVtx_white_night, nVtx_white_day, nVtx_red;
		DWORD nIdx, nIdx_white_night, nIdx_white_day, nIdx_red;
		DWORD PAPIwhite;
		LPDIRECTDRAWSURFACE7 tex;
	} *dyndata;
};

// ======================================================================================
// class Train: base class for train-type objects (including straight track)

class Train: public BaseObject {
public:
	Train (const Base *_base);

protected:
	void Init (const D3DVECTOR &_end1, const D3DVECTOR &_end2);
	void Setup ();

	void SetCabin (DWORD nvtx, const NTVERTEX *ref, NTVERTEX *res,
		const D3DVECTOR &pos, const D3DVECTOR &ofs);
	// Place cabin, defined by vertices 'ref' at position 'pos' (relative
	// to end1) and return transformed vertices in 'res'
	// 'ofs' is a translation applied up front

	D3DVALUE MoveCabin (D3DVALUE &pos, D3DVALUE &vel, bool &atmin);

	void FillTrainSpec (TRAINSPEC *spec, int type, double height) const;
	char texname[32] = "";   // its texture's name (TEX: as read; the generic textures' names are known only with a graphics client)
	// update cabin position 'pos' and velocity 'vel' and return
	// the displacement. if 'atmin' is true on exit, the cabin is
	// at minpos

	D3DVECTOR end1, end2;    // track terminal points in local base coords
	D3DVECTOR dir;           // direction from end1 to end2
	D3DVALUE length;         // distance between end1 and end2
	D3DVALUE minpos, maxpos; // movement limits for train along track
	D3DVALUE maxspeed;       // max speed [m/s]
	D3DVALUE slowzone;       // distance over which train decelerates at ends

private:
	D3DVALUE speedfac;       // aux for cabin movement
};

// ======================================================================================
// class Train1: monorail-type train

class Train1: public Train {
public:
	Train1 (const Base *_base);
	~Train1 ();
	int Read (std::istream &is);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOW | OBJSPEC_UPDATEVERTEX; }
	bool GetTrainSpec (TRAINSPEC *spec) const { if (spec) FillTrainSpec (spec, TRAIN_MONORAIL, 0.0); return true; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &_texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	void Update ();
	void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();

private:
	D3DVALUE cpos, cvel;          // cabin position (from p1) and speed
	LONGLONG texid;               // texture id for cabin and track
	D3DVALUE tuscale_track;       // texture scaling (for track only)
	NTVERTEX *cabinvtx;           // pointer to exported cabin vertices
	VERTEX_XYZ *shvtx;            // pointer to exported shadow vertices
	struct DYNDATA {
		NTVERTEX *Vtx;            // cabin and track vertices
		LPDIRECTDRAWSURFACE7 tex; // texture to use
		int tick;                 // render counter
	} *dyndata;
};

// ======================================================================================
// class Train2: hangrail-type train

class Train2: public Train {
public:
	Train2 (const Base *_base);
	~Train2 ();
	int Read (std::istream &is);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOW |
		OBJSPEC_RENDERAFTERSHADOW | OBJSPEC_RENDERSHADOW | OBJSPEC_UPDATEVERTEX; }
	bool GetTrainSpec (TRAINSPEC *spec) const { if (spec) FillTrainSpec (spec, TRAIN_HANGRAIL, height); return true; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &_texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	bool GetShadowSpec (DWORD &nvtx, DWORD &nidx);
	void ExportShadow (VERTEX_XYZ *vtx, WORD *idx);
	void Update ();
	void UpdateShadow (Vector &fromsun, double az);
	void Activate ();
	void Deactivate ();
	void Render (LPDIRECT3DDEVICE7 dev, bool day);
	void RenderShadow (LPDIRECT3DDEVICE7 dev);

private:
	D3DVALUE height;            // height of supports over ground
	LONGLONG texid;             // texture id for cabin and track
	D3DVALUE tuscale_track;     // texture scaling (for track only)
	NTVERTEX *cabinvtx[2];     // pointers to exported cabin vertices
	VERTEX_XYZ *shvtx;          // pointer to exported shadow vertices
	struct DYNDATA {
		D3DVALUE cpos[2];       // cabin positions (from end1)
		D3DVALUE cvel[2];		// cabin speeds
		NTVERTEX *rail;        // girder and traverse vertices
		VERTEX_XYZ *rshvtx;     // pointer to rail shadow
		LPDIRECTDRAWSURFACE7 dtex, ntex; // textures to use
		WORD ng;                // number of girders
		int tick;               // render counter
	} *dyndata;
};

// ======================================================================================
// SolarPlant: a grid of ground-mounted solar panels, each on a tripod stand, facing
// the equator and tilted at the site's latitude (a fixed array: exported as static
// geometry, so every client draws it and vessels collide with it)

class SolarPlant: public BaseObject {
public:
	SolarPlant (const Base *_base);
	~SolarPlant ();
	int ParseLine (const char *label, const char *value);
	DWORD GetSpecs() const { return OBJSPEC_EXPORTVERTEX | OBJSPEC_EXPORTSHADOWMESH; }
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid,
		bool &undershadow, bool &groundshadow);
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs);
	Mesh *ExportShadowMesh (double &elev);
	void Activate ();
	void Deactivate();

private:
	double sepx, sepz;         // panel spacing in x and z direction [m]
	int nrow, ncol;            // number of rows and columns of panel matrix
	int npanel;                // number of panels in the plant
	LONGLONG texid;            // texture id
	static const int SV = 48;  // stand vertices a panel: three legs, four quads each
	NTVERTEX *Vtx;             // panels (front faces, back faces: 8 vertices a panel), then the stands
};

// ==============================================================================
// [basebuilder] M8: ground drawn over the levelled terrain - roads (ROAD) and the
// patches under a player's pieces (PatchSet: the base's GroundPatch header) - its
// texture coordinates in units of PAVE_TEXSLABS slabs from each area's centre (u
// along it, v across), the surface's look the client's (GROUNDMARKSPEC,
// MESHGRP_ROAD, MESHGRP_PATCH). Concrete or asphalt on Earth, regolith elsewhere.

/// an area of ground mark: its centre (base frame x, z [m]), half its length along
/// dir (base frame: [rad] from x towards z) and half its width across
struct GroundArea { double x, z, hl, hw, dir; };

class GroundMark: public BaseObject {
public:
	GroundMark (const Base *_base): BaseObject (_base) { ngrp = 0; }
	DWORD GetSpecs () const override { return OBJSPEC_EXPORTVERTEX | OBJSPEC_UNDERSHADOW; } // (flat: no collision hull)
	bool GetGroupSpec (int grp, DWORD &nvtx, DWORD &nidx, LONGLONG &texid, bool &undershadow, bool &groundshadow) override;
	void ExportGroup (int grp, NTVERTEX *vtx, WORD *idx, DWORD &idx_ofs) override;
	void Activate () override;
	/// the group's user flag (MESHGRP_ROAD or MESHGRP_PATCH)
	virtual DWORD MarkFlag () const = 0;
	virtual int MarkType () const = 0; ///< GROUNDMARK_xxx
	int Surface () const { return surface; } ///< GMSURF_xxx
	const std::vector<GroundArea> &Areas () const { return areas; }
	void GetSpec (int area, GROUNDMARKSPEC *spec) const;
	/// what lies on it (pads, runways; a patch: roads), base frame x-z: its mesh cut about them
	void SetHoles (const std::vector<std::vector<std::pair<double, double>>> &h) { holes = h; }
protected:
	/// the body's surface (GMSURF_CONCRETE or GMSURF_ASPHALT on Earth: paved; else regolith)
	int BodySurface (bool asphalt) const;
	std::vector<GroundArea> areas;
	int surface = -1;
private:
	std::vector<NTVERTEX> vtx;
	std::vector<WORD> idx;
	std::vector<std::vector<std::pair<double, double>>> holes;
	bool built = false;
};

/// ROAD: END1 x y z, END2 x y z, WIDTH w [m] (default 8), SURFACE asphalt|concrete|regolith
/// (default: asphalt on Earth, regolith elsewhere); levelled along its length (Base: a grade)
class Road: public GroundMark {
public:
	Road (const Base *_base): GroundMark (_base) {}
	int Read (std::istream &is) override;
	DWORD MarkFlag () const override { return MESHGRP_ROAD; }
	int MarkType () const override { return GROUNDMARK_ROAD; }
	double Length () const { return 2.0 * (areas.empty () ? 0.0 : areas[0].hl); }
	double Width () const { return 2.0 * (areas.empty () ? 0.0 : areas[0].hw); }
};

/// the ground patches under a base's pieces (made by the base, not read)
class PatchSet: public GroundMark {
public:
	PatchSet (const Base *_base, const std::vector<GroundArea> &a);
	DWORD MarkFlag () const override { return MESHGRP_PATCH; }
	int MarkType () const override { return GROUNDMARK_PATCH; }
};

#endif // !__BASEOBJ_H