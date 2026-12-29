// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// What a crash's explosion throws out, beside its fireball (VDebris::
// Fireball, FireballRenderer): kept by the scene (in CrashFires), not by a
// piece of debris. Each blast:
// - a burst of sparks at its flash, in three tiers (fast and brief, slower
//   and longer, a few large ones on high arcs)
// - fragments on real arcs (moved here, on the CPU: gravity, the air's
//   drag, bounces off the ground): burning ones with a flame and a trail of
//   smoke, clods of earth trailing dust, on the sea jets of water; in a
//   vacuum glowing ones only, no smoke
// - tanks going up after it: small fireballs of their own with their sparks,
//   two at once at most
// - embers rising in its hot air
// - light: the tanks' and that of the few brightest fragments
// Nothing is made for it at the crash: the particles' rings are of the
// pool, the textures are the crash's (CrashBlasts::Warm: made before it).
// =======================================================================

#ifndef __CRASHBLAST_H
#define __CRASHBLAST_H

#include "Particles.h"
#include <vector>

class Scene;
class VkTexture;
struct LightSource;

class CrashBlasts {
public:
	/// what blew up, as its flash goes
	struct Source {
		OBJHANDLE hp = nullptr;
		VECTOR3 pos{}, vel{};    // its fireball's centre and velocity (global frame)
		VECTOR3 up{ 0, 1, 0 };
		double height = 1e9;     // [m] of the centre above the surface
		double fuel = 0.0, R = 1.0, tf = 1.0; // propellant [kg], its ball's radius [m] and time [s] (vacuum: about what they would be)
		double air = 1.0;        // the air's drag, 1 at sea level, 0 in vacuum
		double burn = 1.0;       // how well things burn on (the air's oxygen: 0..1)
		double g = 9.81;         // [m/s^2]
		bool onWater = false;
		uint32_t seed = 0;
	};
	void Add (Scene *scene, const Source &s);
	/// textures it draws with made (before a crash)
	static void Warm (Scene *scene);
	void Update (Scene *scene);
	void CollectLights (Scene *scene, std::vector<LightSource> &lights);
	/// the tanks' fireballs (once a frame, whoever asks first)
	void CollectFireballs (Scene *scene, class FireballRenderer &fr);
	void DrawParticles (Scene *scene);
	void Release (ParticleSystem *sys);

private:
	struct Ring : ParticleRing { double accum = 0.0; VkTexture *tex = nullptr; bool emissive = false; };
	enum Kind { BURNING, CLOD, JET };
	struct Frag {
		Kind kind = BURNING;
		VECTOR3 p{}, v{};        // in the blast's axes [m], [m/s]
		double s = 0.3;          // [m] its size (its flame's)
		double k = 0.01;         // [1/m] its drag
		double burn = 2.0;       // [s] it burns (trails) so long
		double accF = 0.0, accS = 0.0;
		float heat = 1.0f;       // its light, how bright now
		bool rest = false;
	};
	struct Pop { // a tank going up
		double t = 0.0, R = 1.0, tf = 1.0;
		int frag = -1;           // the fragment it is on (-1: where it lies, p)
		VECTOR3 p{};
		double rise = 0.0;
		/// (u) until when its soot is seen, thinning as it rises and drifts off (gone at once, it was missed)
		double End () const { return 1.8 + 5.0 / tf; }
		bool done = false, volume = false;
		uint32_t id = 0;
	};
	struct Blast {
		Source s;
		double t0 = 0.0, t = 0.0;
		// its axes: with the ground (planet frame), or in free fall (pos, vel
		// relative to the planet's centre)
		bool ground = true;
		double lng = 0.0, lat = 0.0, rad = 0.0;
		VECTOR3 rp{}, rv{};
		VECTOR3 c{}, cv{}, ex{}, ey{}, ez{}; // now (global)
		double floor = -1e9;     // [m] the surface in its axes
		float dust[3] = { 0.5f, 0.45f, 0.4f };
		bool burst = false;
		std::vector<Frag> frags;
		std::vector<Pop> pops;
		Ring sparks, flames, smoke, earth, clods, spray, embers;
		VECTOR3 At (const VECTOR3 &p) const { return c + ex * p.x + ey * p.y + ez * p.z; }
		VECTOR3 Dir (const VECTOR3 &v) const { return ex * v.x + ey * v.y + ez * v.z; }
	};
	std::vector<Blast> blasts;
	uint32_t ballsFrame = 0;
	void Axes (Blast &b, double dt);
	void Sparks (Scene *scene, Blast &b, const VECTOR3 &p, const VECTOR3 &v, double R, double k, double dt);
	void Burst (Scene *scene, Blast &b, double dt);
	void Move (Scene *scene, Blast &b, Frag &f, double dt);
	void Trail (Scene *scene, Blast &b, Frag &f, double dt);
};

#endif // !__CRASHBLAST_H
