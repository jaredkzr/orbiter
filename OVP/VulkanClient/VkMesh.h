// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Device mesh: GPU copy of an Orbiter mesh
// =======================================================================

#ifndef __VKMESH_H
#define __VKMESH_H

#include "VkContext.h"
#include "VkMath.h"
#include "OrbiterAPI.h"
#include "MaterialConfig.h"
#include <string>
#include <vector>

class VkTexture;
class TextureManager;

struct TexMaps;

class VkMesh {
public:
	struct Group {
		uint32_t firstIndex = 0;
		uint32_t nIndex = 0;
		int32_t vertexOffset = 0;
		uint32_t material = 0;  // index into materials (0 = default material)
		VkTexture *tex = nullptr;
		DWORD flags = 0;         // mesh group flags (see Orbiter mesh format)
		DWORD usrFlag = 0;
		bool transparent = false;
		// triangles drawn with another texture and material (material
		// configuration SIDE_TEXTURE): the last nSide indices of the group
		uint32_t nSide = 0;
		VkTexture *sideTex = nullptr;
		uint32_t sideMaterial = 0;
		float alphaTest = 0.0f;  // texture alpha below which fragments are discarded (foliage; 0: none)
		TexMaps *nightMaps = nullptr; // (a night texture, TexIdxEx: the texture's maps with it as emission, at night; owned)
	};

	/// Mesh group flags from the Orbiter mesh format
	// group user flags (UsrFlag, the FLAG entry of mesh files)
	static constexpr DWORD GRP_NOSHADOW = 0x1;
	static constexpr DWORD GRP_HIDDEN   = 0x2;
	static constexpr DWORD GRP_NOLIGHT  = 0x4;
	static constexpr DWORD GRP_ADDITIVE = 0x8;
	static constexpr DWORD GRP_GLASS    = 0x04000000; // a thick clear wall (with a transparent material): it closes up towards its outline
	static constexpr DWORD GRP_CABIN    = 0x08000000; // on any group: the mesh is a cabin's inside. Its displays and lamps follow the camera's
	                                                  // exposure, only cockpit lamps light it, and its vessel's cockpit lamps light nothing else
	static constexpr DWORD GRP_OUTSIDE  = 0x10000000; // not drawn for the camera in its vessel's own cockpit, nor in shadow maps; seen from outside
	static constexpr DWORD GRP_HEAT     = 0x20000000; // hot metal, its emission a black body's: shown glowing by day too (Scene::dayShow)
	/// a cabin's inside (GRP_CABIN on any of its groups)
	bool IsCabin () const { for (uint32_t g = 0; g < groups.size (); g++) if (groups[g].usrFlag & GRP_CABIN) return true; return false; }
	static constexpr DWORD GRP_RUNWAY   = MESHGRP_RUNWAY; // a base's runway with markings (runway.glsl)
	static constexpr DWORD GRP_PAD      = MESHGRP_PAD;    // a base's landing pad with markings (pad.glsl)
	static constexpr DWORD GRP_UNPAVED  = MESHGRP_UNPAVED; // a runway marked out on bare ground: its lines blended over the terrain
	static constexpr DWORD GRP_BUILDING = MESHGRP_BUILDING;  // a base's generic buildings (BaseBuildings: drawn by the client)
	static constexpr DWORD GRP_TRAIN    = MESHGRP_TRAIN;     // a base's trains (drawn and moved by the client)
	static constexpr DWORD GRP_NOCOLLIDE = MESHGRP_NOCOLLIDE; // detail, no collision (drawn)
	static constexpr DWORD GRP_COLLISION = MESHGRP_COLLISION; // a collision proxy (never drawn)
	static constexpr DWORD GRP_ROAD     = MESHGRP_ROAD;     // [basebuilder] a base's road (mark.glsl)
	static constexpr DWORD GRP_PATCH    = MESHGRP_PATCH;    // [basebuilder] the ground patch under a base's piece (mark.glsl)

	VkMesh (vkc::Context *ctx, TextureManager *texmgr, MESHHANDLE hMesh);

	/// A group of generated geometry (procedural meshes): vertices,
	/// triangles, texture (a reference is taken), material and shading
	struct Part {
		std::vector<NTVERTEX> vtx;
		std::vector<uint16_t> idx;
		VkTexture *tex = nullptr;
		MATERIAL mat{ {1, 1, 1, 1}, {1, 1, 1, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}, 0.0f };
		PBRParams pbr;
		float alphaTest = 0.0f;  // (see Group)
	};
	/// Mesh from generated geometry (no template mesh)
	VkMesh (vkc::Context *ctx, TextureManager *texmgr, const std::vector<Part> &parts);
	/// Such parts in buffers of their own, made on any thread: all that is left for the frame that
	/// shows them is a copy between buffers (look: the parts without their geometry; to be set until then)
	struct Upload {
		Upload (vkc::Context *ctx, std::vector<Part> &&parts);
		~Upload ();
		Upload (const Upload &) = delete;
		Upload &operator= (const Upload &) = delete;
		std::vector<Part> look;
	private:
		friend class VkMesh;
		vkc::Context *ctx;
		std::vector<Group> groups;
		std::vector<NTVERTEX> vtx;
		std::vector<uint16_t> idx;
		vkc::Buffer from[2], to[2]; // (vertices, indices)
		VkDeviceSize bytes[2] = { 0, 0 };
	};
	VkMesh (vkc::Context *ctx, TextureManager *texmgr, Upload &&up);
	/// Mesh of one material from geometry made elsewhere (on a thread): its groups, and buffers that
	/// hold it already, to copy from in this frame (taken; destroyed when the copies are done)
	struct Range { uint32_t firstIndex, nIndex; int32_t vertexOffset; };
	VkMesh (vkc::Context *ctx, TextureManager *texmgr, std::vector<NTVERTEX> &&vtx, std::vector<uint16_t> &&idx,
		const std::vector<Range> &groups, const MATERIAL &mat, vkc::Buffer vtxUpload, vkc::Buffer idxUpload);
	~VkMesh ();

	/// CPU copies of the geometry (Group: firstIndex, vertexOffset)
	const std::vector<NTVERTEX> &Vertices () const { return vtx; }
	const std::vector<uint16_t> &Indices () const { return idx; }
	uint32_t nGroup () const { return (uint32_t)groups.size(); }
	const Group &GetGroup (uint32_t i) const { return groups[i]; }
	const MATERIAL &Material (uint32_t i) const { return materials[i]; }
	const PBRParams &PBR (uint32_t i) const { return pbr[i]; }
	/// Apply material configuration for the mesh file the mesh was loaded from
	void ApplyMaterialConfig (const MaterialConfig &cfg, const std::string &meshName);
	VkBuffer VertexBuffer () const { return vbuf.buffer; }
	VkBuffer IndexBuffer () const { return ibuf.buffer; }
	MESHHANDLE Template () const { return hMesh; }
	/// ray tracing geometry id (RTNewGeometryId)
	uint64_t Id () const { return id; }
	/// incremented when vertices change
	uint32_t GeomVersion () const { return geomVersion; }
	uint32_t GroupVertexCount (uint32_t g) const;
	/// Distance along a ray (mesh frame) to its last intersection with the
	/// mesh within maxDist, 0 if none (where a ray from inside leaves it)
	double RayExit (const VECTOR3 &o, const VECTOR3 &d, double maxDist) const;
	/// Nearest intersection of a ray (mesh frame, |d| = 1) with the mesh
	/// within maxDist: distance t and the triangle's unit normal n
	bool RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n) const;
	/// whether RayHit can answer yet (a large mesh's hierarchy is made on a thread, begun here)
	bool HitsReady () const { return haveBvh || BuildBvh (); }
	/// the farthest a group's box, placed by xf, reaches from xf's frame's origin (at least its triangles' reach)
	double GroupReach (uint32_t g, const Mat4 &xf) const;
	/// the sphere about a group's box (its frame), false if it has no triangles
	bool GroupSphere (uint32_t g, VECTOR3 &c, double &r) const;
	/// whether none of a group is in a view (mv: group -> view space, z ahead; fx, fy: the projection's factors)
	bool GroupOutOfView (uint32_t g, const Mat4 &mv, double fx, double fy) const;
	/// whether a ray (the group's frame, any length of d) meets one group's triangles ahead of o
	bool GroupBlocks (uint32_t g, const VECTOR3 &o, const VECTOR3 &d) const;
	/// add user flags (add) to the groups with any of those in has (e.g. hide a base's flagged groups)
	void AddUserFlagWhere (DWORD has, DWORD add)
	{
		for (auto &g : groups) if (g.usrFlag & has) g.usrFlag |= add;
		haveBvh = false, bvhJob.reset ();
	}
	/// groups that were ever drawn with an animation transform (separate
	/// ray tracing instances)
	mutable std::vector<uint8_t> rtAnimated;
	/// (ray tracing, Scene::JoinRT) whether each group was drawn in the last
	/// frame, the frames drawn so far, those since the vertices last changed
	mutable std::vector<uint8_t> rtShown;
	mutable uint32_t rtFrames = 0, rtSteady = 0, rtVersion = 0;


	/// Triangles of a group not drawn (parts broken off a vessel): mask has
	/// one entry per triangle of the template's group (1: hidden); null
	/// shows them all again
	void SetHiddenTriangles (uint32_t grp, const uint8_t *mask);
	/// [parts] Drawn with a mirroring transform: every triangle's corners in
	/// the other order, so that its outside faces out (front faces are
	/// clockwise) once mirrored
	void SetMirrored (bool on);
	bool Mirrored () const { return mirrored; }

	bool SetTexture (DWORD texidx, VkTexture *tex);
	int GetGroupData (DWORD grp, GROUPREQUESTSPEC *grs) const;
	int EditGroup (DWORD grp, GROUPEDITSPEC *ges);
	/// Record the vertex edits made between frames (EditGroup from the core's
	/// step: a virtual cockpit's displays), at the start of the frame
	static void FlushEdits ();
	int SetMaterial (DWORD matidx, const MATERIAL *mat);
	int GetMaterial (DWORD matidx, MATERIAL *mat) const;

private:
	vkc::Context *ctx;
	TextureManager *texmgr;
	MESHHANDLE hMesh;
	uint64_t id;
	uint32_t geomVersion = 0;
	vkc::Buffer vbuf, ibuf;
	// (vertices edited between frames, not yet uploaded: recording then
	// would wait for the next frame's slot; FlushEdits)
	uint32_t editMin = UINT32_MAX, editMax = 0;
	std::vector<Group> groups;
	std::vector<MATERIAL> materials; // [0] = default material, [i+1] = mesh material i, then side materials
	size_t nTemplateMtrl = 0;        // default and mesh materials
	std::vector<PBRParams> pbr;      // shading parameters, same indexing
	std::vector<VkTexture*> textures; // mesh texture list (mesh texture index order)
	std::vector<DWORD> groupTexIdx;  // per group: index into textures, or -1
	std::vector<DWORD> groupMtrlIdx; // per group: material index of the template
	std::vector<NTVERTEX> vtx;       // CPU copies of the geometry, for group queries and edits
	// triangle hierarchy for RayHit (built when first needed; static geometry)
	struct BvhNode { float lo[3], hi[3]; uint32_t first, count; }; // count 0: children at first, first + 1
	struct BvhTri { float v[3][3]; };
	struct Bvh {
		std::vector<BvhNode> node;
		std::vector<BvhTri> tri;
		void Build ();                               // (node, of tri)
	};
	mutable Bvh bvh;
	mutable bool haveBvh = false;
	mutable std::shared_ptr<std::future<Bvh>> bvhJob; // (being made on a thread: no hits until it is)
	struct GroupBox { float lo[3], hi[3]; };
	mutable std::vector<GroupBox> boxes;           // the groups' bounds for GroupBlocks, as of boxVersion
	mutable uint32_t boxVersion = 0;
	void UpdateBoxes () const;
	bool BuildBvh () const;                        // (false: being made)
	std::vector<uint16_t> idx;
	std::vector<uint16_t> idx0;                    // (the indices before triangles were hidden)
	bool mirrored = false;                         // [parts] (SetMirrored)
	std::vector<std::vector<uint32_t>> triOrder;   // per group: the template's triangle at each position (if reordered)
	std::vector<VkTexture*> cfgTextures; // textures loaded for the material configuration
};

#endif // !__VKMESH_H
