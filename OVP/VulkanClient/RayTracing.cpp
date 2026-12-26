// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "RayTracing.h"
#include "GfxSettings.h"
#include "VkTexture.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {
	// must match RTInstance in rt.glsl
	struct InstanceRecord {
		uint32_t vtx[2], idx[2];   // device addresses: group vertices, mesh indices
		uint32_t firstIndex, tex, flags, owner;
		float diffuse[4];
		float emissive[4];         // rgb, w: sunlight
		float pbr[4];
		float uv[4];               // texture coordinates: offset, scale
		float vel[4];              // velocity of the object (global frame) [m/s]
	};
	constexpr uint32_t FLAG_UNLIT = 1;
	constexpr uint32_t FLAG_ALPHA = 2; // alpha-tested texture (foliage): not opaque to rays
	constexpr uint32_t FLAG_TERRAIN = 8; // a cluster of terrain tiles
	constexpr uint32_t FLAG_COMPACT = 4; // a terrain tile's compact vertices (rtvertex.glsl)
	uint64_t nextGeometryId = 1;
	RTScene *active = nullptr;
}

uint64_t RTNewGeometryId ()
{
	return nextGeometryId++;
}

void RTForgetGeometry (uint64_t id)
{
	if (active) active->ForgetGeometry (id);
}

bool RTScene::Init (vkc::Context *c, TextureManager *tm)
{
	if (!c->rayTracing) return false;
	enabled = vkc::Gfx ().rayTracing; // (ORBITER_VK_RT_REFLECT=0: off)
	if (!enabled) return false;
	ctx = c;
	texmgr = tm;
	VkPhysicalDeviceAccelerationStructurePropertiesKHR asp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
	VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
	p2.pNext = &asp;
	vkGetPhysicalDeviceProperties2 (ctx->physicalDevice, &p2);
	scratchAlign = std::max<VkDeviceSize> (asp.minAccelerationStructureScratchOffsetAlignment, 1);

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	sci.maxLod = VK_LOD_CLAMP_NONE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &sampler));

	// per-frame set: top-level structure and instance records
	VkDescriptorSetLayoutBinding b[2] = {
		{ 0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
		{ 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 2;
	lci.pBindings = b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	// bindless textures (slots written as textures are first used)
	VkDescriptorSetLayoutBinding tb{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_TEXTURES, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	VkDescriptorBindingFlags tbf = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
	VkDescriptorSetLayoutBindingFlagsCreateInfo bfi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
	bfi.bindingCount = 1;
	bfi.pBindingFlags = &tbf;
	lci.pNext = &bfi;
	lci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
	lci.bindingCount = 1;
	lci.pBindings = &tb;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &texLayout));

	VkDescriptorPoolSize ps[3] = {
		{ VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, vkc::FRAMES_IN_FLIGHT },
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, vkc::FRAMES_IN_FLIGHT },
		{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_TEXTURES } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
	pci.maxSets = vkc::FRAMES_IN_FLIGHT + 1;
	pci.poolSizeCount = 3;
	pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool;
	dai.descriptorSetCount = 1;
	dai.pSetLayouts = &texLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &texSet));
	defaultView = texmgr->White()->img.view;

	// top level: sized for the most instances
	VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
	geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
	geom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
	VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
	bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
	bi.geometryCount = 1;
	bi.pGeometries = &geom;
	uint32_t maxInst = MAX_INSTANCES;
	VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
	ctx->rt.buildSizes (ctx->device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &maxInst, &sz);
	for (auto &f : frames) {
		f.instances = ctx->CreateBuffer (MAX_INSTANCES * sizeof(VkAccelerationStructureInstanceKHR),
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true);
		f.records = ctx->CreateBuffer (MAX_RECORDS * sizeof(InstanceRecord), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
		f.transforms = ctx->CreateBuffer (MAX_RECORDS * sizeof(VkTransformMatrixKHR),
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true);
		f.tlasBuf = ctx->CreateBuffer (sz.accelerationStructureSize,
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false);
		f.scratch = ctx->CreateBuffer (sz.buildScratchSize + scratchAlign,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false);
		VkAccelerationStructureCreateInfoKHR aci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
		aci.buffer = f.tlasBuf.buffer;
		aci.size = sz.accelerationStructureSize;
		aci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
		VK_CHECK(ctx->rt.createAS (ctx->device, &aci, nullptr, &f.tlas));
		dai.descriptorPool = pool;
		dai.pSetLayouts = &setLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &f.set));
		VkWriteDescriptorSetAccelerationStructureKHR was{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
		was.accelerationStructureCount = 1;
		was.pAccelerationStructures = &f.tlas;
		VkDescriptorBufferInfo dbi{ f.records.buffer, 0, VK_WHOLE_SIZE };
		VkWriteDescriptorSet wr[2]{};
		wr[0].sType = wr[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		wr[0].pNext = &was;
		wr[0].dstSet = wr[1].dstSet = f.set;
		wr[0].dstBinding = 0;
		wr[0].descriptorCount = 1;
		wr[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
		wr[1].dstBinding = 1;
		wr[1].descriptorCount = 1;
		wr[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		wr[1].pBufferInfo = &dbi;
		vkUpdateDescriptorSets (ctx->device, 2, wr, 0, nullptr);
	}
	active = this;
	oapiWriteLogV ("VulkanClient: ray tracing scene (top level %.1f MB per frame)", sz.accelerationStructureSize / 1048576.0);
	return true;
}

void RTScene::Shutdown ()
{
	if (!ctx) return;
	if (active == this) active = nullptr;
	ctx->WaitIdle ();
	for (auto &it : blas) {
		ctx->rt.destroyAS (ctx->device, it.second.as, nullptr);
		ctx->DestroyBuffer (it.second.buf);
	}
	blas.clear ();
	for (auto &f : frames) {
		ctx->rt.destroyAS (ctx->device, f.tlas, nullptr);
		for (vkc::Buffer *b : { &f.instances, &f.records, &f.transforms, &f.tlasBuf, &f.scratch, &f.blasScratch }) ctx->DestroyBuffer (*b);
	}
	vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, texLayout, nullptr);
	vkDestroySampler (ctx->device, sampler, nullptr);
	ctx = nullptr;
}

VkDescriptorSet RTScene::Set () const
{
	return frames[ctx->FrameIndex()].set;
}

void RTScene::DestroyBlas (Blas &b)
{
	vkc::Context *c = ctx;
	VkAccelerationStructureKHR as = b.as;
	vkc::Buffer buf = b.buf;
	ctx->DeferDestroy ([c, as, buf]() mutable {
		c->rt.destroyAS (c->device, as, nullptr);
		c->DestroyBuffer (buf);
	});
	b = Blas();
}

void RTScene::ForgetGeometry (uint64_t id)
{
	if (!ctx) return;
	// (ids are few per mesh: a linear search over the range of the id)
	for (auto it = blas.lower_bound ({ id, 0ull }); it != blas.end() && it->first.first == id; ) {
		{
			Blas *b = &it->second;
			builds.erase (std::remove_if (builds.begin(), builds.end(), [b](const BlasBuild &x) { return x.b == b; }), builds.end());
			DestroyBlas (it->second);
			it = blas.erase (it);
		}
	}
}

uint32_t RTScene::TextureSlot (VkTexture *tex)
{
	auto it = texSlots.find (tex);
	if (it != texSlots.end() && it->second.second == tex->img.view) return it->second.first;
	uint32_t slot;
	if (it != texSlots.end()) slot = it->second.first; // image replaced
	else if (!freeSlots.empty()) slot = freeSlots.back(), freeSlots.pop_back();
	else if (nextSlot < MAX_TEXTURES) slot = nextSlot++;
	else return 0; // (slot 0: first texture used, as a fallback)
	texSlots[tex] = { slot, tex->img.view };
	VkDescriptorImageInfo dii{ sampler, tex->img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	wr.dstSet = texSet;
	wr.dstArrayElement = slot;
	wr.descriptorCount = 1;
	wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	wr.pImageInfo = &dii;
	vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	return slot;
}

void RTScene::ForgetTexture (VkTexture *tex)
{
	if (!ctx) return;
	auto it = texSlots.find (tex);
	if (it == texSlots.end()) return;
	// (the GPU no longer uses the texture: point the slot at a valid image)
	uint32_t slot = it->second.first;
	VkDescriptorImageInfo dii{ sampler, defaultView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	wr.dstSet = texSet;
	wr.dstArrayElement = slot;
	wr.descriptorCount = 1;
	wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	wr.pImageInfo = &dii;
	vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	freeSlots.push_back (slot);
	texSlots.erase (it);
}

void RTScene::BeginFrame ()
{
	nInst = nRec = nXform = newTris = 0;
	builds.clear ();
	// structures not used for a while (e.g. of changed group visibility;
	// clusters soon: their parts change)
	frameCount++;
	if (frameCount % 8 == 0)
		for (auto it = blas.begin(); it != blas.end(); )
			if (frameCount - it->second.lastUse > it->second.linger) { DestroyBlas (it->second); it = blas.erase (it); }
			else ++it;
}

void RTScene::AddInstance (const Part *parts, uint32_t nParts, const Mat4 &modelView)
{
	Add (0, parts, nullptr, nParts, modelView);
}

void RTScene::AddCluster (uint64_t key, const Part *parts, const float (*offsets)[3], uint32_t nParts, const Mat4 &modelView, bool fastBuild)
{
	Add (key, parts, offsets, nParts, modelView, fastBuild);
}

void RTScene::Add (uint64_t key, const Part *parts, const float (*offsets)[3], uint32_t nParts, const Mat4 &modelView, bool fastBuild)
{
	if (!ctx || nInst >= MAX_INSTANCES || !nParts || nRec + nParts > MAX_RECORDS) return;
	if (offsets && nXform + nParts > MAX_RECORDS) return;
	// (an instance far off: no shadow or reflection of it to trace; another
	// star system's objects parsecs away would give the structure bounds
	// beyond float's range, NaN in the traces)
	const double *t = &modelView.m[12];
	if (t[0] * t[0] + t[1] * t[1] + t[2] * t[2] > RT_FAR * RT_FAR) return;
	struct Src { VkDeviceAddress vaddr, iaddr; const Part *p; const float *ofs; };
	std::vector<Src> src;
	src.reserve (nParts);
	uint64_t hash = 1469598103934665603ull, vhash = hash;
	auto mix = [](uint64_t &h, uint64_t v) { h = (h ^ v) * 1099511628211ull; };
	for (uint32_t i = 0; i < nParts; i++) {
		const Geometry &g = parts[i].geo;
		if (g.nIndex < 3 || !g.vb || !g.ib || !g.nVtx) continue;
		src.push_back ({ ctx->BufferAddress (g.vb) + g.vbOffset, ctx->BufferAddress (g.ib), &parts[i], offsets ? offsets[i] : nullptr });
		mix (hash, g.id), mix (hash, g.vbOffset), mix (hash, g.firstIndex), mix (hash, g.nIndex), mix (hash, parts[i].mat.alphaTest);
		mix (vhash, g.version);
		if (g.compact) { uint32_t sb; memcpy (&sb, &g.scale, 4); mix (vhash, sb); }
		if (offsets) {
			uint32_t o[3];
			memcpy (o, offsets[i], sizeof(o));
			mix (vhash, o[0]), mix (vhash, o[1]), mix (vhash, o[2]);
		}
	}
	if (src.empty()) return;

	// bottom level (built in this frame if new or changed). A cluster's is
	// kept under its key: its parts are in the version, so that a change
	// rebuilds it in place (a structure per set of parts would linger).
	if (key) mix (vhash, hash);
	const std::pair<uint64_t, uint64_t> id = key ? std::make_pair (key, uint64_t (0)) : std::make_pair (src[0].p->geo.id, hash);
	// (a base new in view, its millions of triangles built in one frame: 50 ms
	// of the GPU. Some each frame, those of the vessels first; what has none
	// yet is not in the frame's rays)
	uint32_t ntri = 0;
	for (auto &s : src) ntri += s.p->geo.nIndex / 3;
	if (spread && !src[0].p->mat.owner && newTris && newTris + ntri > NEW_TRIS_MAX && !blas.count (id)) return;
	Blas &b = blas[id];
	if (b.as && b.geomVersion != vhash) { // vertices edited: rebuild
		for (auto &x : builds) if (x.b == &b) x.b = nullptr;
		DestroyBlas (b);
	}
	// (after the rebuild's reset: a cluster's at the default of 256 frames,
	// low over the ground, its parts changing every frame, had filled the
	// video memory with stale ones within a minute)
	if (key) b.linger = 16;
	if (!b.as) {
		if (!src[0].p->mat.owner) newTris += ntri;
		BlasBuild bb;
		bb.b = &b;
		bb.flags = fastBuild ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
		Frame &f = frames[ctx->FrameIndex()];
		for (auto &s : src) {
			const Geometry &g = s.p->geo;
			VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
			geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
			geom.flags = s.p->mat.alphaTest ? 0 : VK_GEOMETRY_OPAQUE_BIT_KHR; // (alpha-tested: decided in the shaders)
			auto &tri = geom.geometry.triangles;
			tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
			tri.vertexFormat = g.compact ? VK_FORMAT_R16G16B16A16_SNORM : VK_FORMAT_R32G32B32_SFLOAT;
			tri.vertexData.deviceAddress = s.vaddr;
			tri.vertexStride = g.compact ? 24 : sizeof(NTVERTEX);
			tri.maxVertex = g.nVtx - 1;
			tri.indexType = VK_INDEX_TYPE_UINT16;
			tri.indexData.deviceAddress = s.iaddr + (VkDeviceAddress)g.firstIndex * sizeof(uint16_t);
			if (s.ofs || g.compact) { // (read by the build in this frame)
				VkTransformMatrixKHR t{};
				t.matrix[0][0] = t.matrix[1][1] = t.matrix[2][2] = g.compact ? g.scale : 1.0f; // (compact: the snorm positions' scale)
				for (int r = 0; r < 3; r++) t.matrix[r][3] = s.ofs ? s.ofs[r] : 0.0f;
				memcpy ((VkTransformMatrixKHR*)f.transforms.mapped + nXform, &t, sizeof(t));
				tri.transformData.deviceAddress = ctx->BufferAddress (f.transforms.buffer) + nXform * sizeof(VkTransformMatrixKHR);
				nXform++;
			}
			bb.geoms.push_back (geom);
			bb.nPrim.push_back (g.nIndex / 3);
		}
		VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
		bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
		bi.flags = bb.flags;
		bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
		bi.geometryCount = (uint32_t)bb.geoms.size();
		bi.pGeometries = bb.geoms.data();
		VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
		ctx->rt.buildSizes (ctx->device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, bb.nPrim.data(), &sz);
		b.buf = ctx->CreateBuffer (sz.accelerationStructureSize,
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false, false, vkc::Context::STRUCTURES);
		VkAccelerationStructureCreateInfoKHR aci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
		aci.buffer = b.buf.buffer;
		aci.size = sz.accelerationStructureSize;
		aci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
		VK_CHECK(ctx->rt.createAS (ctx->device, &aci, nullptr, &b.as));
		VkAccelerationStructureDeviceAddressInfoKHR dai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
		dai.accelerationStructure = b.as;
		b.addr = ctx->rt.asAddress (ctx->device, &dai);
		b.geomVersion = vhash;
		vkc::Stats ().blas++;
		for (uint32_t np : bb.nPrim) vkc::Stats ().blasTris += np;
		builds.push_back (std::move (bb));
	}
	b.lastUse = frameCount;

	// instance, in view space; one record per part (geometry index)
	Frame &f = frames[ctx->FrameIndex()];
	VkAccelerationStructureInstanceKHR inst{};
	float m[16];
	modelView.ToFloat (m);
	for (int r = 0; r < 3; r++)
		for (int c = 0; c < 4; c++) inst.transform.matrix[r][c] = m[c * 4 + r];
	inst.instanceCustomIndex = nRec;
	inst.mask = src[0].p->mat.shadowOnly ? 0x04 : src[0].p->mat.owner ? src[0].p->mat.cabin ? 0x09 : 0x01 : src[0].p->mat.sea ? 0x10 : 0x02; // stand-ins, objects (a cabin's), the sea, terrain
	// (stand-ins: closed volumes whose back faces are culled by shadow rays,
	// so that rays leaving them, e.g. from the plants they stand in for, pass)
	// (the terrain: its hits left to the shaders, RTTerrainSolid in rtvertex.glsl)
	inst.flags = src[0].p->mat.shadowOnly ? 0 : offsets ? VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR | VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
	inst.accelerationStructureReference = b.addr;
	memcpy ((VkAccelerationStructureInstanceKHR*)f.instances.mapped + nInst, &inst, sizeof(inst));
	nInst++;

	for (auto &s : src) {
		const Material &mat = s.p->mat;
		InstanceRecord rec{};
		rec.vtx[0] = (uint32_t)s.vaddr, rec.vtx[1] = (uint32_t)(s.vaddr >> 32);
		rec.idx[0] = (uint32_t)s.iaddr, rec.idx[1] = (uint32_t)(s.iaddr >> 32);
		rec.firstIndex = s.p->geo.firstIndex;
		rec.tex = TextureSlot (s.p->tex);
		rec.flags = (mat.unlit ? FLAG_UNLIT : 0) | (mat.alphaTest ? FLAG_ALPHA : 0) | (s.p->geo.compact ? FLAG_COMPACT : 0) | (offsets ? FLAG_TERRAIN : 0);
		rec.owner = mat.owner;
		memcpy (rec.diffuse, mat.diffuse, sizeof(rec.diffuse));
		memcpy (rec.emissive, mat.emissive, 3 * sizeof(float));
		rec.emissive[3] = mat.light;
		memcpy (rec.pbr, mat.pbr, sizeof(rec.pbr));
		memcpy (rec.uv, mat.uv, sizeof(rec.uv));
		memcpy (rec.vel, mat.vel, sizeof(mat.vel));
		rec.vel[3] = mat.ground ? 1.0f : 0.0f;
		memcpy ((InstanceRecord*)f.records.mapped + nRec, &rec, sizeof(rec));
		nRec++;
	}
}

void RTScene::Build ()
{
	if (!ctx) return;
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd();
	// geometry uploads and edits are complete (UpdateBuffer orders them before
	// later commands); the previous use of this frame slot's structures is done
	VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
	mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |
		VK_ACCESS_2_SHADER_READ_BIT;
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.memoryBarrierCount = 1;
	dep.pMemoryBarriers = &mb;
	vkCmdPipelineBarrier2 (cmd, &dep);

	// new bottom-level structures, each with its own scratch memory
	builds.erase (std::remove_if (builds.begin(), builds.end(), [](const BlasBuild &x) { return !x.b; }), builds.end());
	if (!builds.empty()) {
		std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos (builds.size());
		std::vector<std::vector<VkAccelerationStructureBuildRangeInfoKHR>> ranges (builds.size());
		std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> pr (builds.size());
		VkDeviceSize total = 0;
		std::vector<VkDeviceSize> ofs (builds.size());
		for (size_t i = 0; i < builds.size(); i++) {
			auto &bi = infos[i];
			bi = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
			bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
			bi.flags = builds[i].flags;
			bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
			bi.geometryCount = (uint32_t)builds[i].geoms.size();
			bi.pGeometries = builds[i].geoms.data();
			bi.dstAccelerationStructure = builds[i].b->as;
			VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
			ctx->rt.buildSizes (ctx->device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, builds[i].nPrim.data(), &sz);
			ofs[i] = total;
			total += (sz.buildScratchSize + scratchAlign - 1) / scratchAlign * scratchAlign;
			ranges[i].resize (builds[i].nPrim.size());
			for (size_t k = 0; k < ranges[i].size(); k++) ranges[i][k] = { builds[i].nPrim[k], 0, 0, 0 };
			pr[i] = ranges[i].data();
		}
		// (in batches of at most 256 MB of scratch memory: many new tiles at
		// once must not need an allocation over the device's limit)
		const VkDeviceSize MAX_SCRATCH = 256ull << 20, KEEP_SCRATCH = 32ull << 20;
		vkc::Context *c = ctx;
		for (size_t b0 = 0; b0 < builds.size(); ) {
			size_t b1 = b0 + 1;
			while (b1 < builds.size() && ofs[b1] + ((b1 + 1 < builds.size() ? ofs[b1 + 1] : total) - ofs[b1]) - ofs[b0] <= MAX_SCRATCH) b1++;
			VkDeviceSize size = (b1 < builds.size() ? ofs[b1] : total) - ofs[b0];
			// (the frame's own, kept, for the usual few tiles; new ones for more)
			auto make = [&] (VkDeviceSize n) { return ctx->CreateBuffer (n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false); };
			vkc::Buffer &own = frames[ctx->FrameIndex()].blasScratch, scratch;
			const bool kept = b0 == 0 && size + scratchAlign <= KEEP_SCRATCH;
			if (kept && own.size < size + scratchAlign) {
				VkDeviceSize n = 1ull << 20;
				while (n < size + scratchAlign) n *= 2;
				ctx->DestroyBuffer (own); // (used in this slot's last frame, done)
				own = make (n);
			}
			scratch = kept ? own : make (size + scratchAlign);
			VkDeviceAddress sa = (ctx->BufferAddress (scratch.buffer) + scratchAlign - 1) / scratchAlign * scratchAlign;
			for (size_t i = b0; i < b1; i++) infos[i].scratchData.deviceAddress = sa + ofs[i] - ofs[b0];
			ctx->rt.cmdBuild (cmd, (uint32_t)(b1 - b0), infos.data() + b0, pr.data() + b0);
			if (!kept) ctx->DeferDestroy ([c, scratch]() mutable { c->DestroyBuffer (scratch); });
			b0 = b1;
		}
		builds.clear ();
		mb.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
		mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
		mb.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
		mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
		vkCmdPipelineBarrier2 (cmd, &dep);
	}

	// top level
	Frame &f = frames[ctx->FrameIndex()];
	VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
	geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
	geom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
	geom.geometry.instances.data.deviceAddress = ctx->BufferAddress (f.instances.buffer);
	VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
	bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
	bi.geometryCount = 1;
	bi.pGeometries = &geom;
	bi.dstAccelerationStructure = f.tlas;
	bi.scratchData.deviceAddress = (ctx->BufferAddress (f.scratch.buffer) + scratchAlign - 1) / scratchAlign * scratchAlign;
	VkAccelerationStructureBuildRangeInfoKHR range{ nInst, 0, 0, 0 };
	const VkAccelerationStructureBuildRangeInfoKHR *pr = &range;
	ctx->rt.cmdBuild (cmd, 1, &bi, &pr);
	mb.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
	mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
	vkCmdPipelineBarrier2 (cmd, &dep);
}
