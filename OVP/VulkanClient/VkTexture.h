// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Textures and texture loading
// =======================================================================

#ifndef __VKTEXTURE_H
#define __VKTEXTURE_H

#include "VkContext.h"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class VkTexture;

/// Additional texture maps of a mesh texture, found next to it by name
/// suffix (see the Orbiter mesh documentation, "Advanced texturing")
/// MAP_DETAIL ("_detail"): a tiling detail texture laid over the base texture at a finer
/// scale - DETAIL_RATIO (8) of its texels to one of the base's, whatever the two textures'
/// sizes - multiplying the albedo by 0.5 + its colour (0.5: no change; linear, its mips
/// tend to 0.5: it fades out by itself with distance). For large surfaces mapped once
/// (no repeat) by a unique texture of some centimetres a texel: the detail gives them
/// their grain close by (mesh.frag). MAP_DETNORM ("_detnorm"): its relief, a tangent-space
/// normal map tiled the same way (by its own size), added to the base's normals.
enum MapSlot { MAP_NORM, MAP_RGHN, MAP_METAL, MAP_EMIS, MAP_SPEC, MAP_REFL, MAP_TRANSL, MAP_TRANSM, MAP_DETAIL, MAP_DETNORM, MAP_COUNT };
/// TexMaps::flags: the emission map (MAP_EMIS) is lit at night only (a
/// "_night" map; a mesh group's night texture, TexIdxEx): scaled by the
/// object's night factor (Scene::SetObjectNight; material.glsl MAP_NIGHT)
constexpr uint32_t MAP_NIGHT_BIT = 1u << 16; // (above the slots' bits)
constexpr uint32_t MAP_OLDCABIN_BIT = 1u << 18; // (a draw's flag: an older ship's cockpit, lit as any mesh, material.glsl MAP_OLDCABIN)
constexpr uint32_t MAP_CABIN_BIT = 1u << 17; // (a draw's flag: a cabin's inside, material.glsl MAP_CABIN)

struct TexMaps {
	VkTexture *tex[MAP_COUNT] = {};
	VkDescriptorSet set = VK_NULL_HANDLE; // all maps (defaults for missing ones)
	uint32_t flags = 0;                   // bit i: map i present
};

class VkTexture {
public:
	static constexpr uint32_t NO_CKEY = 0xFFFFFFFF;

	vkc::Image img;
	VkDescriptorSet set = VK_NULL_HANDLE; // sampler binding (mesh, 2D and ImGui pipelines)
	uint32_t width = 0, height = 0;
	VkFormat format = VK_FORMAT_UNDEFINED;
	bool renderTarget = false;            // single-level RGBA8 image usable as colour attachment
	uint32_t ckey = NO_CKEY;              // colour key for blits (0xRRGGBB)
	std::string name;                     // cache key (empty if not cached)
	int refs = 1;
	TexMaps *maps = nullptr;              // additional maps, if any
	VkTexture *before = nullptr;          // a cockpit display: what it showed in the last frame (Scene::KeepDisplays)

	vkc::Target AsTarget () const { return { img.image, img.view, format, { width, height } }; }
};

class TextureManager {
public:
	bool Init (vkc::Context *ctx);
	void Shutdown ();

	/// Load a texture file from the Textures directory. Shared textures are
	/// cached by name; unshared ones are private copies (e.g. for drawing on).
	/// With fullPath, fname is relative to the Orbiter root instead.
	VkTexture *Load (const char *fname, bool shared = true, bool fullPath = false, bool quiet = false); // (quiet: a missing file is no error)

	/// Create a texture from RGBA8 pixel data (sRGB)
	VkTexture *CreateRGBA (uint32_t w, uint32_t h, const uint8_t *rgba);
	/// the same, linear (data such as normals)
	VkTexture *CreateRGBALinear (uint32_t w, uint32_t h, const uint8_t *rgba);
	/// RGBA half floats (linear; smooth gradients scaled far up: glows)
	VkTexture *CreateRGBAHalf (uint32_t w, uint32_t h, const uint16_t *rgba);
	/// RGBA8 linear, with mip levels; the upload recorded into the current
	/// frame (no wait)
	VkTexture *CreateRGBADeferred (uint32_t w, uint32_t h, const uint8_t *rgba);
	/// the same from a buffer that holds the pixels already (Context::CreateStagingBuffer): no copy here
	VkTexture *CreateRGBAStaged (uint32_t w, uint32_t h, const vkc::Buffer &pixels);
	/// An array of RGBA8 linear layers (sampler2DArray; layers one after
	/// another in rgba), with mip levels
	VkTexture *CreateArrayLinear (uint32_t w, uint32_t h, uint32_t layers, const uint8_t *rgba);
	/// The same from a staging buffer that is filled already; it is the
	/// manager's from now on
	VkTexture *CreateArrayStaged (uint32_t w, uint32_t h, uint32_t layers, const vkc::Buffer &pixels);
	/// An array of DDS files of the same size, format and mip levels (names
	/// under Textures; sampler2DArray); null: one missing or unlike the first
	VkTexture *LoadArray (const std::vector<std::string> &names, bool linear);
	/// RGBA8 (sRGB) with the given mip levels (offsets into data; e.g.
	/// alpha-tested foliage whose coverage the levels preserve)
	VkTexture *CreateRGBAMips (uint32_t w, uint32_t h, uint32_t nMip, const uint8_t *data,
		const std::vector<size_t> &mipOffsets, size_t dataSize);

	/// Give a texture a tangent-space normal map (RGBA8 linear: x along +u,
	/// y along +v, as in DirectX normal maps), with mip levels
	void SetNormalMap (VkTexture *tex, uint32_t w, uint32_t h, const uint8_t *rgba);

	/// Maps of a mesh group whose texture has a night texture (the core's
	/// TexIdxEx: legacy "<name>_n" textures of bases): the texture's own maps
	/// with the night texture as its emission, lit at night only. Owned by the
	/// caller: FreeGroupMaps (the textures stay the texture manager's)
	TexMaps *MakeNightMaps (const VkTexture *tex, VkTexture *night);
	void FreeGroupMaps (TexMaps *maps);

	/// Create a texture from a DDS file in memory. deferred: record the upload
	/// into the current frame instead of waiting for it (texture streaming);
	/// clampEdges: sampled clamped to its edges instead of repeated (tiles of
	/// a planet's surface, which a wide filter footprint must not wrap round)
	VkTexture *CreateFromDDS (const uint8_t *file, size_t size, bool deferred, bool clampEdges = false);

	/// Create a render-target surface, cleared to opaque black
	VkTexture *CreateSurface (uint32_t w, uint32_t h);

	/// Create a coverage texture from 8-bit values, sampled as (1,1,1,value)
	VkTexture *CreateCoverage (uint32_t w, uint32_t h, const uint8_t *data);

	/// Create an RGBA8 render-target image (contents undefined, layout UNDEFINED)
	bool CreateTargetImage (uint32_t w, uint32_t h, vkc::Image &img);

	/// Replace the image of a texture by a render-target image of the same
	/// size (in shader-read layout). The old image is released when the GPU
	/// no longer uses it.
	void ReplaceImage (VkTexture *tex, const vkc::Image &img);

	void AddRef (VkTexture *tex) { if (tex) tex->refs++; }
	/// called for each texture before it is destroyed (GPU idle on it)
	std::function<void(VkTexture*)> onDestroy;
	void Release (VkTexture *tex);

	VkDescriptorSetLayout Layout () const { return layout; }
	/// layout of the additional-maps set (MAP_COUNT samplers)
	VkDescriptorSetLayout MapLayout () const { return mapLayout; }
	VkTexture *LoadMapFile (const std::string &path, bool linear); // [relight] (DDS or PNG)
	/// maps set of a texture without additional maps
	VkDescriptorSet DefaultMapSet () const { return defaultMapSet; }
	VkTexture *White () const { return white; }
	size_t Live () const { return live.size (); } // textures

private:
	struct DDSImage {
		VkFormat fmt = VK_FORMAT_UNDEFINED;
		uint32_t w = 0, h = 0, nMip = 0;
		std::vector<size_t> ofs;
		const uint8_t *data = nullptr;
		size_t size = 0;
		bool genMips = false;
		std::vector<uint8_t> converted;
	};
	bool ParseDDS (const uint8_t *file, size_t size, DDSImage &img, bool linear = false) const;
	VkTexture *LoadDDS (const std::string &path, bool linear = false, bool quiet = false);
	/// look for additional maps next to a mesh texture file
	void LoadMaps (VkTexture *tex, const std::string &path);
	/// normal map from a height (bump) map file
	VkTexture *LoadBumpAsNormal (const std::string &path);
	VkDescriptorSet AllocMapSet (const TexMaps *maps);
	void FreeMaps (VkTexture *tex);
	VkTexture *CreateImage (VkFormat fmt, uint32_t w, uint32_t h, uint32_t nMip,
		const uint8_t *data, const std::vector<size_t> &mipOffsets, size_t dataSize, bool genMips,
		const VkComponentMapping *swizzle = nullptr, bool deferred = false, uint32_t layers = 1,
		bool clampEdges = false, const vkc::Buffer *ready = nullptr); // (ready: the data, in the place of data)
	VkDescriptorSet AllocSet (VkImageView view, bool clampEdges = false);
	void Destroy (VkTexture *tex);

	vkc::Context *ctx = nullptr;
	VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkSampler sampler = VK_NULL_HANDLE;      // repeating
	VkSampler clampSampler = VK_NULL_HANDLE; // the same, clamped to the edges
	VkTexture *white = nullptr;
	VkTexture *flatNormal = nullptr;
	VkDescriptorSetLayout mapLayout = VK_NULL_HANDLE;
	VkDescriptorSet defaultMapSet = VK_NULL_HANDLE;
	std::unordered_map<std::string, VkTexture*> cache;
	std::unordered_set<VkTexture*> live; // all existing textures
};

#endif // !__VKTEXTURE_H
