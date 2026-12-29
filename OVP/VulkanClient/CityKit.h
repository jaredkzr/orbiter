// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The building kit of the procedural cities: how the boxes the core places
// (oapiCityCell) look.
//
// Shapes: a few vertices each (walls, roofs: flat with parapets, gable,
// hip, mansard, setback towers, sheds), stretched to each building by the
// vertex shader (building.glsl): a vertex's position is a share of the
// building's width, depth and walls' height, an offset in metres (eaves,
// parapets, insets), a share of the roof's height and an x offset in
// shares of the depth (hip ridges).
//
// Materials: a texture array made here at start (no files): per material
// an albedo layer and a normal and roughness layer, tiles of a few metres
// (plaster, bricks, concrete, stone, siding, metal cladding; roof tiles,
// slates, shingles, membranes, metal). Windows are drawn by the shader
// (building.frag) on the grid of storeys and bays.
//
// Looks: by the region's style (Config/Cities/<planet>.cfg STYLE names)
// and the building's kind, chosen from its seed.
// =======================================================================

#ifndef __CITYKIT_H
#define __CITYKIT_H

#include "VkContext.h"
#include "OrbiterAPI.h"
#include <cstdint>
#include <future>
#include <string>
#include <vector>

class TextureManager;
struct VkTexture;

namespace vkcity {

	/// Vertex of a shape (Scene::BUILDING_VERTEX bytes; building.glsl)
	struct BVertex {
		float unit[3];   // x, z: share of width, depth (-0.5 to 0.5); y: share of the walls' height
		float metric[3]; // offset [m]
		float shape[4];  // share of the roof's height, x offset in shares of the depth, part, facade's share of its side
		float normal[3]; // building frame (0: the surface's)
	};
	static_assert (sizeof(BVertex) == 52, "BVertex");

	/// Instance (Scene::BUILDING_INSTANCE bytes; building.vert)
	struct BInst {
		float row[12];   // building frame (x along the front, y up, z back; unscaled) and position, rows of 3x4
		float dim[4];    // width, depth, walls' height (from the base), roof height [m]
		float prm[2];    // storey height, part below the ground [m]
		uint32_t bits[2]; // looks (below)
	};
	static_assert (sizeof(BInst) == 80, "BInst");

	// BInst::bits[0]: storeys (8 bits), wall material (4), roof material (4),
	// window style (4), roof colour (4), flags: shops on the ground floor,
	// a door on the front, coated glass, front on -x (else -z), decoration (4)
	// BInst::bits[1]: wall colour (RGB 565), seed (16)

	/// parts of a shape (building.frag); P_CURVED: a cylinder's wall (windows
	/// about its circumference)
	enum Part { P_FACADE = 0, P_WALL = 1, P_ROOF_FLAT = 2, P_ROOF = 3, P_TRIM = 4, P_SOFFIT = 5, P_CURVED = 6, P_POST = 7,
		P_ROAD = 8, P_PAINT = 9, P_GLASS = 10 }; // (a bridge's road; plain colour: cars, fences, hedges; a car's windows)

	/// shapes; S_BARREL, S_ARCH, S_CYL: the bases' (HANGAR: walls and a round
	/// roof across x, along z; HANGAR3: an arch from the ground, along z; TANK);
	/// S_LAMP: a street lamp's post, its arm of 1.5 m towards -z (CityField)
	enum Shape { S_BOX, S_FLAT, S_PLANT, S_GABLE, S_HIP, S_MANSARD, S_SETBACK, S_SETBACK2, S_PYRAMID, S_SHED,
		S_BARREL, S_ARCH, S_CYL, S_LAMP, S_DECK, S_RAMP, S_CAR, S_PLAIN, S_TRUCK, S_SIGN, S_POLE,
		S_ROW, S_TANK, S_BAYS, S_TERRACE, NSHAPE };
	/// (houses in closed rows, their front on -z: S_ROW: a cornice over the front, the stairs' head on the flat roof; S_TANK: and a water tank;
	/// S_BAYS: a bay up the middle of the front, a cornice; S_TERRACE: a ridge along the row, chimneys on the party walls)
	/// (S_DECK: a road's deck along x, its parapets above it; S_RAMP: without them; S_CAR: along x; S_PLAIN: a box: fences, hedges, containers; S_TRUCK: along x; S_SIGN: a board across x on
	/// its post; S_POLE: a post, its arm across z)
	// BInst::bits[0] >> 28 (decoration) 5: a deck (drawn far), 6: dressing (drawn near); a deck's prm[0]:
	// half its asphalt's width, its storeys: CITY_DECK's

	/// where a base stands, for its buildings' looks (Kit::MakeBase)
	struct BaseEnv {
		bool vacuum = false;   // (surface pressure under 10 kPa: pressurised modules, regolith cover)
		bool insulated = false; // (cold and dense: Titan)
		float soil[3] = { 0.5f, 0.5f, 0.5f }; // the ground's colour (regolith cover; linear)
		int region = 0;        // (Earth: the region whose look its buildings take - Kit::BaseRegion)
	};

	/// A lamp of a base's building (Kit::BaseLights; base frame): a glow, or a
	/// floodlight (dir: its beam) lighting the ground about it
	struct BaseLamp { double pos[3]; float col[3]; float size; bool flood; double dir[3]; double range, umbra, penumbra; /* [m], [deg] */ };

	class Kit {
	public:
		/// Its shapes and textures are made on threads: Ready before anything else
		Kit (vkc::Context *ctx, TextureManager *tm);
		/// The shapes and textures of a kit that is ready and lives longer
		/// (the cities': their own styles)
		Kit (const Kit &k);
		/// made (wait: now); from the thread that draws
		bool Ready (bool wait);
		~Kit ();
		VkBuffer VertexBuffer () const { return vb.buffer; }
		VkBuffer IndexBuffer () const { return ib.buffer; }
		struct Range { uint32_t first, count; };
		const Range &Indices (int shape) const { return range[shape]; }
		VkDescriptorSet Set () const;

		/// the styles of a planet's cities (indices as CITYBUILDING::style)
		void SetStyles (OBJHANDLE hPlanet);
		/// A building's instance (its frame and looks; its position, relative
		/// to an anchor, is the caller's) and its shape; far: a simpler one
		int Make (const CITYBUILDING &b, BInst &inst, bool far) const;
		/// a car, a fence, a hedge (CITYPROP); its shape; reach: how far it is drawn [m]
		int MakeProp (const CITYPROP &p, BInst &inst, float &reach) const;
		/// the simpler shape for far buildings
		static int Far (int shape);
		/// A base's generic building (BLOCK, HANGAR, HANGAR2, HANGAR3, TANK:
		/// oapiGetBaseBuildings): its instance (frame and position in the base
		/// frame, looks by its textures' names and where the base is) and shape
		int MakeBase (const BASEBUILDINGSPEC &b, const BaseEnv &env, BInst &inst) const;
		/// The region of a base on Earth by where it is (lng, lat [rad]): BaseEnv::region
		static int BaseRegion (double lng, double lat);
		/// A shape's triangles as an instance makes them (the instance's frame:
		/// shadows, ray tracing, ray hits): appended to vtx (positions, normals) and idx
		void Expand (int shape, const BInst &inst, std::vector<NTVERTEX> &vtx, std::vector<uint16_t> &idx) const;
		/// A base's building's lamps at night (as MakeBase made it): lamps over a
		/// hangar's door and a floodlight on the ground before it; a lamp over an
		/// airlock or a door; marker lights along a covered tunnel's ridge; red
		/// obstruction lights on high roofs (and on pressurised hubs, with a
		/// floodlight over them: the ground about them)
		void BaseLights (int shape, const BInst &inst, std::vector<BaseLamp> &out) const;
		/// Boxes for the ray tracing scene (the unit box: x, z -0.5 to 0.5, y 0
		/// to 1): rows of their 3x4 transforms (scaled) appended to rows; below
		/// the roofs (a flat roof is not inside its box), tiers of setbacks
		static void RTBoxes (int shape, const BInst &inst, std::vector<float> &rows);
		/// A city building's roof as seen from above (linear colour; any thread)
		void RoofColour (int shape, const BInst &inst, float rgb[3]) const;
		/// ... and its walls from afar: the material, its windows among it
		void WallColour (const BInst &inst, float rgb[3]) const;
		/// The towers' red obstruction lights: those of 60 m and more gathered (pos: from any
		/// point, planet frame), then the lights of those higher than all about them (250 m) or
		/// really tall: steady on a corner or two of the roof, the highest far and wide with one that blinks
		struct Tower { VECTOR3 pos, at[2]; double h; int n; uint32_t seed; };
		struct RedLamp { VECTOR3 pos; float look; }; ///< lamp.vert: 2 steady, 3 to 4 blinking (its phase)
		static void RedTower (int shape, const BInst &bi, const VECTOR3 &pos, std::vector<Tower> &towers);
		static void RedLights (std::vector<Tower> &towers, std::vector<RedLamp> &out);

	private:
		void MakeShapes ();
		void MakeTextures ();
		vkc::Context *ctx;
		TextureManager *tm;
		vkc::Buffer vb, ib;
		std::vector<BVertex> cv;    // (the shapes, on the CPU: Expand)
		std::vector<uint16_t> cidx;
		Range range[NSHAPE] = {};
		VkTexture *tex = nullptr;
		std::vector<float> mean; // the materials' mean colour (linear, three each)
		std::future<void> job;   // (makes the shapes and texels)
		vkc::Buffer texels;      // (the textures, until Ready)
		bool shared = false;     // (another kit's buffers and texture)
		std::vector<int> styles; // per CITYBUILDING::style: region (Kit.cpp)
	};

} // namespace vkcity

#endif // !__CITYKIT_H
