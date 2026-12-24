#include "DgvFit.h"
#include "DgvPanelSeat.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace dgvfit;
using namespace dgvseatmove;

namespace {
const double REACH = 1.15;                                  // [m]
const VECTOR3 ACROSS = {1, 0, 0};
double Ease (double s) { return s * s * (3 - 2 * s); }
bool Hit (const VECTOR3 q[4], const VECTOR3 &eye, const VECTOR3 &dir, double &dist)
{
	const VECTOR3 a = q[1] - q[0], b = q[2] - q[0], n = crossp (a, b);
	const double d = dotp (n, dir);
	if (std::fabs (d) < 1e-12) return false;
	const double t = dotp (n, q[0] - eye) / d;
	if (t <= 0) return false;
	// (inside each edge: the shades' are no rectangles)
	const VECTOR3 p = eye + dir * t, c[4] = {q[0], q[1], q[3], q[2]};
	for (int i = 0; i < 4; i++) if (dotp (crossp (c[(i + 1) % 4] - c[i], p - c[i]), n) < 0) return false;
	dist = t;
	return true;
}
// a place on a shade's quadrangle, and back
VECTOR3 On (const dgvfit::Shade &s, double u, double t) { return (s.at[0] + (s.at[1] - s.at[0]) * u) * (1 - t) + (s.at[2] + (s.at[3] - s.at[2]) * u) * t; }
void Off (const dgvfit::Shade &s, const VECTOR3 &p, double &u, double &t)
{
	u = t = 0.5;
	for (int k = 0; k < 6; k++) {
		const VECTOR3 e = p - On (s, u, t), a = On (s, 1, t) - On (s, 0, t), b = On (s, u, 1) - On (s, u, 0);
		const double aa = dotp (a, a), bb = dotp (b, b), ab = dotp (a, b), ea = dotp (e, a), eb = dotp (e, b), D = aa * bb - ab * ab;
		u += (ea * bb - eb * ab) / D, t += (eb * aa - ea * ab) / D;
	}
}
}

void DgvFit::Create (UINT seatMesh)
{
	auto add = [&](const char *name) { const UINT m = ship.AddMesh (oapiLoadMeshGlobal (name)); ship.SetMeshVisibilityMode (m, MESHVIS_NEVER); return m; };
	shades = add ("DeltaGliderV\\dgvp_shades"), fit = add ("DeltaGliderV\\dgvp_fit");
	for (int i = 0; i < NSHADE; i++) Measure (i);
	for (int i = 0; i < 2; i++) {
		turns.emplace_back (new MGROUP_ROTATE (fit, i ? VisorR : VisorL, i ? NVisorR : NVisorL, VISOR_HINGE, ACROSS, (float)VISOR_TURN));
		animVisor[i] = ship.CreateAnimation (0), ship.AddAnimationComponent (animVisor[i], 0, 1, turns.back ().get ());
	}
	// the seat: its slides on the rails, the pan on them, the back on that
	using namespace dgvseat;
	static UINT base[] = {G_PilotSlideBody, G_PilotSlideTrim}, pan[] = {G_PilotPanBody, G_PilotPanTrim, G_PilotPanPads, G_PilotPanPadsDark, G_PilotPanBelts, G_PilotPanParts},
		back[] = {G_PilotBackBody, G_PilotBackPads, G_PilotBackPadsDark, G_PilotBackBelts, G_PilotBackParts};
	ANIMATIONCOMPONENT_HANDLE on = nullptr;
	for (int i = 0; i < 3; i++) {
		MGROUP_TRANSFORM *m;
		if (i == RECLINE) turns.emplace_back (new MGROUP_ROTATE (seatMesh, back, 5, HINGE, ACROSS, (float)(LO[i] - HI[i]))), m = turns.back ().get ();   // (aft: from up to back)
		else slides.emplace_back (new MGROUP_TRANSLATE (seatMesh, i ? pan : base, i ? 6 : 2, (i ? _V(0, 1, 0) : _V(0, 0, 1)) * (HI[i] - LO[i]))), m = slides.back ().get ();
		animSeat[i] = ship.CreateAnimation (-LO[i] / (HI[i] - LO[i]));
		on = ship.AddAnimationComponent (animSeat[i], 0, 1, m, on);
	}
	UINT *rock[3] = {Rockslide, Rockheight, Rockrecline};
	for (int i = 0; i < 3; i++) {
		turns.emplace_back (new MGROUP_ROTATE (fit, rock[i], 1, PANEL + PANEL_X * ROCKER_X[i], PANEL_X, (float)(16 * RAD)));
		animRock[i] = ship.CreateAnimation (0.5), ship.AddAnimationComponent (animRock[i], 0, 1, turns.back ().get ());
	}
	slides.emplace_back (new MGROUP_TRANSLATE (fit, Rest, NRest, PANEL_Z * -0.0015));
	animRest = ship.CreateAnimation (0), ship.AddAnimationComponent (animRest, 0, 1, slides.back ().get ());
}

void DgvFit::Show (bool on)
{
	if (!on && motor) oapiAudioStop (motor), motor = 0, hum = 0;
	if (!on) hand = -1;
	shown = on;
	bool down = false;
	for (double s : shade) down |= s > 0;
	ship.SetMeshVisibilityMode (shades, (on ? MESHVIS_VC : 0) | (down ? MESHVIS_EXTERNAL : 0));
	ship.SetMeshVisibilityMode (fit, on ? MESHVIS_VC : MESHVIS_NEVER);
}

// ==============================================================
// The shades: their cloth is folded together by moving its points (the panes are no rectangles, and a shade keeps to its pane's edges)

void DgvFit::Measure (int i)
{
	const dgvfit::Shade &s = SHADE[i];
	const MESHHANDLE mesh = ship.GetMeshTemplate (shades);
	const VECTOR3 a = unit (s.at[1] - s.at[0]), down = unit (crossp (a, s.in)) * (dotp (crossp (a, s.in), s.at[2] - s.at[0]) > 0 ? 1.0 : -1.0);
	for (UINT g : {s.cloth, s.bar[0], s.bar[1]}) {
		const MESHGROUP *mg = mesh ? oapiMeshGroup (mesh, g) : nullptr;
		if (!mg) continue;
		Cloth c;
		c.group = g, c.bar = g != s.cloth;
		for (DWORD k = 0; k < mg->nVtx; k++) {
			const NTVERTEX &q = mg->Vtx[k];
			const VECTOR3 p = _V(q.x, q.y, q.z), n = _V(q.nx, q.ny, q.nz);
			Vertex v;
			v.d = dotp (p - s.at[0], s.in);
			Off (s, p - s.in * v.d, v.u, v.t);
			v.n = _V(dotp (n, a), dotp (n, down), dotp (n, s.in)), v.across = 0;
			c.v.push_back (v), c.now.push_back (q);
		}
		cloth[i].push_back (std::move (c));
	}
	drawn[i] = 1;                                         // (as modelled)
}

void DgvFit::Cloths (bool all)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, shades) : nullptr;
	if (!dev) return;
	for (int i = 0; i < NSHADE; i++) if (all || shade[i] != drawn[i]) {
		const dgvfit::Shade &s = SHADE[i];
		const VECTOR3 a = unit (s.at[1] - s.at[0]), down = unit (crossp (a, s.in)) * (dotp (crossp (a, s.in), s.at[2] - s.at[0]) > 0 ? 1.0 : -1.0);
		const double r = Roll (i);
		for (Cloth &c : cloth[i]) {
			for (size_t k = 0; k < c.v.size (); k++) {
				const Vertex &v = c.v[k];
				const VECTOR3 p = On (s, v.u, c.bar ? r + v.t - 1 : r * v.t) + s.in * v.d;
				const VECTOR3 n = c.bar ? v.n : unit (_V(v.n.x * r, v.n.y, v.n.z * r)), w = a * n.x + down * n.y + s.in * n.z;   // (the folds steeper)
				NTVERTEX &q = c.now[k];
				q.x = (float)p.x, q.y = (float)p.y, q.z = (float)p.z, q.nx = (float)w.x, q.ny = (float)w.y, q.nz = (float)w.z;
			}
			GROUPEDITSPEC ge = {};
			ge.flags = GRPEDIT_VTXCRD | GRPEDIT_VTXNML, ge.Vtx = c.now.data (), ge.nVtx = (DWORD)c.now.size ();
			oapiEditMeshGroup (dev, c.group, &ge);
		}
		drawn[i] = shade[i];
	}
}

double DgvFit::Closed () const
{
	double all = 0, shut = 0;
	for (int i = 0; i < NSHADE; i++) { const dgvfit::Shade &s = SHADE[i]; const double A = length (crossp (s.at[1] - s.at[0], s.at[2] - s.at[0])); all += A, shut += A * shade[i]; }
	return shut / all;
}

// ==============================================================
// The pilot's hands

void DgvFit::Quad (int i, VECTOR3 q[4]) const
{
	if (i < VISORS) {                                       // from its case to its bar and tab
		const dgvfit::Shade &s = SHADE[i];
		const double t = Roll (i) + 0.03 / length (s.at[2] - s.at[0]);
		for (int k = 0; k < 4; k++) q[k] = On (s, k & 1, k & 2 ? t : -0.10) + s.in * 0.04;
	} else if (i < ROCKERS) {
		const double a = visor[i - VISORS] * VISOR_TURN, x0 = i == VISORS ? -VISOR_X1 : VISOR_X0, x1 = i == VISORS ? -VISOR_X0 : VISOR_X1;
		const VECTOR3 d = _V(0, VISOR_STOWED.y * cos (a) - VISOR_STOWED.z * sin (a), VISOR_STOWED.z * cos (a) + VISOR_STOWED.y * sin (a)), o = VISOR_HINGE, e = o + d * VISOR_H;
		q[0] = o + _V(x0, 0, 0), q[1] = o + _V(x1, 0, 0), q[2] = e + _V(x0, 0, 0), q[3] = e + _V(x1, 0, 0);
	} else {
		const bool rest = i == REST;
		const int k = (i - ROCKERS) / 2;
		const double x = rest ? 0 : ROCKER_X[k], w = rest ? 0.008 : 0.6 * ROCKER_W, y0 = rest ? REST_Y - 0.006 : i & 1 ? 0 : -0.55 * ROCKER_H, y1 = rest ? REST_Y + 0.006 : i & 1 ? 0.55 * ROCKER_H : 0;
		static_assert (ROCKERS % 2 == 1, "the halves' order");   // (odd: the upper half)
		const VECTOR3 c = PANEL + PANEL_Z * 0.006 + PANEL_X * x;
		for (int n = 0; n < 4; n++) q[n] = c + PANEL_X * (n & 1 ? w : -w) + PANEL_Y * (n & 2 ? y0 : y1);
	}
}

bool DgvFit::Near (int i, const VECTOR3 &eye) const
{
	VECTOR3 q[4];
	Quad (i, q);
	return length ((q[0] + q[1] + q[2] + q[3]) * 0.25 - eye) < REACH;
}

int DgvFit::Look (const VECTOR3 &eye, const VECTOR3 &dir, double &dist) const
{
	int best = -1;
	for (int i = 0; i < NTHING; i++) {
		VECTOR3 q[4];
		double d;
		Quad (i, q);
		if (Hit (q, eye, dir, d) && d < dist && d < REACH) dist = d, best = i;
	}
	return best;
}

std::string DgvFit::Words (int i) const
{
	if (i < 0 || i >= NTHING) return "";
	if (i < VISORS) return shadeTo[i] > 0.5 ? "Raise the shade (hold: draw it)" : "Lower the shade (hold: draw it)";
	if (i < ROCKERS) return visorTo[i - VISORS] > 0.4 ? "Stow the visor (hold: tilt it)" : "Lower the visor (hold: tilt it)";
	static const char *const W[6] = {"Seat ahead", "Seat aft", "Seat up", "Seat down", "Back upright", "Lean back"};
	return i == REST ? "Seat to neutral" : W[i - ROCKERS];
}

bool DgvFit::Meets (int i, const VECTOR3 &eye, const VECTOR3 &dir, VECTOR3 &at, double &dist) const
{
	const dgvfit::Shade &s = SHADE[i];
	const double d = dotp (dir, s.in);
	if (std::fabs (d) < 1e-6) return false;
	dist = dotp (s.at[0] + s.in * SHADE_IN - eye, s.in) / d;
	at = eye + dir * dist - s.in * SHADE_IN;
	return dist > 0;
}

void DgvFit::LetGo ()
{
	if (hand >= 0 && hand < ROCKERS && handFor < 0.3) {
		if (hand < VISORS) shadeTo[hand] = shadeTo[hand] > 0.5 ? 0 : 1;
		else visorTo[hand - VISORS] = visorTo[hand - VISORS] > 0.4 ? 0 : 1;
		oapiAudioClick (1);
	}
	if (hand == REST) resting = true;
	hand = -1;
}

void DgvFit::Step (double dt, const VECTOR3 &eye, const VECTOR3 &dir)
{
	if (!shown) return;
	auto to = [](double &v, double goal, double most) { const double d = goal - v; v = std::fabs (d) <= most ? goal : v + (d > 0 ? most : -most); };
	if (hand >= 0) handFor += dt;
	const bool holds = hand >= 0 && handFor >= 0.3;
	bool some = false;
	for (int i = 0; i < NSHADE; i++) {
		if (hand == i && holds) {                           // its bar goes with the pointer
			VECTOR3 p;
			double d, u, t;
			if (Meets (i, eye, dir, p, d) && d < 3) Off (SHADE[i], p, u, t), shadeTo[i] = std::clamp ((t - ROLLED) / (1 - ROLLED), 0.0, 1.0);
		}
		to (shade[i], shadeTo[i], dt * (hand == i && holds ? 4 : 0.9));
		some |= shade[i] != drawn[i];
	}
	if (some) Cloths (false), Show (true);
	for (int i = 0; i < 2; i++) {
		const double was = visor[i];
		if (hand == VISORS + i && holds) {                  // it points where the pointer meets the plane it turns in: up or down before the eye
			const double y = eye.y + (VISOR_HINGE.z - eye.z) * dir.y / std::max (0.2, dir.z) - VISOR_HINGE.y;
			visorTo[i] = std::clamp (0.35 - y / 0.15 * 0.65, 0.0, 1.0);
		}
		to (visor[i], visorTo[i], dt * (hand == VISORS + i && holds ? 3 : 1.6));
		if (visor[i] != was) ship.SetAnimation (animVisor[i], visor[i]);
	}
	// the seat
	bool moves = false;
	const int k = hand >= ROCKERS && hand < REST ? (hand - ROCKERS) / 2 : -1;
	if (k >= 0) resting = false;
	bool home = true;
	for (int i = 0; i < 3; i++) {
		const double was = seat[i], sign = ((hand - ROCKERS) & 1 ? -1 : 1) * (i == RECLINE ? -1 : 1);
		if (i == k) seat[i] = std::clamp (seat[i] + sign * RATE[i] * dt, LO[i], HI[i]);
		else if (resting) to (seat[i], 0, RATE[i] * dt), home &= seat[i] == 0;
		if (seat[i] != was) moves = true, ship.SetAnimation (animSeat[i], (seat[i] - LO[i]) / (HI[i] - LO[i]));
		const double t = i == k ? ((hand - ROCKERS) & 1 ? -1 : 1) : 0, before = tilt[i];
		to (tilt[i], t, dt * 14);
		if (tilt[i] != before) ship.SetAnimation (animRock[i], 0.5 + 0.5 * tilt[i]);
	}
	if (home) resting = false;
	ship.SetAnimation (animRest, hand == REST ? 1 : 0);
	hum += std::min (1.0, dt / 0.08) * ((moves ? 0.010 * AUDIO_LEVEL_PA / 0.1 : 0) - hum);
	if (hum > 1e-5 && !motor) motor = oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Generated/event_servo.flac", hum, true);
	else if (motor && hum > 1e-5) oapiAudioSet (motor, hum, -1);
	else if (motor) oapiAudioStop (motor), motor = 0;
}

VECTOR3 DgvFit::EyeShift () const
{
	const double y = 1.170 - HINGE.y, z = 5.750 - HINGE.z, c = cos (seat[RECLINE]), s = sin (seat[RECLINE]);   // (the head leans back with it)
	return _V(0, y * c + z * s - y, z * c - y * s - z) + SeatShift ();
}

// ==============================================================

bool DgvFit::Set (const std::string &name, double v)
{
	for (int i = 0; i < NSHADE; i++) if (name == std::string ("shade:") + SHADE[i].id) { shade[i] = shadeTo[i] = std::clamp (v, 0.0, 1.0); Cloths (false); Show (shown); return true; }
	for (int i = 0; i < 2; i++) if (name == (i ? "visor:R" : "visor:L")) { visor[i] = visorTo[i] = std::clamp (v, 0.0, 1.0); ship.SetAnimation (animVisor[i], visor[i]); return true; }
	const char *S[3] = {"seat:slide", "seat:height", "seat:recline"};
	for (int i = 0; i < 3; i++) if (name == S[i]) { seat[i] = std::clamp (v, LO[i], HI[i]); ship.SetAnimation (animSeat[i], (seat[i] - LO[i]) / (HI[i] - LO[i])); return true; }
	return false;
}

bool DgvFit::Get (const std::string &name, double &v) const
{
	for (int i = 0; i < NSHADE; i++) if (name == std::string ("shade:") + SHADE[i].id) { v = shade[i]; return true; }
	for (int i = 0; i < 2; i++) if (name == (i ? "visor:R" : "visor:L")) { v = visor[i]; return true; }
	const char *S[3] = {"seat:slide", "seat:height", "seat:recline"};
	for (int i = 0; i < 3; i++) if (name == S[i]) { v = seat[i]; return true; }
	return false;
}

void DgvFit::Save (FILEHANDLE scn) const
{
	char b[160];
	if (seat[0] || seat[1] || seat[2]) std::snprintf (b, sizeof b, "%.4f %.4f %.4f", seat[0], seat[1], seat[2]), oapiWriteScenario_string (scn, (char*)"SEAT", b);
	if (visorTo[0] > 0 || visorTo[1] > 0) std::snprintf (b, sizeof b, "%.3f %.3f", visorTo[0], visorTo[1]), oapiWriteScenario_string (scn, (char*)"VISORS", b);
	std::string s;
	bool any = false;
	for (double d : shadeTo) std::snprintf (b, sizeof b, "%s%.3f", s.empty () ? "" : " ", d), s += b, any |= d > 0;
	if (any) oapiWriteScenario_string (scn, (char*)"SHADES", (char*)s.c_str ());
}

bool DgvFit::ParseLine (const char *line)
{
	const struct { const char *tag; int n; } L[3] = {{"SEAT ", 3}, {"VISORS ", 2}, {"SHADES ", NSHADE}};
	for (int k = 0; k < 3; k++) if (!std::strncmp (line, L[k].tag, std::strlen (L[k].tag))) {
		double v[NSHADE];
		const char *s = line + std::strlen (L[k].tag);
		for (int i = 0; i < L[k].n; i++) {
			char *e;
			v[i] = std::strtod (s, &e);
			if (e == s || !std::isfinite (v[i])) return true;   // (makes no sense: all as built)
			s = e;
		}
		static const char *const N[3] = {"seat:slide", "seat:height", "seat:recline"};
		for (int i = 0; i < L[k].n; i++) Set (k == 0 ? N[i] : k == 1 ? (i ? "visor:R" : "visor:L") : std::string ("shade:") + SHADE[i].id, v[i]);
		return true;
	}
	return false;
}
