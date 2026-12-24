#include "DgvLoose.h"
#include "Vec.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace dgvloose;
using person::Vec;

namespace {
Vec V (const VECTOR3 &v) { return {v.x, v.y, v.z}; }
VECTOR3 W (const Vec &v) { return _V(v.x, v.y, v.z); }
person::Pose Axes (const VECTOR3 &x, const VECTOR3 &y, const VECTOR3 &z, const VECTOR3 &at)   // a thing's own axes, and where it is
{
	person::Pose p;
	const double r[9] = {x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z};
	std::copy (r, r + 9, p.R);
	p.t = V (at);
	return p;
}
VECTOR3 Axis (const person::Pose &p, int i) { return _V(p.R[i], p.R[3 + i], p.R[6 + i]); }
// loose_capybara.msh (dgv_capybara_game.py): helmet, body, feet; where its cord is tied
const std::vector<person::Ball> TOY = {{{0, 0.022, -0.0016}, 0.038}, {{0, -0.026, 0.004}, 0.026}, {{0.021, -0.038, -0.032}, 0.011}, {{-0.021, -0.038, -0.032}, 0.011}};
const Vec TOY_EYE = {0, 0.0653, 0.0028};
}

DgvLoose::DgvLoose (VESSEL4 &s) : ship (s), thing (KIND.size () + 1), away (KIND.size () + 1), put (KIND.size () + 1)
{
	for (auto &k : KIND) called.push_back (k.name);
	for (size_t i = 0; i < KIND.size (); i++) {
		person::Loose &q = thing[i];
		q.shape = KIND[i].shape, q.gyr = KIND[i].gyr, q.bounce = KIND[i].bounce;
		Stow ((int)i);
	}
	person::Loose &t = thing.back ();
	t.shape = TOY, t.gyr = 0.035, t.bounce = 0.25, t.drag = 0.35;
	t.out = t.corded = true, t.hook = HOOK, t.eye = TOY_EYE, t.cord = CORD;
	t.pose.t = HOOK - Vec {0, CORD, 0} - TOY_EYE;
}

const char *DgvLoose::Name (int i) const { return Toy (i) ? "capybara" : KIND[i].id; }
int DgvLoose::Find (const char *id) const { for (int i = 0; i < Count (); i++) if (!std::strcmp (id, Name (i))) return i; return -1; }

void DgvLoose::Stow (int i)
{
	person::Loose &q = thing[i];
	q.out = q.held = q.rests = q.passes = false, q.speed = q.spin = {};
	const bool ahead = !std::strcmp (KIND[i].id, "camera");   // (its lens out of the wall)
	q.pose = ahead ? Axes (_V(1, 0, 0), _V(0, 1, 0), _V(0, 0, 1), W (KIND[i].home)) : Axes (_V(-1, 0, 0), _V(0, 0, 1), _V(0, 1, 0), W (KIND[i].home));   // (its z up the wall, y out of it)
	away[i] = false;
	if (stowed) stowed (i);
}

void DgvLoose::Create ()
{
	auto add = [&](const std::string &name) { const UINT m = ship.AddMesh (oapiLoadMeshGlobal (("DeltaGliderV\\" + name).c_str ())); ship.SetMeshVisibilityMode (m, MESHVIS_NEVER); return m; };
	for (int i = 0; i < Count (); i++) mesh.push_back (add (std::string ("loose_") + Name (i)));
	cord = add ("loose_cord"), rack = add ("dgvp_rack");
	const COLOUR4 white = {5.0e-2f, 4.9e-2f, 4.6e-2f, 0}, none = {0, 0, 0, 0};
	beam = (LightEmitter*)ship.AddSpotLight (W (KIND[0].home), _V(0, 0, 1), 6, 0.05, 0, 1, 22 * RAD, 52 * RAD, white, white, none);
	beam->SetVisibility (LightEmitter::VIS_COCKPIT), beam->Activate (false);
}

void DgvLoose::Show (bool on)
{
	if (on != shown) {
		for (UINT m : mesh) ship.SetMeshVisibilityMode (m, on ? MESHVIS_VC : MESHVIS_NEVER);
		ship.SetMeshVisibilityMode (cord, on ? MESHVIS_VC : MESHVIS_NEVER), ship.SetMeshVisibilityMode (rack, on ? MESHVIS_VC : MESHVIS_NEVER);
	}
	shown = on;
	if (on) Put (true);
	else beam->Activate (false);
}

void DgvLoose::Calm () { for (auto &q : thing) q.speed = q.spin = {}, q.rests = false; }

void DgvLoose::Step (const person::Space &rooms, const VECTOR3 &eye, const VECTOR3 &right, const VECTOR3 &up, const VECTOR3 &dir, double own, bool lit)
{
	// what the ship's frame does to them: its weight on the ground, else what is not gravity, turned about
	VECTOR3 F, G, w, a;
	person::Field f;
	if (ship.GetWeightVector (G)) f.weight = V ((((ship.GetFlightStatus () & 1) || !ship.GetForceVector (F)) ? G : G - F) / ship.GetMass ());
	ship.GetAngularVel (w), ship.GetAngularAcc (a);        // (Orbiter's sense: a point of the ship moves by r x w)
	f.turn = V (w * -1.0), f.turnRate = V (a * -1.0);
	if (person::Len (f.weight) > 200) f.weight = f.weight * (200 / person::Len (f.weight));   // (a crash: hard enough)
	if (ship.GetFlightStatus () & 1) f.turn = f.turnRate = {};
	if (drawn > 0) drawn += own;
	field = f;
	const int toy = Count () - 1;
	if (held >= 0) {
		person::Loose &q = thing[held];
		const bool ext = !std::strcmp (Name (held), "ext");   // (upright, its nozzle ahead)
		q.passes = person::Len (q.pose.t - KIND[held].home) < 0.16;   // (out from under its straps)
		const bool cam = !std::strcmp (Name (held), "camera"), face = !std::strcmp (Name (held), "drink") || !std::strncmp (Name (held), "meal", 4);   // (its screen, its label to the eye)
		q.hand = V (eye + dir * ((cam ? 0.31 : 0.42) - 0.10 * std::min (1.0, drawn)) + right * (cam ? 0.075 : 0.17) - up * (cam ? 0.085 : 0.13));
		if (ext) q.hand = V (eye + dir * (0.50 - 0.10 * std::min (1.0, drawn)) + right * 0.20 - up * 0.25);
		// where a wall or a seat's back is in the straight way it comes along the eye's line first, which is clear: it was seen there
		if (person::Len (q.pose.t - V (eye)) > 0.30 && rooms.Crossed (q.pose.t, q.hand)) q.hand = V (eye - up * 0.06);
		// in the hand it points where the eye looks: a pen up, the torch ahead
		VECTOR3 z = !std::strcmp (Name (held), "torch") ? dir : unit (up * 0.9 + dir * 0.4 - right * 0.15), x = unit (crossp (up * -1.0 + dir * 0.3, z)), y = crossp (z, x);
		if (cam) x = right, y = up, z = dir;
		if (ext) z = up, y = dir, x = crossp (y, z);
		if (face) x = right, y = unit (dir * -1.0 + up * 0.25), z = crossp (x, y);
		const person::Pose to = Axes (x, y, z, W (q.pose.t));
		Vec turn;
		for (int k = 0; k < 3; k++) turn = turn + person::Cross (V (Axis (q.pose, k)), V (Axis (to, k)));
		q.spin = turn * 7;
	}
	person::Loose &t = thing[toy];                         // (the cord's twist: it comes round to face the seats again)
	const VECTOR3 line = unit (W (t.hook - person::Apply (t.pose, t.eye)) + _V(0, 1e-6, 0));
	const double twist = dotp (crossp (Axis (t.pose, 2) * -1.0, _V(-0.45, 0, -0.9)), line);
	if (!t.rests) t.spin = t.spin + V (line * (twist * 3 * own));
	for (auto &q : thing) person::StepLoose (q, rooms, f, own);
	const int i = Find ("torch");
	beam->Activate (shown && lit && thing[i].out);
	if (thing[i].out) {
		const VECTOR3 z = Axis (thing[i].pose, 2);
		beam->SetPosition (W (person::Apply (thing[i].pose, BEAM)) + z * 0.01), beam->SetDirection (z);
	}
	Put (false);
}

void DgvLoose::Put (bool all)
{
	auto place = [&](UINT m, const person::Pose &p, double s) { ship.SetMeshTransform (m, W (p.t), _M(p.R[0], p.R[1], p.R[2], p.R[3], p.R[4], p.R[5], p.R[6], p.R[7], p.R[8]), s); };
	for (int i = 0; i < Count (); i++) {
		const person::Pose &p = thing[i].pose;
		if (!all && !std::memcmp (&p, &put[i], sizeof p)) continue;
		place (mesh[i], put[i] = p, 1);
		if (!Toy (i)) continue;
		const VECTOR3 to = W (person::Apply (p, TOY_EYE) - HOOK);
		const double l = std::max (1e-3, length (to));
		const VECTOR3 y = to / -l, x = unit (crossp (y, std::fabs (y.z) < 0.9 ? _V(0, 0, 1) : _V(1, 0, 0)));
		place (cord, Axes (x, y, crossp (x, y), W (HOOK)), l / CORD);
	}
}

int DgvLoose::Look (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const
{
	int best = -1;
	for (double margin : {0.007, 0.022})   // (else a near miss will do)
	if (best < 0) for (int i = 0; i < Count (); i++) if (i != held) for (auto &b : thing[i].shape) {
		const VECTOR3 c = W (person::Apply (thing[i].pose, b.at)) - eye;
		const double t = dotp (c, dir), r = b.r + margin, d2 = dotp (c, c) - t * t;
		if (t <= 0 || d2 > r * r) continue;
		const double s = t - std::sqrt (r * r - d2);
		if (s < nearer) nearer = s, best = i;
	}
	return best;
}

int DgvLoose::Slot (const VECTOR3 &at) const
{
	for (size_t i = 0; i < KIND.size (); i++) if (!std::strcmp (KIND[i].id, "ext") ? std::fabs (at.x - KIND[i].home.x) < 0.07 && std::fabs (at.y - KIND[i].home.y) < 0.20 && at.z < 4.05 : std::fabs (at.x - KIND[i].home.x) < (std::strcmp (KIND[i].id, "camera") ? 0.035 : 0.062) && std::fabs (at.y - KIND[i].home.y) < 0.09 && std::fabs (at.z - KIND[i].home.z) < 0.05) return (int)i;
	return -1;
}

std::string DgvLoose::Words (int i) const { return Toy (i) ? "Give the capybara a nudge" : std::string ("Take the ") + called[i]; }
std::string DgvLoose::SlotWords (int i) const { return Out (i) ? std::string ("Put the ") + called[i] + " back" : Words (i); }

bool DgvLoose::Click (int i, const VECTOR3 &dir)
{
	person::Loose &q = thing[i];
	q.rests = false;
	if (Toy (i)) { q.speed = q.speed + V (dir * 0.45), q.spin = q.spin + Vec {0, dir.x > 0 ? 2.0 : -2.0, 0}; return true; }
	if (held >= 0) LetGo (_V(0, 0, 0));
	held = i, drawn = 0, q.out = q.held = true, away[i] = false;
	return true;
}

bool DgvLoose::Return (int i)
{
	if (i < 0 || Toy (i) || !Out (i)) return false;
	if (held == i) held = -1, drawn = 0;
	Stow (i);
	return true;
}

void DgvLoose::Lay (int i, const person::Pose &at)
{
	if (held == i) held = -1, drawn = 0;
	person::Loose &q = thing[i];
	q.out = q.held = q.rests = q.passes = false, q.speed = q.spin = {}, q.pose = at, away[i] = true;
}

bool DgvLoose::OverHeld (const VECTOR3 &eye, const VECTOR3 &dir) const
{
	if (held >= 0) for (auto &b : thing[held].shape) {
		const VECTOR3 c = W (person::Apply (thing[held].pose, b.at)) - eye;
		const double t = dotp (c, dir), r = b.r + 0.022;
		if (t > 0 && dotp (c, c) - t * t < r * r) return true;
	}
	return false;
}

void DgvLoose::Keep (double aft)
{
	for (int i = 0; i < Count (); i++) {
		const VECTOR3 p = At (i);
		if (Toy (i) || !thing[i].out || (std::fabs (p.x) < 1.8 && p.y > -1.2 && p.y < 2.2 && p.z > aft && p.z < 9.2)) continue;
		Return (i);
	}
}

void DgvLoose::LetGo (const VECTOR3 &dir)
{
	if (held < 0) return;
	person::Loose &q = thing[held];
	const double hard = drawn < 0.25 ? 0.04 : std::min (1.0, (drawn - 0.25) / 0.8) * 4.5 + 0.5;   // [m/s]
	if (person::Len (q.pose.t - KIND[held].home) < 0.10) { Return (held); return; }
	q.held = q.passes = false;
	q.speed = q.speed * 0.5 + V (dir * hard), q.spin = q.spin * 0.2 + Vec {0.35 * dir.z, 0.25, -0.35 * dir.x} * (1 + hard);
	held = -1, drawn = 0;
}

void DgvLoose::Save (FILEHANDLE scn) const
{
	for (int i = 0; i + 1 < Count (); i++) if (thing[i].out) {
		const person::Pose &p = thing[i].pose;
		char b[200];
		std::snprintf (b, sizeof b, "%s %.4f %.4f %.4f  %.4f %.4f %.4f  %.4f %.4f %.4f", Name (i), p.t.x, p.t.y, p.t.z, p.R[0], p.R[3], p.R[6], p.R[1], p.R[4], p.R[7]);
		oapiWriteScenario_string (scn, (char*)"LOOSE", b);
	}
}

bool DgvLoose::ParseLine (const char *line)
{
	char id[32];
	VECTOR3 t, x, y;
	if (std::sscanf (line, " LOOSE %31s %lf %lf %lf %lf %lf %lf %lf %lf %lf", id, &t.x, &t.y, &t.z, &x.x, &x.y, &x.z, &y.x, &y.y, &y.z) != 10) return false;
	const int i = Find (id);
	if (i < 0 || Toy (i) || !(length (x) > 0.5) || !(length (crossp (x, y)) > 0.5) || !(length (t) < 20)) return true;
	x = unit (x);
	const VECTOR3 z = unit (crossp (x, y));
	thing[i].pose = Axes (x, crossp (z, x), z, t), thing[i].out = true;
	return true;
}
