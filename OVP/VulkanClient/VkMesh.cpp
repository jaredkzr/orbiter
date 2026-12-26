// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "VkMesh.h"
#include "VkTexture.h"
#include "RayTracing.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr DWORD SPEC_NONE = (DWORD)-1; // "no texture" / "default material" index

	bool IsTransparent (const MATERIAL &m, const VkMesh::Group &g)
	{
		return m.diffuse.a < 0.999f || (g.usrFlag & VkMesh::GRP_ADDITIVE);
	}
}

VkMesh::VkMesh (vkc::Context *c, TextureManager *tm, MESHHANDLE h)
	: ctx(c), texmgr(tm), hMesh(h), id(RTNewGeometryId ())
{
	// materials: slot 0 is the default (white, unlit by specular)
	MATERIAL def{};
	def.diffuse = { 1, 1, 1, 1 };
	def.ambient = { 1, 1, 1, 1 };
	materials.push_back (def);
	DWORD nMtrl = oapiMeshMaterialCount (hMesh);
	for (DWORD i = 0; i < nMtrl; i++) {
		MATERIAL *m = oapiMeshMaterial (hMesh, i);
		materials.push_back (m ? *m : def);
	}

	for (auto &m : materials) pbr.push_back (PBRParams::FromMaterial (m));
	nTemplateMtrl = materials.size();

	// textures are owned by the mesh template; keep references while we use them
	DWORD nTex = oapiMeshTextureCount (hMesh);
	for (DWORD i = 0; i < nTex; i++) {
		VkTexture *tex = (VkTexture*)oapiGetTextureHandle (hMesh, i + 1);
		texmgr->AddRef (tex);
		textures.push_back (tex);
	}

	// geometry: all groups in one vertex and one index buffer
	DWORD nGrp = oapiMeshGroupCount (hMesh);
	size_t nv = 0, ni = 0; // (room for all at once: the Delta-glider V's 300000 corners were moved again and again)
	for (DWORD i = 0; i < nGrp; i++)
		if (MESHGROUP *mg = oapiMeshGroup (hMesh, i)) nv += mg->nVtx, ni += mg->nIdx;
	vtx.reserve (nv), idx.reserve (ni), groups.reserve (nGrp);
	for (DWORD i = 0; i < nGrp; i++) {
		MESHGROUP *mg = oapiMeshGroup (hMesh, i);
		Group g;
		if (mg) {
			g.firstIndex = (uint32_t)idx.size();
			g.nIndex = mg->nIdx;
			g.vertexOffset = (int32_t)vtx.size();
			g.material = (mg->MtrlIdx == SPEC_NONE || mg->MtrlIdx + 1 >= materials.size()) ? 0 : mg->MtrlIdx + 1;
			g.flags = mg->Flags;
			g.usrFlag = mg->UsrFlag;
			if (g.usrFlag & GRP_COLLISION) g.usrFlag |= GRP_HIDDEN; // (a collision proxy: never drawn)
			DWORD ti = (mg->TexIdx == SPEC_NONE || mg->TexIdx >= textures.size()) ? SPEC_NONE : mg->TexIdx;
			groupTexIdx.push_back (ti);
			groupMtrlIdx.push_back (mg->MtrlIdx);
			g.tex = (ti == SPEC_NONE ? nullptr : textures[ti]);
			// (a night texture: lit at night only - bases' legacy "<name>_n" textures)
			if (MESHGROUPEX *mx = oapiMeshGroupEx (hMesh, i))
				if (mx->TexIdxEx[0] < textures.size() && textures[mx->TexIdxEx[0]])
					g.nightMaps = texmgr->MakeNightMaps (g.tex, textures[mx->TexIdxEx[0]]);
			g.transparent = IsTransparent (materials[g.material], g);
			vtx.insert (vtx.end(), mg->Vtx, mg->Vtx + mg->nVtx);
			idx.insert (idx.end(), mg->Idx, mg->Idx + mg->nIdx);
		} else {
			groupTexIdx.push_back (SPEC_NONE);
			groupMtrlIdx.push_back (SPEC_NONE);
		}
		groups.push_back (g);
	}
	// (ray traced reflections read the geometry too)
	VkBufferUsageFlags rt = ctx->rayTracing ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
		VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0;
	if (!vtx.empty())
		vbuf = ctx->CreateDeviceBuffer (vtx.data(), vtx.size() * sizeof(NTVERTEX), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rt);
	if (!idx.empty()) { // (padded to whole 32-bit words: the shaders read pairs of indices)
		std::vector<uint16_t> pad (idx.begin(), idx.end());
		if (pad.size() & 1) pad.push_back (0);
		ibuf = ctx->CreateDeviceBuffer (pad.data(), pad.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | rt);
	}
}

VkMesh::Upload::Upload (vkc::Context *c, std::vector<Part> &&parts)
	: look(std::move (parts)), ctx(c)
{
	size_t nv = 0, ni = 0;
	for (const Part &p : look) nv += p.vtx.size(), ni += p.idx.size();
	vtx.reserve (nv), idx.reserve (ni + 1);
	for (Part &p : look) {
		Group g;
		g.firstIndex = (uint32_t)idx.size();
		g.nIndex = (uint32_t)p.idx.size();
		g.vertexOffset = (int32_t)vtx.size();
		groups.push_back (g);
		vtx.insert (vtx.end(), p.vtx.begin(), p.vtx.end());
		idx.insert (idx.end(), p.idx.begin(), p.idx.end());
		p.vtx = {}, p.idx = {};
	}
	const bool odd = idx.size() & 1; // (padded to whole 32-bit words: the shaders read pairs of indices)
	if (odd) idx.push_back (0);
	const void *data[2] = { vtx.data(), idx.data() };
	bytes[0] = vtx.size() * sizeof(NTVERTEX), bytes[1] = idx.size() * sizeof(uint16_t);
	const VkBufferUsageFlags rt = VK_BUFFER_USAGE_TRANSFER_DST_BIT | (ctx->rayTracing ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
		VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0);
	for (int i = 0; i < 2; i++) {
		if (!bytes[i]) continue;
		from[i] = ctx->CreateBuffer (bytes[i], VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
		memcpy (from[i].mapped, data[i], bytes[i]);
		to[i] = ctx->CreateBuffer (bytes[i], rt | (i ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : VK_BUFFER_USAGE_VERTEX_BUFFER_BIT), false);
	}
	if (odd) idx.pop_back ();
}

VkMesh::Upload::~Upload ()
{
	for (vkc::Buffer *b : { &from[0], &from[1], &to[0], &to[1] }) // (not taken: no frame ever used them)
		if (b->buffer) ctx->DestroyBuffer (*b);
}

VkMesh::VkMesh (vkc::Context *c, TextureManager *tm, const std::vector<Part> &parts)
	: VkMesh(c, tm, Upload (c, std::vector<Part> (parts)))
{
}

VkMesh::VkMesh (vkc::Context *c, TextureManager *tm, Upload &&up)
	: ctx(c), texmgr(tm), hMesh(nullptr), id(RTNewGeometryId ()), groups(std::move (up.groups)), vtx(std::move (up.vtx)), idx(std::move (up.idx))
{
	MATERIAL def{};
	def.diffuse = { 1, 1, 1, 1 };
	def.ambient = { 1, 1, 1, 1 };
	materials.push_back (def);
	pbr.push_back (PBRParams::FromMaterial (def));
	for (size_t i = 0; i < groups.size(); i++) {
		Group &g = groups[i];
		const Part &p = up.look[i];
		g.material = (uint32_t)materials.size();
		materials.push_back (p.mat);
		pbr.push_back (p.pbr);
		if (p.tex) {
			texmgr->AddRef (p.tex);
			textures.push_back (p.tex);
			groupTexIdx.push_back ((DWORD)textures.size() - 1);
		} else groupTexIdx.push_back (SPEC_NONE);
		groupMtrlIdx.push_back (SPEC_NONE);
		g.tex = p.tex;
		g.alphaTest = p.alphaTest;
		g.transparent = IsTransparent (p.mat, g);
	}
	nTemplateMtrl = materials.size();
	// (made in the midst of a flight - a crash's pieces -: no wait for the queue)
	for (int i = 0; i < 2; i++) {
		if (!up.bytes[i]) continue;
		ctx->CopyInFrame (up.from[i].buffer, 0, up.to[i].buffer, 0, up.bytes[i]);
		vkc::Context *cx = ctx;
		vkc::Buffer b = up.from[i];
		ctx->DeferDestroy ([cx, b] () mutable { cx->DestroyBuffer (b); });
		(i ? ibuf : vbuf) = up.to[i];
		up.from[i] = up.to[i] = vkc::Buffer ();
	}
}

VkMesh::VkMesh (vkc::Context *c, TextureManager *tm, std::vector<NTVERTEX> &&v, std::vector<uint16_t> &&ix,
	const std::vector<Range> &ranges, const MATERIAL &mat, vkc::Buffer vtxUpload, vkc::Buffer idxUpload)
	: ctx(c), texmgr(tm), hMesh(nullptr), id(RTNewGeometryId ()), vtx(std::move (v)), idx(std::move (ix))
{
	MATERIAL def{};
	def.diffuse = { 1, 1, 1, 1 };
	def.ambient = { 1, 1, 1, 1 };
	materials.push_back (def);
	pbr.push_back (PBRParams::FromMaterial (def));
	materials.push_back (mat);
	pbr.push_back (PBRParams ());
	for (const Range &r : ranges) {
		Group g;
		g.firstIndex = r.firstIndex, g.nIndex = r.nIndex, g.vertexOffset = r.vertexOffset;
		g.material = 1;
		g.tex = nullptr;
		g.transparent = IsTransparent (mat, g);
		groupTexIdx.push_back (SPEC_NONE), groupMtrlIdx.push_back (SPEC_NONE);
		groups.push_back (g);
	}
	nTemplateMtrl = materials.size();
	VkBufferUsageFlags rt = VK_BUFFER_USAGE_TRANSFER_DST_BIT | (ctx->rayTracing ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
		VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0);
	auto take = [&] (vkc::Buffer up, VkDeviceSize size, VkBufferUsageFlags usage) {
		vkc::Buffer b = ctx->CreateBuffer (size, usage | rt, false);
		ctx->CopyInFrame (up.buffer, 0, b.buffer, 0, size);
		vkc::Context *cx = ctx;
		ctx->DeferDestroy ([cx, up] () mutable { cx->DestroyBuffer (up); });
		return b;
	};
	vbuf = take (vtxUpload, vtx.size() * sizeof(NTVERTEX), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
	ibuf = take (idxUpload, idx.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
}

namespace {
	std::vector<VkMesh*> editedMeshes; // (meshes with vertex edits made between frames)
}

void VkMesh::FlushEdits ()
{
	for (VkMesh *m : editedMeshes) {
		if (m->vbuf.buffer && m->editMin <= m->editMax)
			m->ctx->UpdateBuffer (m->vbuf.buffer, m->editMin * sizeof(NTVERTEX), m->vtx.data() + m->editMin,
				(m->editMax - m->editMin + 1) * sizeof(NTVERTEX));
		m->editMin = UINT32_MAX, m->editMax = 0;
	}
	editedMeshes.clear ();
}

VkMesh::~VkMesh ()
{
	if (editMin <= editMax) editedMeshes.erase (std::remove (editedMeshes.begin(), editedMeshes.end(), this), editedMeshes.end());
	RTForgetGeometry (id);
	for (auto tex : textures) texmgr->Release (tex);
	for (auto tex : cfgTextures) texmgr->Release (tex);
	vkc::Context *c = ctx;
	vkc::Buffer vb = vbuf, ib = ibuf;
	std::vector<TexMaps*> nm;
	for (auto &g : groups) if (g.nightMaps) nm.push_back (g.nightMaps);
	TextureManager *tm = texmgr;
	ctx->DeferDestroy ([c, vb, ib, nm, tm]() mutable {
		c->DestroyBuffer (vb);
		c->DestroyBuffer (ib);
		for (TexMaps *m : nm) tm->FreeGroupMaps (m);
	});
}

bool VkMesh::SetTexture (DWORD texidx, VkTexture *tex)
{
	// texidx is 1-based, as in oapiGetTextureHandle
	if (!texidx || texidx > textures.size()) return false;
	DWORD i = texidx - 1;
	texmgr->AddRef (tex);
	texmgr->Release (textures[i]);
	textures[i] = tex;
	for (size_t g = 0; g < groups.size(); g++)
		if (groupTexIdx[g] == i) groups[g].tex = tex;
	return true;
}

void VkMesh::ApplyMaterialConfig (const MaterialConfig &cfg, const std::string &meshName)
{
	int n = 0;
	size_t nMat = pbr.size();
	for (size_t i = 1; i < nMat; i++)
		if (cfg.Apply (meshName, (int)i - 1, pbr[i])) n++;
	if (n) oapiWriteLogV ("VulkanClient: material configuration applied to %d materials of %s", n, meshName.c_str());

	// texture replacements
	for (size_t i = 1; i < nMat; i++) {
		MaterialTextures t;
		if (!cfg.Textures (meshName, (int)i - 1, pbr[i], t)) continue;
		auto load = [&](const std::string &fn) -> VkTexture* {
			VkTexture *tex = texmgr->Load (fn.c_str());
			if (tex) cfgTextures.push_back (tex);
			else oapiWriteLogV ("VulkanClient: texture %s of the material configuration of %s not found", fn.c_str(), meshName.c_str());
			return tex;
		};
		VkTexture *tex = t.texture.empty() ? nullptr : load (t.texture);
		VkTexture *sideTex = t.sideTexture.empty() ? nullptr : load (t.sideTexture);
		uint32_t sideMat = 0;
		if (sideTex) { // a material slot for the side
			sideMat = (uint32_t)materials.size();
			materials.push_back (materials[i]);
			pbr.push_back (t.sidePBR);
		}
		for (Group &g : groups) {
			if (g.material != i) continue;
			if (tex) g.tex = tex;
			if (!sideTex || g.nIndex < 3) continue;
			// triangles facing the direction (by their vertex normals) to the end
			std::vector<uint16_t> front, side;
			std::vector<uint32_t> frontTri, sideTri; // (template triangle order)
			for (uint32_t k = 0; k + 2 < g.nIndex; k += 3) {
				const uint16_t *tri = &idx[g.firstIndex + k];
				float d = 0.0f;
				for (int j = 0; j < 3; j++) {
					const NTVERTEX &v = vtx[g.vertexOffset + tri[j]];
					d += v.nx * t.sideDir[0] + v.ny * t.sideDir[1] + v.nz * t.sideDir[2];
				}
				(d > 0.0f ? side : front).insert ((d > 0.0f ? side : front).end(), tri, tri + 3);
				(d > 0.0f ? sideTri : frontTri).push_back (k / 3);
			}
			if (side.empty()) continue;
			size_t gi = &g - groups.data();
			if (triOrder.size() < groups.size()) triOrder.resize (groups.size());
			triOrder[gi] = frontTri;
			triOrder[gi].insert (triOrder[gi].end(), sideTri.begin(), sideTri.end());
			std::copy (front.begin(), front.end(), idx.begin() + g.firstIndex);
			std::copy (side.begin(), side.end(), idx.begin() + g.firstIndex + front.size());
			if (ibuf.buffer)
				ctx->UpdateBuffer (ibuf.buffer, g.firstIndex * sizeof(uint16_t), idx.data() + g.firstIndex, (front.size() + side.size()) * sizeof(uint16_t));
			g.nSide = (uint32_t)side.size();
			geomVersion++;
			g.sideTex = sideTex;
			g.sideMaterial = sideMat;
		}
	}
}

int VkMesh::SetMaterial (DWORD matidx, const MATERIAL *mat)
{
	if (matidx + 1 >= nTemplateMtrl) return 4;
	materials[matidx + 1] = *mat;
	pbr[matidx + 1] = PBRParams::FromMaterial (*mat);
	for (auto &g : groups)
		if (g.material == matidx + 1) g.transparent = IsTransparent (materials[g.material], g);
	return 0;
}

int VkMesh::GetMaterial (DWORD matidx, MATERIAL *mat) const
{
	if (matidx + 1 >= nTemplateMtrl) return 4;
	*mat = materials[matidx + 1];
	return 0;
}

uint32_t VkMesh::GroupVertexCount (uint32_t g) const
{
	if (g >= groups.size()) return 0;
	int32_t end = g + 1 < groups.size() ? groups[g + 1].vertexOffset : (int32_t)vtx.size();
	return (uint32_t)std::max (0, end - groups[g].vertexOffset);
}

double VkMesh::RayExit (const VECTOR3 &o, const VECTOR3 &d, double maxDist) const
{
	double last = 0.0;
	for (size_t gi = 0; gi < groups.size(); gi++) {
		const Group &g = groups[gi];
		if (g.usrFlag & GRP_HIDDEN) continue;
		for (uint32_t k = 0; k + 2 < g.nIndex; k += 3) {
			VECTOR3 p[3];
			for (int j = 0; j < 3; j++) {
				const NTVERTEX &v = vtx[g.vertexOffset + idx[g.firstIndex + k + j]];
				p[j] = _V(v.x, v.y, v.z);
			}
			// Moeller-Trumbore
			VECTOR3 e1 = p[1] - p[0], e2 = p[2] - p[0];
			VECTOR3 h = crossp (d, e2);
			double a = dotp (e1, h);
			if (fabs (a) < 1e-12) continue;
			double f = 1.0 / a;
			VECTOR3 s = o - p[0];
			double u = f * dotp (s, h);
			if (u < 0.0 || u > 1.0) continue;
			VECTOR3 q = crossp (s, e1);
			double v = f * dotp (d, q);
			if (v < 0.0 || u + v > 1.0) continue;
			double t = f * dotp (e2, q);
			if (t > 0.0 && t < maxDist) last = std::max (last, t);
		}
	}
	return last;
}

bool VkMesh::BuildBvh () const
{
	if (!bvhJob) {
		Bvh b;
		for (const Group &g : groups) {
			if (g.usrFlag & GRP_HIDDEN) continue;
			for (uint32_t k = 0; k + 2 < g.nIndex; k += 3) {
				BvhTri t;
				for (int j = 0; j < 3; j++) {
					const NTVERTEX &v = vtx[g.vertexOffset + idx[g.firstIndex + k + j]];
					t.v[j][0] = v.x, t.v[j][1] = v.y, t.v[j][2] = v.z;
				}
				b.tri.push_back (t);
			}
		}
		if (b.tri.size () < 2000 || vkc::FixedFrames ()) {
			b.Build ();
			bvh = std::move (b);
			return haveBvh = true;
		}
		// (a base's meshes: 10 ms in the first frame its ground is asked for)
		bvhJob = std::make_shared<std::future<Bvh>> (std::async (std::launch::async, [b = std::move (b)] () mutable { b.Build (); return std::move (b); }));
	}
	if (bvhJob->wait_for (std::chrono::seconds (0)) != std::future_status::ready) return false;
	bvh = bvhJob->get ();
	bvhJob.reset ();
	return haveBvh = true;
}

void VkMesh::Bvh::Build ()
{
	node.clear ();
	if (tri.empty()) return;
	// top-down, split at the median of the longest axis of the centroids
	struct Item { uint32_t node, first, count; };
	std::vector<Item> stack{ { 0, 0, (uint32_t)tri.size() } };
	node.push_back ({});
	auto centre = [this](uint32_t i, int ax) { const BvhTri &t = tri[i]; return t.v[0][ax] + t.v[1][ax] + t.v[2][ax]; };
	while (!stack.empty()) {
		Item it = stack.back();
		stack.pop_back ();
		BvhNode &n = node[it.node];
		for (int ax = 0; ax < 3; ax++) n.lo[ax] = 1e30f, n.hi[ax] = -1e30f;
		float clo[3] = { 1e30f, 1e30f, 1e30f }, chi[3] = { -1e30f, -1e30f, -1e30f };
		for (uint32_t i = it.first; i < it.first + it.count; i++)
			for (int ax = 0; ax < 3; ax++) {
				for (int j = 0; j < 3; j++)
					n.lo[ax] = std::min (n.lo[ax], tri[i].v[j][ax]), n.hi[ax] = std::max (n.hi[ax], tri[i].v[j][ax]);
				float c = centre (i, ax);
				clo[ax] = std::min (clo[ax], c), chi[ax] = std::max (chi[ax], c);
			}
		if (it.count <= 8) { n.first = it.first, n.count = it.count; continue; }
		int ax = 0;
		for (int k = 1; k < 3; k++) if (chi[k] - clo[k] > chi[ax] - clo[ax]) ax = k;
		uint32_t mid = it.first + it.count / 2;
		std::nth_element (tri.begin() + it.first, tri.begin() + mid, tri.begin() + it.first + it.count,
			[&](const BvhTri &a, const BvhTri &b) {
				return a.v[0][ax] + a.v[1][ax] + a.v[2][ax] < b.v[0][ax] + b.v[1][ax] + b.v[2][ax];
			});
		uint32_t child = (uint32_t)node.size();
		node[it.node].first = child, node[it.node].count = 0;
		node.push_back ({});
		node.push_back ({});
		stack.push_back ({ child, it.first, mid - it.first });
		stack.push_back ({ child + 1, mid, it.first + it.count - mid });
	}
}

void VkMesh::UpdateBoxes () const
{
	if (boxes.size() == groups.size() && boxVersion == geomVersion) return;
	boxes.assign (groups.size(), { { 1e30f, 1e30f, 1e30f }, { -1e30f, -1e30f, -1e30f } });
	for (size_t i = 0; i < groups.size(); i++)
		for (uint32_t k = 0; k < groups[i].nIndex; k++) {
			const NTVERTEX &v = vtx[groups[i].vertexOffset + idx[groups[i].firstIndex + k]];
			const float p[3] = { v.x, v.y, v.z };
			for (int a = 0; a < 3; a++) boxes[i].lo[a] = std::min (boxes[i].lo[a], p[a]), boxes[i].hi[a] = std::max (boxes[i].hi[a], p[a]);
		}
	boxVersion = geomVersion;
}

double VkMesh::GroupReach (uint32_t g, const Mat4 &xf) const
{
	UpdateBoxes ();
	const GroupBox &b = boxes[g];
	if (b.lo[0] > b.hi[0]) return 0.0; // (no triangles)
	double r = 0.0;
	for (int c = 0; c < 8; c++)
		r = std::max (r, length (xf.TransformPoint (_V(c & 1 ? b.hi[0] : b.lo[0], c & 2 ? b.hi[1] : b.lo[1], c & 4 ? b.hi[2] : b.lo[2]))));
	return r;
}

bool VkMesh::GroupSphere (uint32_t g, VECTOR3 &c, double &r) const
{
	UpdateBoxes ();
	const GroupBox &b = boxes[g];
	if (b.lo[0] > b.hi[0]) return false;
	c = _V(0.5 * ((double)b.lo[0] + b.hi[0]), 0.5 * ((double)b.lo[1] + b.hi[1]), 0.5 * ((double)b.lo[2] + b.hi[2]));
	r = length (_V(b.hi[0] - c.x, b.hi[1] - c.y, b.hi[2] - c.z));
	return true;
}

bool VkMesh::GroupOutOfView (uint32_t g, const Mat4 &mv, double fx, double fy) const
{
	UpdateBoxes ();
	const GroupBox &b = boxes[g];
	if (b.lo[0] > b.hi[0]) return true; // (no triangles)
	double c[3], e[3], v[3], ax[3][3]; // the box's centre and half axes in view space
	for (int a = 0; a < 3; a++) c[a] = 0.5 * ((double)b.lo[a] + b.hi[a]), e[a] = 0.5 * ((double)b.hi[a] - b.lo[a]) + 1e-3;
	for (int r = 0; r < 3; r++) {
		v[r] = mv.m[12 + r];
		for (int a = 0; a < 3; a++) v[r] += mv.m[4 * a + r] * c[a], ax[a][r] = mv.m[4 * a + r] * e[a];
	}
	// beyond a side of the view (a little wider: the projection's jitter), or behind it
	const double SLACK = 1.01, side[5][3] = { { fx, 0, -SLACK }, { -fx, 0, -SLACK }, { 0, fy, -SLACK }, { 0, -fy, -SLACK }, { 0, 0, -1 } };
	for (auto &n : side) {
		double d = n[0] * v[0] + n[1] * v[1] + n[2] * v[2];
		for (auto &x : ax) d -= fabs (n[0] * x[0] + n[1] * x[1] + n[2] * x[2]);
		if (d > 0.0) return true;
	}
	return false;
}

bool VkMesh::GroupBlocks (uint32_t g, const VECTOR3 &o, const VECTOR3 &d) const
{
	UpdateBoxes ();
	double t0 = 0.0, t1 = 1e30;
	for (int a = 0; a < 3; a++) {
		const double oa = (&o.x)[a], da = (&d.x)[a], lo = boxes[g].lo[a] - 1e-4, hi = boxes[g].hi[a] + 1e-4;
		if (fabs (da) < 1e-12) { if (oa < lo || oa > hi) return false; continue; }
		const double ta = (lo - oa) / da, tb = (hi - oa) / da;
		t0 = std::max (t0, std::min (ta, tb)), t1 = std::min (t1, std::max (ta, tb));
		if (t0 > t1) return false;
	}
	const Group &grp = groups[g];
	auto at = [&](uint32_t k) { const NTVERTEX &v = vtx[grp.vertexOffset + idx[grp.firstIndex + k]]; return _V(v.x, v.y, v.z); };
	for (uint32_t k = 0; k + 2 < grp.nIndex; k += 3) { // (Moeller-Trumbore, both sides)
		const VECTOR3 p0 = at (k), e1 = at (k + 1) - p0, e2 = at (k + 2) - p0, h = crossp (d, e2);
		const double a = dotp (e1, h);
		if (fabs (a) < 1e-14) continue;
		const VECTOR3 s = o - p0;
		const double u = dotp (s, h) / a;
		if (u < 0.0 || u > 1.0) continue;
		const VECTOR3 q = crossp (s, e1);
		const double v = dotp (d, q) / a;
		if (v >= 0.0 && u + v <= 1.0 && dotp (e2, q) / a > 0.0) return true;
	}
	return false;
}

bool VkMesh::RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n) const
{
	if ((!haveBvh && !BuildBvh ()) || bvh.node.empty()) return false;
	double inv[3];
	for (int k = 0; k < 3; k++) {
		double dk = (&d.x)[k];
		inv[k] = fabs (dk) > 1e-12 ? 1.0 / dk : (dk < 0.0 ? -1e12 : 1e12);
	}
	auto boxHit = [&](const BvhNode &b, double tMax) {
		double t0 = 0.0, t1 = tMax;
		for (int k = 0; k < 3; k++) {
			double ok = (&o.x)[k];
			double ta = (b.lo[k] - ok) * inv[k], tb = (b.hi[k] - ok) * inv[k];
			if (ta > tb) std::swap (ta, tb);
			t0 = std::max (t0, ta), t1 = std::min (t1, tb);
			if (t0 > t1) return false;
		}
		return true;
	};
	bool found = false;
	t = maxDist;
	uint32_t stack[64];
	int sp = 0;
	stack[sp++] = 0;
	while (sp) {
		const BvhNode &b = bvh.node[stack[--sp]];
		if (!boxHit (b, t)) continue;
		if (b.count == 0) {
			if (sp + 2 <= 64) stack[sp++] = b.first, stack[sp++] = b.first + 1;
			continue;
		}
		for (uint32_t i = b.first; i < b.first + b.count; i++) {
			const BvhTri &tr = bvh.tri[i];
			VECTOR3 p0 = _V(tr.v[0][0], tr.v[0][1], tr.v[0][2]);
			VECTOR3 e1 = _V(tr.v[1][0], tr.v[1][1], tr.v[1][2]) - p0, e2 = _V(tr.v[2][0], tr.v[2][1], tr.v[2][2]) - p0;
			// Moeller-Trumbore
			VECTOR3 h = crossp (d, e2);
			double a = dotp (e1, h);
			if (fabs (a) < 1e-12) continue;
			double f = 1.0 / a;
			VECTOR3 s = o - p0;
			double u = f * dotp (s, h);
			if (u < 0.0 || u > 1.0) continue;
			VECTOR3 q = crossp (s, e1);
			double v = f * dotp (d, q);
			if (v < 0.0 || u + v > 1.0) continue;
			double tt = f * dotp (e2, q);
			if (tt > 0.0 && tt < t) {
				t = tt;
				n = unit (crossp (e1, e2));
				found = true;
			}
		}
	}
	return found;
}

int VkMesh::GetGroupData (DWORD grp, GROUPREQUESTSPEC *grs) const
{
	if (grp >= groups.size()) return 1;
	const Group &g = groups[grp];
	DWORD nv = (grp + 1 < groups.size() ? groups[grp+1].vertexOffset : (int32_t)vtx.size()) - g.vertexOffset;
	int res = 0;
	if (grs->nVtx && grs->Vtx) {
		for (DWORD i = 0; i < grs->nVtx; i++) {
			DWORD vi = grs->VtxPerm ? grs->VtxPerm[i] : i;
			if (vi < nv) grs->Vtx[i] = vtx[g.vertexOffset + vi];
			else res = 1;
		}
	}
	if (grs->nIdx && grs->Idx) {
		for (DWORD i = 0; i < grs->nIdx; i++) {
			DWORD ii = grs->IdxPerm ? grs->IdxPerm[i] : i;
			if (ii < g.nIndex) grs->Idx[i] = idx[g.firstIndex + ii];
			else res = 1;
		}
	}
	grs->MtrlIdx = groupMtrlIdx[grp];
	grs->TexIdx = groupTexIdx[grp];
	return res;
}

void VkMesh::SetHiddenTriangles (uint32_t grp, const uint8_t *mask)
{
	if (grp >= groups.size()) return;
	const Group &g = groups[grp];
	if (g.nIndex < 3) return;
	if (idx0.empty()) {
		if (!mask) return;
		idx0 = idx;
	}
	const std::vector<uint32_t> *order = grp < triOrder.size() && !triOrder[grp].empty() ? &triOrder[grp] : nullptr;
	bool changed = false;
	for (uint32_t k = 0; k + 2 < g.nIndex; k += 3) {
		uint32_t tri = order ? (*order)[k / 3] : k / 3;
		const uint16_t *src = &idx0[g.firstIndex + k];
		uint16_t *dst = &idx[g.firstIndex + k];
		bool hide = mask && mask[tri] == 1;
		for (int j = 0; j < 3; j++) {
			uint16_t v = hide ? src[0] : src[j]; // (hidden: a degenerate triangle)
			if (dst[j] != v) dst[j] = v, changed = true;
		}
	}
	if (!changed) return;
	geomVersion++;
	if (ibuf.buffer)
		ctx->UpdateBuffer (ibuf.buffer, g.firstIndex * sizeof(uint16_t), idx.data() + g.firstIndex, g.nIndex * sizeof(uint16_t));
}

void VkMesh::SetMirrored (bool on)
{
	if (on == mirrored) return;
	mirrored = on;
	for (std::vector<uint16_t> *v : { &idx, &idx0 })
		if (!v->empty())
			for (const Group &g : groups)
				for (uint32_t k = g.firstIndex; k + 2 < g.firstIndex + g.nIndex && k + 2 < v->size(); k += 3)
					std::swap ((*v)[k + 1], (*v)[k + 2]);
	haveBvh = false, bvhJob.reset ();
	geomVersion++;
	if (ibuf.buffer && !idx.empty())
		ctx->UpdateBuffer (ibuf.buffer, 0, idx.data(), idx.size() * sizeof(uint16_t));
}

int VkMesh::EditGroup (DWORD grp, GROUPEDITSPEC *ges)
{
	if (grp >= groups.size()) return 1;
	Group &g = groups[grp];
	DWORD flag = ges->flags;
	if (flag & GRPEDIT_SETUSERFLAG)      g.usrFlag = ges->UsrFlag;
	else if (flag & GRPEDIT_ADDUSERFLAG) g.usrFlag |= ges->UsrFlag;
	else if (flag & GRPEDIT_DELUSERFLAG) g.usrFlag &= ~ges->UsrFlag;

	if ((flag & GRPEDIT_VTXMOD) && ges->Vtx) {
		DWORD nv = (grp + 1 < groups.size() ? groups[grp+1].vertexOffset : (int32_t)vtx.size()) - g.vertexOffset;
		NTVERTEX *gv = vtx.data() + g.vertexOffset;
		DWORD vmin = nv, vmax = 0;
		for (DWORD i = 0; i < ges->nVtx; i++) {
			DWORD vi = ges->vIdx ? ges->vIdx[i] : i;
			if (vi >= nv) continue;
			NTVERTEX &v = gv[vi];
			const NTVERTEX &s = ges->Vtx[i];
			if (flag & GRPEDIT_VTXCRDX) v.x = s.x;   else if (flag & GRPEDIT_VTXCRDADDX) v.x += s.x;
			if (flag & GRPEDIT_VTXCRDY) v.y = s.y;   else if (flag & GRPEDIT_VTXCRDADDY) v.y += s.y;
			if (flag & GRPEDIT_VTXCRDZ) v.z = s.z;   else if (flag & GRPEDIT_VTXCRDADDZ) v.z += s.z;
			if (flag & GRPEDIT_VTXNMLX) v.nx = s.nx; else if (flag & GRPEDIT_VTXNMLADDX) v.nx += s.nx;
			if (flag & GRPEDIT_VTXNMLY) v.ny = s.ny; else if (flag & GRPEDIT_VTXNMLADDY) v.ny += s.ny;
			if (flag & GRPEDIT_VTXNMLZ) v.nz = s.nz; else if (flag & GRPEDIT_VTXNMLADDZ) v.nz += s.nz;
			if (flag & GRPEDIT_VTXTEXU) v.tu = s.tu; else if (flag & GRPEDIT_VTXTEXADDU) v.tu += s.tu;
			if (flag & GRPEDIT_VTXTEXV) v.tv = s.tv; else if (flag & GRPEDIT_VTXTEXADDV) v.tv += s.tv;
			vmin = std::min (vmin, vi);
			vmax = std::max (vmax, vi);
		}
		if (vmin <= vmax) geomVersion++;
		if (vmin <= vmax && vbuf.buffer) {
			if (ctx->Recording ())
				ctx->UpdateBuffer (vbuf.buffer, (g.vertexOffset + vmin) * sizeof(NTVERTEX), gv + vmin, (vmax - vmin + 1) * sizeof(NTVERTEX));
			else {
				// (between frames, from the core's step: uploaded as the next
				// frame starts, FlushEdits, instead of recording into the next
				// frame's slot now, which waits for its fence)
				if (editMin > editMax) editedMeshes.push_back (this);
				editMin = std::min (editMin, (uint32_t)(g.vertexOffset + vmin));
				editMax = std::max (editMax, (uint32_t)(g.vertexOffset + vmax));
			}
		}
	}
	return 0;
}
