// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Vessels and pieces of them striking the ground and sliding on it: what
// is thrown up, by the points of contact of the step (oapiGetSurfaceTouches)
// and the kind of ground (oapiGetSurfaceKind). The amount follows the
// energy: of a blow (m vn^2 / 2) and of a slide (the friction's work)
// - a blow: dust rolling out along the ground and drifting off, clods and
//   chips on real arcs, jets of earth ahead along its path when hard;
//   on a runway little dust, sparks, smoke, skid marks; without air the dust flies in arcs
// - a slide: sparks on hard ground, a wake of dust and clods on soft, a
//   gouge that stays (GroundTracks; not on paved ground)
// - wheels: a little dust, a puff of tyre smoke on a runway
// On water: its own (WaterSpray).
// =======================================================================

#ifndef __GROUNDSTRIKE_H
#define __GROUNDSTRIKE_H

#include "Particles.h"
#include <map>
#include <vector>

class Scene;
class VkTexture;

class GroundStrikes {
public:
	/// the contacts of hObj (a vessel or a piece of one, of a size [m]) in
	/// this step. False: none
	bool Touch (Scene *scene, OBJHANDLE hObj, OBJHANDLE hBody, double size);
	/// the clods in flight, the rings (once a frame)
	void Update (Scene *scene);
	/// the light of the sparks where hulls slide
	void CollectLights (Scene *scene, std::vector<struct LightSource> &lights);
	void DrawParticles (Scene *scene);
	void Release (ParticleSystem *sys);
	/// e's grains fly in a vacuum: thrown up at vz [m/s] at the fastest, falling at g
	static void Grains (ParticleSystem::Emission &e, double vz, double g);

private:
	struct Ring : ParticleRing { double accum = 0.0; VkTexture *tex = nullptr; bool emissive = false; };
	enum { DUST, FINE, CLODS, CHIPS, SPARKS, SMOKE, NRING };
	Ring ring[NRING];
	struct Ground { int kind = SURFACE_ROCK; float dust[3]{}, veg = 0.0f; double lng = 1e9, lat = 1e9; }; // (last looked up)
	struct State {
		double strikeT = -1e30, strikeE = 0.0, seenT = -1e30;
		double accSpark = 0.0, accDust = 0.0, accClod = 0.0, accSmoke = 0.0, skidT = -1e30, slideT = -1e30, fan = 0.0;
		Ground g;
		double glowT = -1e30, glow = 0.0; // (its sparks' light, where)
		VECTOR3 glowAt{};
		unsigned tracks = 0;  // (bits: the gouges being drawn)
		VECTOR3 gougeAt[4]{};  // (where each is, planet frame)
	};
	std::map<OBJHANDLE, State> objs;
	/// a jet of earth on its arc (in the ground's frame about lng, lat, rad)
	struct Jet { OBJHANDLE hp; double lng, lat, rad; VECTOR3 p, v; double s, t, life, acc; float col[3]; };
	std::vector<Jet> jets;
	void Strike (Scene *scene, State &st, OBJHANDLE hp, const VECTOR3 &at, const VECTOR3 &up, const VECTOR3 &gv, const VECTOR3 &slip, double E, bool gear, double air, double g, double size);
	/// n particles; rate: a stream's, 0: a blow's, given in parts calls
	bool Emit (Scene *scene, int r, ParticleSystem::Emission &e, double n, double rate, int parts = 2);
};

#endif // !__GROUNDSTRIKE_H
