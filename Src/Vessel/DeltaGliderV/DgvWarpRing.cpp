// The warp drive's ring (see DgvWarpRing.h).
#include "DgvWarpRing.h"
#include "DgvWarpMesh.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace dgvwarp;

namespace {
// the emitters with the field up, in sunlight and in the dark (there more would only sparkle in the hull), and of full flywheels (1: 300 cd/m2)
const double SHINE = 450, SHINE_DARK = 60, CHARGED = 7;
const double LIGHT_SLEW = 0.8;                           // [1/s] the field's light changes no faster, whatever the time runs at
const double WAVE = 6, WAVE_DEPTH = 0.14;                // [s] a soft swell goes round the ring: well under 1 Hz
const double WORK_SHINE = 1.2, WORK_LAMP = 1.0, WORK_WAVE = 1.5;   // under way: brighter, its light on the hull, the swell faster
const float BLUE[3] = {0.0f, 0.70f, 1.0f}, LAMP[3] = {0.02f, 0.52f, 1.0f};
const double LAMP_CD = 3.4e4;                            // [cd] what each of the six lamps that stand for the ring throws
const double LAMP_RANGE = 40, LAMP_SIZE = 8;             // [m], [m2] (each stands for metres of ring: near it the light grows no further)
const double SPAN = 24;                                  // [m] more than a link travels: what its animations run over
const double SHAPE_STEP = 0.0015;                        // its hulls follow it in steps of this much of the way: 0.2 s, 0.15 m at the ring's ends
const double RING_MASS = 2700, RING_RADIUS2 = 58;        // [kg], [m2] for the moments of inertia

double Ease (double way, const Span &s) { const double u = std::clamp ((way - s.from) / (s.to - s.from), 0.0, 1.0); return u * u * (3 - 2 * u); }

// Where the ring's links stand while the magazines feed it out (dgv_warp_ring.py feed): of link i its first pin's way from
// its place in the stack, along the feeder and up, and its heading, downwards. The top link runs out along the feeder, the
// ring before it by a place each, pushed by the carriages on the rails; the stack goes up by one, and the next link's far pin
// comes into the hooks of the last; then the carriages go back
struct Place { double along, up, head; };
double Heading (double p)                                // a link's, p places on from the feeder
{
	const int k = std::min (LINKS - 1, (int)p);
	return k == LINKS - 1 ? HEADING[k] : HEADING[k] + (k ? p - k : Ease (p, {BEND, 1})) * (HEADING[k + 1] - HEADING[k]);
}
void Feed (double way, Place (&at)[LINKS])
{
	const double c = std::clamp ((way - FEED_AT.from) / (FEED_AT.to - FEED_AT.from), 0.0, 1.0) * (LINKS - 1);
	const int j = std::min (LINKS - 2, (int)c);
	const double run = j + Ease (c - j, SLIDE), up = j + Ease (c - j, RISE);
	double x = LINK_LENGTH, y = 0;                       // the next link's first pin
	bool first = true;
	for (int i = 0; i < LINKS; i++) {                    // from the feeder outwards
		const int before = LINKS - 1 - i;                // (so many go before it)
		if (run <= before) { at[i] = {0, PITCH * std::min (up, (double)before), 0}; continue; }
		const double h = Heading (run - before);
		if (first && run - before < 1) x = LINK_LENGTH * (run - before);
		first = false;
		at[i] = {x, PITCH * before + y, h};
		x += LINK_LENGTH * std::cos (h), y -= LINK_LENGTH * std::sin (h);
	}
}

double Truck (double way)                                // how far out the carriages stand
{
	const double c = std::clamp ((way - FEED_AT.from) / (FEED_AT.to - FEED_AT.from), 0.0, 1.0) * (LINKS - 1);
	const int j = std::min (LINKS - 2, (int)c);
	return LINK_LENGTH * (Ease (c - j, SLIDE) - Ease (c - j, BACK));
}

// how far the mast's stage k (0: the outmost that moves) has run out with the hub at `up`: the inner ones first, each beginning softly
double Stage (int k, double up)
{
	const double x = up - (STAGES - 1 - k) * LIFT / STAGES, s = 0.10;
	if (k == STAGES - 1) return x;
	return x <= -s ? 0 : x >= s ? x : (x + s) * (x + s) / (4 * s);
}
}

DgvWarpRing::DgvWarpRing (VESSEL4 &v_, UINT mesh_, double mass_, double size_) : v (v_), mesh (mesh_), mass (mass_), size (size_)
{
	const VECTOR3 Y = _V(0,1,0);
	auto turned = [&](Part &p, const Hinge &h) { return Keep (new MGROUP_ROTATE (mesh, p.grp, p.n, h.at, h.axis, (float)h.angle)); };
	auto moved = [&](Part &p, double up) { return Keep (new MGROUP_TRANSLATE (mesh, p.grp, p.n, Y * up)); };
	ANIMATIONCOMPONENT_HANDLE hub = nullptr;                 // (it stands on the last stage)
	for (int k = 0; k < STAGES; k++) mast[k] = v.CreateAnimation (0), hub = v.AddAnimationComponent (mast[k], 0, 1, moved (MAST[k], LIFT));
	turn = v.CreateAnimation (0);
	for (int i = 0; i < LINKS; i++) along[i] = v.CreateAnimation (0), raised[i] = v.CreateAnimation (0.5), head[i] = v.CreateAnimation (0);
	tray = v.CreateAnimation (0), truck = v.CreateAnimation (0), posts = v.CreateAnimation (0);
	for (UINT &a : leaf) a = v.CreateAnimation (0);
	hub = v.AddAnimationComponent (turn, 0, 1, turned (HUB, TURN), hub);
	for (Leaf &l : HUB_LEAF) v.AddAnimationComponent (leaf[0], 0, 1, turned (l.part, l.hinge), hub);
	for (int s = 0; s < 2; s++) {
		Magazine &m = MAGAZINE[s];
		for (int i = 0; i < LINKS; i++) {                    // (each on the hub, not on the link before it)
			Link &l = LINK[s][i];
			ANIMATIONCOMPONENT_HANDLE on = v.AddAnimationComponent (along[i], 0, 1, Keep (new MGROUP_TRANSLATE (mesh, nullptr, 0, _V(0, 0, m.out * SPAN))), hub);
			on = v.AddAnimationComponent (raised[i], 0, 1, Keep (new MGROUP_TRANSLATE (mesh, nullptr, 0, Y * (2 * SPAN))), on);      // (0.5: at its height in the stack; an animation goes from 0 to 1 only, and the outer links go below it)
			on = v.AddAnimationComponent (head[i], 0, 1, Keep (new MGROUP_ROTATE (mesh, l.part.grp, l.part.n, l.pin, l.axis, (float)PI)), on);
			for (Leaf &f : l.leaf) v.AddAnimationComponent (leaf[i + 1], 0, 1, turned (f.part, f.hinge), on);
		}
		v.AddAnimationComponent (tray, 0, 1, moved (m.tray, PITCH * (LINKS - 1)), hub);
		v.AddAnimationComponent (truck, 0, 1, Keep (new MGROUP_TRANSLATE (mesh, m.truck.grp, m.truck.n, _V(0, 0, m.out * LINK_LENGTH))), hub);
		for (int k = 0; k < 2; k++) v.AddAnimationComponent (posts, 0, 1, turned (m.post[k], m.fold[k]), hub);
	}
	rise = v.CreateAnimation (0), tilt = v.CreateAnimation (0), reach = v.CreateAnimation (0);
	for (Boom &b : BOOM) {
		ANIMATIONCOMPONENT_HANDLE on = v.AddAnimationComponent (rise, 0, 1, moved (b.carriage, BOOM_RISE));
		on = v.AddAnimationComponent (tilt, 0, 1, turned (b.stage[0], b.tilt), on);
		for (int k = 1; k < 4; k++) v.AddAnimationComponent (reach, 0, 1, moved (b.stage[k], b.reach * k / 3), on);
	}
	const float k = (float)(LAMP_CD / 1.26e5);               // (the client's unit is sunlight)
	const COLOUR4 col = {k * LAMP[0], k * LAMP[1], k * LAMP[2], 0}, none = {0, 0, 0, 0};
	for (int i = 0; i < 6; i++) {
		lamp[i] = v.AddPointLight (LIGHT[i], LAMP_RANGE, LAMP_SIZE, 0, 1, col, col, none);
		lamp[i]->Activate (false);
	}
	v.GetPMI (body);
}

void DgvWarpRing::Pose ()
{
	const double first = FIRST_LIFT / LIFT, up = LIFT * (first * Ease (way, LIFT1_AT) + (1 - first) * Ease (way, LIFT2_AT));
	for (int k = 0; k < STAGES; k++) v.SetAnimation (mast[k], Stage (k, up) / LIFT);
	v.SetAnimation (turn, Ease (way, TURN_AT));
	Place at[LINKS];
	Feed (way, at);
	for (int i = 0; i < LINKS; i++) v.SetAnimation (along[i], at[i].along / SPAN), v.SetAnimation (raised[i], 0.5 + at[i].up / (2 * SPAN)), v.SetAnimation (head[i], at[i].head / PI);
	v.SetAnimation (tray, at[0].up / (PITCH * (LINKS - 1))), v.SetAnimation (posts, Ease (way, POSTS_AT)), v.SetAnimation (truck, Truck (way) / LINK_LENGTH);
	for (int i = 0; i <= LINKS; i++) v.SetAnimation (leaf[i], Ease (way, LEAF_AT[i]));
	v.SetAnimation (rise, Ease (way, RISE_AT)), v.SetAnimation (tilt, Ease (way, TILT_AT)), v.SetAnimation (reach, Ease (way, REACH_AT));
	const double open = std::clamp ((way - FEED_AT.from) / (FEED_AT.to - FEED_AT.from), 0.0, 1.0);
	const double k = RING_MASS / mass * RING_RADIUS2 * open * open;
	v.SetPMI (body + _V(0.35 * k, 0.65 * k, k));
	v.SetSize (std::max (size, way > 0 ? size + LIFT + (REACH + 0.4 - size) * open : size));
}

// what other ships run into: the stores in the bay, the mast and its hub, every link where it stands, the booms
void DgvWarpRing::Shape ()
{
	const VECTOR3 o = TURN.at;                               // (the mast's axis; the ship's y = o.y + 0.325)
	const double base = o.y - 0.545, first = FIRST_LIFT / LIFT, lift = LIFT * (first * Ease (way, LIFT1_AT) + (1 - first) * Ease (way, LIFT2_AT));
	const double angle = TURN.angle * Ease (way, TURN_AT), cs = std::cos (angle), sn = std::sin (angle);
	auto box = [&](VECTOR3 lo, VECTOR3 hi) {
		VECTOR3 p[8];
		for (int i = 0; i < 8; i++) p[i] = _V(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
		v.AddCollisionHull (p, 8);
	};
	auto onhub = [&](VECTOR3 p) { p -= o; return o + _V(cs * p.x + sn * p.z, p.y + lift, cs * p.z - sn * p.x); };
	v.ClearCollisionHulls ();
	box (_V(-0.93, base, o.z - 2.35), _V(0.93, base + 0.1, o.z + 2.38));
	for (int s : {-1, 1}) box (_V(s > 0 ? 0.51 : -0.93, base, o.z - 2.35), _V(s > 0 ? 0.93 : -0.51, base + 1.63, o.z + 2.38));
	box (_V(-0.31, base, o.z - 0.24), _V(0.31, base + 1.5 + lift, o.z + 0.24));
	const double top = LINK[0][LINKS - 1].pin.y, rail = 0.32 + 1.95;
	VECTOR3 p[8];
	for (int i = 0; i < 8; i++) p[i] = onhub (_V(i & 1 ? 0.52 : -0.52, top + (i & 2 ? 0.10 : 0), o.z + (i & 4 ? rail : -rail)));
	v.AddCollisionHull (p, 8);
	Place at[LINKS];
	Feed (way, at);
	for (int s = 0; s < 2; s++) for (int i = 0; i < LINKS; i++) {
		const VECTOR3 &pin = LINK[s][i].pin;
		const double ch = std::cos (at[i].head), sh = std::sin (at[i].head), leaves = Ease (way, LEAF_AT[i + 1]);
		for (int k = 0; k < 8; k++) {
			const double a = k & 1 ? LINK_LENGTH : 0, c = (k & 2 ? 1 : -1) * (k & 4 ? 0.455 + 0.08 * leaves : 0.455), n = k & 4 ? 0.138 + 0.40 * leaves : 0;      // (from its first pin)
			p[k] = onhub (_V(c, pin.y + at[i].up - a * sh + n * ch, pin.z + MAGAZINE[s].out * (at[i].along + a * ch + n * sh)));
		}
		v.AddCollisionHull (p, 8);
	}
	if (way > RISE_AT.from) for (const Boom &b : BOOM) {
		const double t = b.tilt.angle * Ease (way, TILT_AT), len = 1.6 + b.reach * Ease (way, REACH_AT);
		const VECTOR3 foot = b.tilt.at + _V(0, BOOM_RISE * Ease (way, RISE_AT), 0), to = _V(-std::sin (t), std::cos (t), 0), side = _V(to.y, -to.x, 0) * 0.05;
		for (int k = 0; k < 8; k++) p[k] = foot + to * (k & 1 ? len : 0.0) + side * (k & 2 ? 1.0 : -1.0) + _V(0, 0, k & 4 ? 0.14 : -0.14);
		v.AddCollisionHull (p, 8);
	}
	shaped = way;
}

// 0..1: how much sun falls on the ship (1: as at the Earth)
static double Sunlight (const VESSEL4 &v)
{
	VECTOR3 r, p;
	double light = 0;
	v.GetGlobalPos (r);
	const OBJHANDLE sun = oapiGetLightSource (r, &light), planet = v.GetSurfaceRef ();
	if (!sun) return 0;
	v.GetRelativePos (sun, r);
	const double d = length (r), flux = std::min (1.0, light);
	if (!planet || planet == sun) return flux;
	v.GetRelativePos (planet, p);
	const VECTOR3 to = r / -d;
	const double along = dotp (p, to);
	if (along >= 0) return flux;
	const double t = std::clamp ((length (p - to * along) - oapiGetSize (planet)) / 1e5 + 0.5, 0.0, 1.0);      // (its shadow, with a soft edge)
	return flux * t * t * (3 - 2 * t);
}

void DgvWarpRing::Glow (double simdt, double field, double energy, double work)
{
	const double dt = std::clamp (std::min (simdt, oapiGetSysStep ()), 0.0, 0.1);      // (with the flight's time, but never faster than the clock's)
	light += std::clamp (field - light, -LIGHT_SLEW * dt, LIGHT_SLEW * dt);
	const double e = light * light * (3 - 2 * light);
	const bool swells = e > 0;
	if (swells) sun = sun < 0 ? Sunlight (v) : sun + std::clamp (Sunlight (v) - sun, -0.25 * dt, 0.25 * dt);
	else sun = -1;
	const double key = e * 2 + energy + work;
	if (!swells && std::fabs (key - shown) < 0.002) return;
	shown = key;
	phase = std::fmod (phase + dt * PI2 / WAVE * (1 + WORK_WAVE * work), PI2);
	DEVMESHHANDLE dev = visual ? v.GetDevMesh (visual, mesh) : nullptr;
	MESHHANDLE tpl = v.GetMeshTemplate (mesh);
	if (dev && tpl) for (int i = 0; i <= LINKS; i++) if (MATERIAL *t = oapiMeshMaterial (tpl, GLOW[i])) {
		const double b = CHARGED * energy * (1 - e) + (SHINE_DARK + (SHINE - SHINE_DARK) * sun) * e * (1 + WORK_SHINE * work) * (1 + WAVE_DEPTH * (1 + work) * std::sin (phase - PI2 * i / (LINKS + 1)));
		MATERIAL m = *t;
		m.emissive.r = (float)(b * BLUE[0]), m.emissive.g = (float)(b * BLUE[1]), m.emissive.b = (float)(b * BLUE[2]);
		oapiSetMaterial (dev, GLOW[i], &m);
	}
	for (LightEmitter *l : lamp) l->Activate (e > 0.002), l->SetIntensity (e * (1 + WORK_LAMP * work));
}

void DgvWarpRing::Step (double simdt, OBJHANDLE ship)
{
	double field = 0, energy = 0, work = 0;                    // (work: it carries the ship)
	if (ship) oapiVesselChannel (ship, "dgv:warp:way", &way), oapiVesselChannel (ship, "dgv:warp:field", &field), oapiVesselChannel (ship, "dgv:warp:energy", &energy), oapiVesselChannel (ship, "dgv:warp:strength", &work);
	const bool moves = way != posed;
	if (moves) Pose (), posed = way;
	if (shaped < 0 || std::fabs (way - shaped) > SHAPE_STEP || (!moves && way != shaped)) Shape ();
	Glow (simdt, field, energy, work);
}

bool DgvWarpRing::ParseLine (const char *line)
{
	double w;
	int b = 0;
	if (std::sscanf (line, " RING %lf %d", &w, &b) < 1) return false;
	way = std::clamp (w, 0.0, 1.0), broken = b != 0;
	return true;
}

void DgvWarpRing::Save (FILEHANDLE scn) const 
{
	if (way <= 0 && !broken) return;
	char buf[32];
	std::snprintf (buf, sizeof buf, "%.6f %d", way, broken);
	oapiWriteScenario_string (scn, (char*)"RING", buf);
}
