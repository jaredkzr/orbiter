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
const float BLUE[3] = {0.0f, 0.70f, 1.0f}, LAMP[3] = {0.02f, 0.52f, 1.0f};
const double LAMP_CD = 3.4e4;                            // [cd] what each of the six lamps that stand for the ring throws
const double LAMP_RANGE = 40, LAMP_SIZE = 8;             // [m], [m2] (each stands for metres of ring: near it the light grows no further)
const double RING_MASS = 2700, RING_RADIUS2 = 58;        // [kg], [m2] for the moments of inertia

double Ease (double way, const Span &s) { const double u = std::clamp ((way - s.from) / (s.to - s.from), 0.0, 1.0); return u * u * (3 - 2 * u); }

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
	for (UINT &a : joint) a = v.CreateAnimation (0);
	for (UINT &a : leaf) a = v.CreateAnimation (0);
	hub = v.AddAnimationComponent (turn, 0, 1, turned (HUB, TURN), hub);
	for (Leaf &l : HUB_LEAF) v.AddAnimationComponent (leaf[0], 0, 1, turned (l.part, l.hinge), hub);
	for (auto &side : LINK) {
		ANIMATIONCOMPONENT_HANDLE on = hub;
		for (int i = 0; i < LINKS; i++) {
			on = v.AddAnimationComponent (joint[i], 0, 1, turned (side[i].part, side[i].hinge), on);
			for (Leaf &l : side[i].leaf) v.AddAnimationComponent (leaf[i + 1], 0, 1, turned (l.part, l.hinge), on);
		}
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
	for (int i = 0; i < LINKS; i++) v.SetAnimation (joint[i], Ease (way, JOINT_AT[i]));
	for (int i = 0; i <= LINKS; i++) v.SetAnimation (leaf[i], Ease (way, LEAF_AT[i]));
	v.SetAnimation (rise, Ease (way, RISE_AT)), v.SetAnimation (tilt, Ease (way, TILT_AT)), v.SetAnimation (reach, Ease (way, REACH_AT));
	const double open = std::clamp ((way - JOINT_AT[0].from) / (JOINT_AT[LINKS - 1].to - JOINT_AT[0].from), 0.0, 1.0);
	const double k = RING_MASS / mass * RING_RADIUS2 * open * open;
	v.SetPMI (body + _V(0.35 * k, 0.65 * k, k));
	v.SetSize (std::max (size, way > 0 ? size + LIFT + (REACH + 0.4 - size) * open : size));
}

// 0..1: how much sun falls on the ship (1: as at the Earth)
static double Sunlight (const VESSEL4 &v)
{
	const OBJHANDLE sun = oapiGetGbodyByIndex (0), planet = v.GetSurfaceRef ();
	if (!sun) return 0;
	VECTOR3 r, p;
	v.GetRelativePos (sun, r);
	const double d = length (r), flux = std::min (1.0, AU * AU / (d * d));
	if (!planet || planet == sun) return flux;
	v.GetRelativePos (planet, p);
	const VECTOR3 to = r / -d;
	const double along = dotp (p, to);
	if (along >= 0) return flux;
	const double t = std::clamp ((length (p - to * along) - oapiGetSize (planet)) / 1e5 + 0.5, 0.0, 1.0);      // (its shadow, with a soft edge)
	return flux * t * t * (3 - 2 * t);
}

void DgvWarpRing::Glow (double simdt, double field, double energy)
{
	const double dt = std::clamp (std::min (simdt, oapiGetSysStep ()), 0.0, 0.1);      // (with the flight's time, but never faster than the clock's)
	light += std::clamp (field - light, -LIGHT_SLEW * dt, LIGHT_SLEW * dt);
	const double e = light * light * (3 - 2 * light);
	const bool swells = e > 0;
	if (swells) sun = sun < 0 ? Sunlight (v) : sun + std::clamp (Sunlight (v) - sun, -0.25 * dt, 0.25 * dt);
	else sun = -1;
	const double key = e * 2 + energy;
	if (!swells && std::fabs (key - shown) < 0.002) return;
	shown = key;
	phase = std::fmod (phase + dt * PI2 / WAVE, PI2);
	DEVMESHHANDLE dev = visual ? v.GetDevMesh (visual, mesh) : nullptr;
	MESHHANDLE tpl = v.GetMeshTemplate (mesh);
	if (dev && tpl) for (int i = 0; i <= LINKS; i++) if (MATERIAL *t = oapiMeshMaterial (tpl, GLOW[i])) {
		const double b = CHARGED * energy * (1 - e) + (SHINE_DARK + (SHINE - SHINE_DARK) * sun) * e * (1 + WAVE_DEPTH * std::sin (phase - PI2 * i / (LINKS + 1)));
		MATERIAL m = *t;
		m.emissive.r = (float)(b * BLUE[0]), m.emissive.g = (float)(b * BLUE[1]), m.emissive.b = (float)(b * BLUE[2]);
		oapiSetMaterial (dev, GLOW[i], &m);
	}
	for (LightEmitter *l : lamp) l->Activate (e > 0.002), l->SetIntensity (e);
}

void DgvWarpRing::Step (double simdt, OBJHANDLE ship)
{
	double field = 0, energy = 0;
	if (ship) oapiVesselChannel (ship, "dgv:warp:way", &way), oapiVesselChannel (ship, "dgv:warp:field", &field), oapiVesselChannel (ship, "dgv:warp:energy", &energy);
	if (way != posed) Pose (), posed = way;
	Glow (simdt, field, energy);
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
