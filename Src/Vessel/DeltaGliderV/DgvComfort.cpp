#include "DgvComfort.h"
#include "DeltaGliderV.h"
#include "DgvSafety.h"
#include "DgvPayloadMesh.h"
#include "Vec.h"
#include <cstdio>
#include <cstring>
#include <filesystem>

using namespace dgvloose;
using person::Vec;

namespace {
Vec V (const VECTOR3 &v) { return {v.x, v.y, v.z}; }
VECTOR3 W (const Vec &v) { return _V(v.x, v.y, v.z); }
const double ONE_PA = AUDIO_LEVEL_PA / 0.1;              // the level of 1 Pa for a file at -20 dBFS
const struct { const char *file, *title; } TRACK[DgvComfort::NTRACK] = {{"prelude", "PRELUDE IN C"}, {"slow_orbit", "SLOW ORBIT"}, {"night_side", "NIGHT SIDE"}, {"long_coast", "LONG COAST"}};
const char *const MENU[3] = {"Chicken with rice", "Vegetable curry", "Oats with berries"};
const int BITES = 4, SIPS = 10, MAX_DROPS = 10, MAX_PHOTOS = 6;
const double MEAL = 1.0 / 3;                             // [person days]
const double ROOM = 21, WARM = 60, HOT = 68;             // [°C]
const double DROP = 0.011;                               // [m] squeezed out
const int LW = 720, LH = 480, PW = 1440, PH = 960;       // the camera's screen; a photograph
const int CW = 512, CH = 420;                            // a card on the board, with its margin
const int AW = 1024, AH = 512;                           // the audio panels' texture (dgv_comfort.py audio)
const double FOV = 40 * RAD;                             // the camera's, upright, when the eye does not look closer than that

// where a hand reaches in the living module, in the ship's frame
struct Box { double x0, x1, y0, y1, z0, z1; bool Has (const VECTOR3 &p) const { return p.x > x0 && p.x < x1 && p.y > y0 && p.y < y1 && p.z > z0 && p.z < z1; } };
const Box WARMER = {0.385, 0.80, -0.42, 0.045, 1.93, 2.41}, LOCKER = {0.585, 0.99, 0.65, 1.02, 2.365, 2.70};
person::Pose Tray () { person::Pose p; const double r[9] = {0, 0, -1, 0, 1, 0, 1, 0, 0}; std::copy (r, r + 9, p.R); p.t = {0.500, -0.236, 2.163}; return p; }   // on the warmer's tray, its label up

double Chan (OBJHANDLE h, const char *c) { double v = 0; return h && oapiVesselChannel (h, c, &v) ? v : 0; }

std::string Date (double mjd, bool file)
{
	const double day = mjd + 0.5 / 86400;
	int s = (int)((day - std::floor (day)) * 86400);
	int l = (int)std::floor (day) + 2400001 + 68569, n = 4 * l / 146097;      // (Fliegel and Van Flandern)
	l -= (146097 * n + 3) / 4;
	const int i = 4000 * (l + 1) / 1461001;
	l -= 1461 * i / 4 - 31;
	const int j = 80 * l / 2447, d = l - 2447 * j / 80, m = j + 2 - 12 * (j / 11), y = 100 * (n - 49) + i + j / 11;
	static const char *const MON[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
	char b[64];
	if (file) std::snprintf (b, sizeof b, "%04d-%02d-%02d %02d.%02d.%02d", y, m, d, s / 3600, s / 60 % 60, s % 60);
	else std::snprintf (b, sizeof b, "%d %s %d, %02d:%02d", d, MON[m - 1], y, s / 3600, s / 60 % 60);
	return b;
}
}

DgvComfort::DgvComfort (DeltaGliderV &s, DgvLoose &l) : ship (s), loose (l), first (l.Find ("meal1")), drink (l.Find ("drink")), camera (l.Find ("camera"))
{
	loose.stowed = [this](int i) { Returned (i); };
}

DgvComfort::~DgvComfort ()
{
	Silence ();
	for (SURFHANDLE s : {audio, live, cards, next.pic}) if (s) oapiDestroySurface (s);
	for (auto &p : photo) if (p.pic) oapiDestroySurface (p.pic);
}

void DgvComfort::Create ()
{
	auto add = [&](const char *name) { const UINT m = ship.AddMesh (oapiLoadMeshGlobal ((std::string ("DeltaGliderV\\") + name).c_str ())); ship.SetMeshVisibilityMode (m, MESHVIS_NEVER); return m; };
	comfort = add ("dgvp_comfort"), board = add ("dgvp_board");
	for (int i = 0; i < MAX_DROPS; i++) dropMesh.push_back (add ("loose_water"));
}

void DgvComfort::Group (UINT mesh, unsigned group, bool show)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
	if (!dev) return;
	GROUPEDITSPEC ge = {};
	ge.flags = show ? GRPEDIT_DELUSERFLAG : GRPEDIT_ADDUSERFLAG, ge.UsrFlag = 0x2;
	oapiEditMeshGroup (dev, group, &ge);
}

bool DgvComfort::Power () const { return ship.Host ().Active () && ship.Host ().Sys ().Elec ().LoadPowered ("avionics"); }

void DgvComfort::Show (bool on)
{
	shown = on;
	ship.SetMeshVisibilityMode (comfort, on ? MESHVIS_VC : MESHVIS_NEVER);
	ship.SetMeshVisibilityMode (board, on && room ? MESHVIS_VC : MESHVIS_NEVER);
	if (!on) {
		for (UINT m : dropMesh) ship.SetMeshVisibilityMode (m, MESHVIS_NEVER);
		drops.clear ();                                      // (it dries while nobody looks)
	}
}

void DgvComfort::Step (const person::Space *rooms, const Eye &eye, OBJHANDLE module, double own)
{
	sight = eye;
	if (module != room) room = module, ship.SetMeshVisibilityMode (board, shown && room ? MESHVIS_VC : MESHVIS_NEVER), source = room ? source : 0;
	Sound (eye, module, own);
	Meals (module, own);
	Pictures (eye);
	if (rooms && shown) Water (*rooms, eye, module, own);
	if (!visual) return;
	DrawAudio ();
	if (!set) {
		const DEVMESHHANDLE a = ship.GetDevMesh (visual, comfort), b = ship.GetDevMesh (visual, board), c = ship.GetDevMesh (visual, loose.Mesh (camera));
		if (!live) live = oapiCreateSurfaceEx (LW, LH, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET);
		if (!cards) cards = oapiCreateSurfaceEx (3 * CW, 2 * CH, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
		if (!a || !b || !c || !audio || !live || !cards) return;
		oapiSetTexture (a, AUDIO_TEX[0], audio), oapiSetTexture (b, AUDIO_TEX[1], audio), oapiSetTexture (b, PHOTO_TEX, cards), oapiSetTexture (c, CAMERA_TEX, live);
		set = true, onBoard = -1;
		for (auto &m : meal) m.shown = -1;
	}
	if (onBoard != (int)photo.size ()) DrawBoard ();
}

// ==============================================================
// Music and the call

const char *DgvComfort::Title () const { return TRACK[track].title; }
double DgvComfort::At () const { return near_ ? std::max (0.0, oapiAudioCursor (near_)) : 0; }

void DgvComfort::Silence ()
{
	if (near_) oapiAudioStop (near_);
	if (far_) oapiAudioStop (far_);
	near_ = far_ = 0;
}

void DgvComfort::Start (int t)
{
	Silence ();
	track = (t % NTRACK + NTRACK) % NTRACK;
	const std::string f = std::string ("Sound/Cabin/") + TRACK[track].file;
	near_ = oapiAudioPlayOn (AUDIO_BUS_COCKPIT, (f + ".mp3").c_str (), 0, false);
	far_ = oapiAudioPlayOn (AUDIO_BUS_COCKPIT, (f + "_far.mp3").c_str (), 0, false);
}

void DgvComfort::Press (int key, int panel)
{
	if (!Power ()) return;
	const auto skip = [this](int by) { if (playing) Start (track + by); else track = (track + by + NTRACK) % NTRACK; };
	switch (key) {
	case PREV: if (playing && At () > 4) Start (track); else skip (-1); break;
	case NEXT: skip (1); break;
	case PLAY:
		playing = !playing, source = panel;
		if (playing) Start (track); else Silence ();
		break;
	case SOFTER: volume = std::max (0, volume - 1); break;
	case LOUDER: volume = std::min (6, volume + 1); break;
	case CALL: {
		if (oapiGetSysTime () < callUntil) return;
		// what the pilot has to say at this moment of the flight
		double pe = 0;
		VECTOR3 v = {0, 0, 0};
		const OBJHANDLE body = ship.GetPeDist (pe);
		ship.GetAirspeedVector (FRAME_HORIZON, v);
		const bool burn = ship.GetThrusterGroupLevel (THGROUP_MAIN) > 0.05 || ship.GetThrusterGroupLevel (THGROUP_HOVER) > 0.05, orbit = body && pe - oapiGetSize (body) > 80e3;
		const char *file, *text;
		if (ship.GroundContact () && ship.GetGroundspeed () < 1 && !burn) {
			if (ship.MissionTime () > 0) file = "Cabin Landed", text = "We have landed. You may leave your seats.";
			else file = "Cabin Seat Belts", text = "Seat belts, please. We are leaving shortly.";
		} else if (burn || ship.GroundContact ()) file = "Cabin Stay Seated", text = "Please stay in your seats. The engines are running.";
		else if (orbit || !body || v.y > 0) {
			if (weightlessTold && room) file = "Cabin Meal", text = "Dinner is ready in the living module.";
			else file = "Cabin Weightless", text = "You may leave your seats now. Mind the things that float.";
			weightlessTold = !weightlessTold;
		} else if (ship.GetAltitude () > 30e3) file = "Cabin Entry", text = "Everyone to your seats, please. We are about to enter the atmosphere.";
		else file = "Cabin Landing", text = "Seat belts, please. We are landing shortly.";
		callFile = file, callText = text, calledAt = oapiGetSysTime (), callUntil = calledAt + 7;
		if (oapiCameraInternal ()) oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Cabin/chime.flac", 0.05 * ONE_PA, false);
		break; }
	}
	oapiAudioClick (2);
}

int DgvComfort::KeyAt (const VECTOR3 &p) const
{
	for (int s = 0; s < (room ? 2 : 1); s++) for (int k = 0; k < NKEY; k++) {
		const VECTOR3 d = p - W (AUDIO_KEY[s][k]);
		if (std::fabs (d.x) < 0.0146 && std::fabs (d.y) < 0.021 && std::fabs (d.z) < 0.02) return s * NKEY + k;
	}
	return -1;
}

const char *DgvComfort::KeyWords (int k) const
{
	static const char *const W_[NKEY] = {"Previous piece", "Play music", "Next piece", "Softer", "Louder", "Call the cabin"};
	return k % NKEY == PLAY && playing ? "Stop the music" : W_[k % NKEY];
}

void DgvComfort::Sound (const Eye &eye, OBJHANDLE module, double own)
{
	const double now = oapiGetSysTime ();
	const bool inside = oapiCameraInternal () && oapiGetFocusObject () == ship.GetHandle ();
	if (!callFile.empty () && now - calledAt > 1.6) {
		if (inside) oapiAudioPlayOn (AUDIO_BUS_COCKPIT, ("Sound/Voice/" + callFile + ".flac").c_str (), 0.06 * ONE_PA, false), ship.Notice (callText);
		callFile.clear ();
	}
	if (!playing) return;
	if (!Power ()) { playing = false, Silence (); return; }
	if (near_ && !oapiAudioPlaying (near_)) Start (track + 1);
	// from the speaker to the ear: through the open doors as it is, through the shut ones the lows only
	const VECTOR3 at = W (SPEAKER[source]), to = at - eye.at;
	const double lo = std::min (at.z, eye.at.z), hi = std::max (at.z, eye.at.z), d = length (to);
	double open = 1;
	auto door = [&](double z, double pos) { if (lo < z && hi > z) open *= std::clamp (pos * 1.5, 0.0, 1.0); };
	door (3.9, ship.Lock ().Pos (osys::Airlock::INNER)), door (2.9, ship.Lock ().Pos (osys::Airlock::OUTER)), door (6.95, ship.NoseHatch (osys::Airlock::INNER));
	const double air = std::clamp (ship.Host ().Sys ().Air ().Pressure ("cabin") / 101325.0, 0.0, 1.2), duck = now < callUntil ? 0.25 : 1;
	const double loud = !inside || !volume ? 0 : 0.012 * std::pow (1.75, volume) * air * duck / std::sqrt (std::max (0.4, d)) * ONE_PA;   // (volume 3, a metre away: 0.064 Pa, 70 dB)
	const double pan = d > 0.05 ? 0.6 * dotp (to / d, eye.right) : 0;
	if (near_) oapiAudioSet (near_, loud * open, -1), oapiAudioPan (near_, pan);
	if (far_) oapiAudioSet (far_, loud * (1 - open) * 0.8, -1), oapiAudioPan (far_, pan * 0.5);
	if (inside && volume) oapiAudioMusicHold (2);        // (not two musics at once)
}

void DgvComfort::DrawAudio ()
{
	const bool power = Power ();
	const int s = (int)At ();
	const std::string call = Calling (), now = power ? std::to_string (track) + (playing ? "p" : "s") + std::to_string (volume) + "/" + std::to_string (playing ? s : 0) + call : "-";
	if (!audio) audio = oapiCreateSurfaceEx (AW, AH, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD), audioShown.clear ();
	if (!audio || now == audioShown) return;
	oapi::Sketchpad *skp = oapiGetSketchpad (audio);
	if (!skp) return;
	audioShown = now;
	{
		using D = DgvDraw;
		D d (skp, fonts, 0, 0, AW, AH, 1);
		const DWORD ink = D::RGB_ (190, 226, 236), dim = D::RGB_ (70, 100, 112), lit = D::RGB_ (120, 230, 150);
		d.Box (-1, -1, AW + 2, AH + 2, D::BLACK);
		if (power) {
			d.Box (0, 0, 768, 240, D::RGB_ (5, 18, 24));
			if (!call.empty ()) d.Text (384, 105, "CABIN CALL", 62, D::AMBER), d.Text (384, 180, "microphone open", 44, ink, 0, false);
			else {
				char b[32];
				std::snprintf (b, sizeof b, "%d:%02d", s / 60, s % 60);
				d.Text (28, 84, Title (), 60, playing ? lit : ink, -1);
				d.Text (28, 160, std::to_string (track + 1) + " / " + std::to_string ((int)NTRACK), 46, dim, -1, false);
				d.Text (740, 160, playing ? b : "STOPPED", 46, playing ? ink : dim, 1, false);
			}
			for (int i = 0; i < 6; i++) d.Box (28 + 119 * i, 196, 109, 16, i < volume ? lit : D::RGB_ (24, 44, 52));
			for (int i = 0; i < NKEY; i++) {
				const double x = 128 * i + 64, y = 256 + 80;
				const bool on = (i == PLAY && playing) || (i == CALL && !call.empty ());
				d.Box (128 * i, 256, 128, 160, on ? D::RGB_ (24, 66, 42) : D::RGB_ (15, 18, 21));
				const DWORD c = on ? lit : ink;
				auto tri = [&](double at, double s) { d.Fill ({D::P (at - s * 20, y - 30), D::P (at + s * 24, y), D::P (at - s * 20, y + 30)}, c); };
				if (i == PLAY && playing) d.Box (x - 25, y - 25, 50, 50, c);
				else if (i == PLAY) tri (x, 1);
				else if (i == PREV || i == NEXT) { const double s = i == NEXT ? 1 : -1; tri (x - s * 8, s), d.Box (x + s * 24 - 5, y - 30, 10, 60, c); }
				else if (i == CALL) d.Text (x, y + 15, "CALL", 42, on ? D::AMBER : c);
				else { d.Box (x - 28, y - 5, 56, 10, c); if (i == LOUDER) d.Box (x - 5, y - 28, 10, 56, c); }
			}
		}
	}
	oapiReleaseSketchpad (skp);
}

// ==============================================================
// Meals, and the pouch

std::string DgvComfort::Name (int i) const
{
	const int m = MealOf (i);
	return m >= 0 && !meal[m].bites ? "empty packet" : KIND[i].name;
}

void DgvComfort::Returned (int i)
{
	if (i == drink) sips = SIPS;
	const int m = MealOf (i);
	if (m < 0) return;
	meal[m].warmer = false;
	double food = 0;
	if (meal[m].bites || !ship.Host ().Channel ("sys:store:food", food) || food < MEAL) return;   // (no food left: the empty packet stays)
	meal[m] = Meal ();
}

std::string DgvComfort::HeldWords () const
{
	const int h = loose.Held (), i = MealOf (h);
	if (h < 0) return "";
	if (h == drink) return !sips ? "" : weight > 0.5 ? "Take a sip" : "Squeeze out a drop";
	if (h == camera) return "Let go of the camera (hold: throw it)";
	if (i < 0) return "";
	const Meal &m = meal[i];
	if (!m.open) return "Open the packet";
	return !m.bites ? "" : m.temp > 48 ? "Eat (hot)" : m.temp > 30 ? "Eat (lukewarm)" : "Eat (cold)";
}

bool DgvComfort::UseHeld ()
{
	const int h = loose.Held (), i = MealOf (h);
	if (h < 0 || h == camera || HeldWords ().empty ()) return false;
	if (h == drink) {
		sips--;
		const person::Pose &p = loose.Thing (h).pose;
		if (weight > 0.5) { if (!sips) ship.Notice ("The pouch is empty: its place in the rack or the galley's tap fills it"); }
		else Spill (W (person::Apply (p, {0, 0.010, 0.100 + DROP})), _V(p.R[2], p.R[5], p.R[8]) * 0.10, DROP);
		return true;
	}
	Meal &m = meal[i];
	if (!m.open) { m.open = true; oapiAudioClick (1); return true; }
	if (m.bites == BITES) ship.Notice (std::string (MENU[i]) + (m.temp > 48 ? ": hot, and good" : m.temp > 30 ? ": lukewarm" : ": cold, but it will do"));
	m.bites--;
	if (ship.Host ().Active ()) ship.Host ().Sys ().Air ().Eat (MEAL / BITES);
	if (!m.bites) loose.Call (h, "empty packet");
	return true;
}

bool DgvComfort::CameraHeld () const { return loose.Held () == camera; }

std::string DgvComfort::PlaceWords (const VECTOR3 &p) const
{
	const int h = loose.Held (), i = MealOf (h);
	if (!room) return "";
	if (WARMER.Has (p) && i >= 0 && meal[i].bites && Chan (room, "at:Warmer") > 0.8) {
		for (auto &m : meal) if (m.warmer) return "";
		return "Put the meal into the warmer";
	}
	if (LOCKER.Has (p) && h < 0 && Chan (room, "at:Over2") > 0.8) for (int k = 0; k < 3; k++) if (!loose.Out (first + k) && meal[k].bites) return std::string ("Take a meal: ") + KIND[first + k].name;
	if (h == drink && sips < SIPS && length (p - (dgvliving::TAP + dgvliving::ORIGIN)) < 0.22) return "Fill the pouch";
	return "";
}

bool DgvComfort::UsePlace (const VECTOR3 &p)
{
	const std::string s = PlaceWords (p);
	if (s.empty ()) return false;
	if (s[0] == 'F') { sips = SIPS; oapiAudioClick (1); return true; }
	if (s[0] == 'P') { const int i = MealOf (loose.Held ()); loose.Lay (loose.Held (), Tray ()); meal[i].warmer = true, meal[i].told = false; return true; }
	for (int k = 0; k < 3; k++) if (!loose.Out (first + k) && meal[k].bites) {
		loose.Click (first + k, _V(0, 0, 0));
		loose.Thing (first + k).pose.t = V (p + _V(-0.10, 0, 0));
		return true;
	}
	return false;
}

void DgvComfort::Meals (OBJHANDLE module, double own)
{
	const bool heat = module && Power () && Chan (module, "at:Warmer") < 0.05 && Chan (ship.GetHandle (), "sys:load:module_env") > 0;
	for (int i = 0; i < 3; i++) {
		Meal &m = meal[i];
		if (m.warmer && (loose.Held () == first + i || !loose.Out (first + i) || !module)) {   // (taken out; or the module has gone, and it is back in the rack)
			if (!module && loose.Held () != first + i) loose.Return (first + i);
			m.warmer = false;
		}
		const bool on = m.warmer && heat;
		m.temp += ((on ? HOT : ROOM) - m.temp) * (1 - std::exp (-own / (on ? 14 : 900)));   // (warm in half a minute; cold in half an hour)
		if (on && m.temp > WARM && !m.told) {
			m.told = true;
			if (oapiCameraInternal ()) oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Cabin/chime.flac", 0.02 * ONE_PA, false);
			ship.Notice (std::string (MENU[i]) + ": warm");
		}
		const int look = m.open | (m.bites > 0) << 1;
		if (look == m.shown || !visual || !set) continue;
		m.shown = look;
		const bool part[3] = {!m.open, m.open, m.open && m.bites > 0};
		for (int k = 0; k < 3; k++) for (unsigned g : MEAL_GROUP[i][k]) Group (loose.Mesh (first + i), g, part[k]);
		loose.Call (first + i, Name (first + i));
	}
}

// ==============================================================
// Water: drops that hang in the air, wobble, run together, and are poked apart

void DgvComfort::Spill (const VECTOR3 &at, const VECTOR3 &speed, double r)
{
	if ((int)drops.size () >= MAX_DROPS) return;
	Drop d;
	d.q.shape = {{{0, 0, 0}, r}}, d.q.gyr = 0.6 * r, d.q.bounce = 0.25, d.q.rub = 0.2, d.q.drag = 0.35, d.q.out = true;
	d.q.pose.t = V (at), d.q.speed = V (speed), d.swing = 0.30;
	const VECTOR3 y = length (speed) > 1e-3 ? unit (speed) : _V(0, 1, 0), x = unit (crossp (y, std::fabs (y.z) < 0.9 ? _V(0, 0, 1) : _V(1, 0, 0))), z = crossp (x, y);   // (it swings along its way out)
	const double R[9] = {x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z};
	std::copy (R, R + 9, d.q.pose.R);
	drops.push_back (d);
}

int DgvComfort::DropAt (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const
{
	int best = -1;
	for (int i = 0; i < (int)drops.size (); i++) {
		const VECTOR3 c = W (drops[i].q.pose.t) - eye;
		const double t = dotp (c, dir), r = drops[i].q.shape[0].r + 0.008;
		if (t > 0 && t < nearer && dotp (c, c) - t * t < r * r) nearer = t, best = i;
	}
	return best;
}

std::string DgvComfort::DropWords (int i) const { return length (W (drops[i].q.pose.t) - sight.at) < 0.45 && drops[i].q.shape[0].r < 0.022 ? "Drink the drop" : "Poke the water"; }

void DgvComfort::TouchDrop (int i, const VECTOR3 &dir)
{
	Drop &d = drops[i];
	if (DropWords (i)[0] == 'D') { drops.erase (drops.begin () + i); return; }
	const double r = d.q.shape[0].r;
	d.q.rests = false;
	if (r < 0.010 || (int)drops.size () >= MAX_DROPS) { d.q.speed = d.q.speed + V (dir * 0.15), d.swing = std::max (d.swing, 0.3); return; }
	const VECTOR3 side = unit (sight.right + sight.up * 0.3), at = W (d.q.pose.t), v = W (d.q.speed) + dir * 0.05;
	const double part = r * std::cbrt (0.5);
	drops.erase (drops.begin () + i);
	for (int s : {-1, 1}) Spill (at + side * (s * part * 1.15), v + side * (s * 0.09), part);
}

void DgvComfort::Shape (int i)
{
	// as a pulled or pressed ball of the same volume
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, dropMesh[i]) : nullptr;
	const MESHHANDLE m = oapiLoadMeshGlobal ("DeltaGliderV\\loose_water");
	const MESHGROUP *g = m ? oapiMeshGroup (m, 0) : nullptr;
	if (!dev || !g) return;
	const float s = (float)(1 + drops[i].swing * std::cos (drops[i].phase)), a = 1 / std::sqrt (s);
	std::vector<NTVERTEX> v (g->Vtx, g->Vtx + g->nVtx);
	for (auto &q : v) {
		q.x *= a, q.y *= s, q.z *= a, q.nx /= a, q.ny /= s, q.nz /= a;
		const float l = std::sqrt (q.nx * q.nx + q.ny * q.ny + q.nz * q.nz);
		q.nx /= l, q.ny /= l, q.nz /= l;
	}
	GROUPEDITSPEC ge = {};
	ge.flags = GRPEDIT_VTXCRD | GRPEDIT_VTXNML, ge.Vtx = v.data (), ge.nVtx = (DWORD)v.size ();
	oapiEditMeshGroup (dev, 0, &ge);
}

void DgvComfort::Water (const person::Space &rooms, const Eye &eye, OBJHANDLE module, double own)
{
	const person::Field &f = loose.Around ();
	weight = person::Len (f.weight);
	if (module && weight < 0.5 && Chan (module, "on:Tap") > 0) {   // (without weight it comes off the needle in drops)
		if ((tapped += own) > 1.6) tapped = 0, Spill (dgvliving::TAP + dgvliving::ORIGIN - _V(0.01, 0.045, 0), _V(-0.13, -0.05, 0.02 * std::sin (oapiGetSimTime () * 3)), DROP);
	} else tapped = 1.2;
	for (size_t i = 0; i < drops.size ();) {
		Drop &d = drops[i];
		double &r = d.q.shape[0].r;
		person::StepLoose (d.q, rooms, f, own);
		r -= own * 1.5e-5 * (d.q.rests ? 6 : 1);             // (it dries; sooner on a wall)
		d.phase = std::fmod (d.phase + own * 9 * std::pow (0.011 / std::max (r, 0.004), 1.5), PI2), d.swing = std::max (0.03, d.swing * std::exp (-own / 2.2));
		if (d.q.hit > 0.03) d.swing = std::min (0.4, d.swing + 2 * d.q.hit);
		const VECTOR3 at = W (d.q.pose.t);
		if (r < 0.003 || (weight > 0.5 && d.q.hit > 0) || std::fabs (at.x) > 1.8 || at.z > 9.2 || at.z < (module ? -0.1 : 2.75)) { drops.erase (drops.begin () + i); continue; }   // (with weight it falls and is gone in the carpet)
		i++;
	}
	for (size_t i = 0; i < drops.size (); i++) for (size_t k = i + 1; k < drops.size ();) {
		person::Loose &a = drops[i].q, &b = drops[k].q;
		const double p = a.shape[0].r, q = b.shape[0].r, u = p * p * p, w = q * q * q;
		if (person::Len (a.pose.t - b.pose.t) > p + q) { k++; continue; }
		a.pose.t = (a.pose.t * u + b.pose.t * w) * (1 / (u + w)), a.speed = (a.speed * u + b.speed * w) * (1 / (u + w)), a.rests = false;
		a.shape[0].r = std::cbrt (u + w), a.gyr = 0.6 * a.shape[0].r, drops[i].swing = 0.38;
		drops.erase (drops.begin () + k);
	}
	for (int i = 0; i < MAX_DROPS; i++) {
		const bool on = i < (int)drops.size ();
		ship.SetMeshVisibilityMode (dropMesh[i], on ? MESHVIS_VC : MESHVIS_NEVER);
		if (!on) continue;
		const person::Pose &p = drops[i].q.pose;
		ship.SetMeshTransform (dropMesh[i], W (p.t), _M(p.R[0], p.R[1], p.R[2], p.R[3], p.R[4], p.R[5], p.R[6], p.R[7], p.R[8]), drops[i].q.shape[0].r);
		Shape (i);
	}
}

// ==============================================================
// The camera and its photographs

void DgvComfort::Pictures (const Eye &eye)
{
	const double now = oapiGetSysTime ();
	if (shotAge >= 0 && ++shotAge > 8) {                   // (drawn with one of the next frames; then it is there to keep)
		shotAge = -1;
		std::error_code e;
		std::filesystem::create_directories ("Photos", e);
		std::string name = next.file;
		if (oapiSaveSurface (("Photos/" + name).c_str (), next.pic, oapi::IMAGE_JPG, 0.92f)) oapiWriteLogV ("%s: photograph Photos/%s.jpg", ship.GetName (), name.c_str ());
		Keep (next), next = Photo ();
	}
	if (!CameraHeld () || !live || !shown) return;
	if (shotAge >= 0 || now - liveAt < 0.05) return;
	liveAt = now;
	RENDERVIEWSPEC v = {};
	v.hVessel = ship.GetHandle (), v.flags = RENDERVIEW_CABIN;
	v.pos = W (person::Apply (loose.Thing (camera).pose, {-0.010, -0.002, 0.075})), v.dir = eye.dir, v.up = eye.up;
	v.fov = std::min (FOV, 2 * eye.aperture), v.surf = live;
	oapiRenderView (&v);
}

void DgvComfort::Shoot ()
{
	if (shotAge >= 0 || !live) return;
	next.pic = oapiCreateSurfaceEx (PW, PH, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET);
	RENDERVIEWSPEC v = {};
	v.hVessel = ship.GetHandle (), v.flags = RENDERVIEW_CABIN;
	v.pos = W (person::Apply (loose.Thing (camera).pose, {-0.010, -0.002, 0.075})), v.dir = sight.dir, v.up = sight.up;
	v.fov = std::min (FOV, 2 * sight.aperture), v.surf = next.pic;
	if (!next.pic || !oapiRenderView (&v)) { if (next.pic) oapiDestroySurface (next.pic); next = Photo (); return; }
	const OBJHANDLE body = ship.GetSurfaceRef ();
	char name[64] = "", b[128];
	if (body) oapiGetObjectName (body, name, sizeof name);
	const double alt = ship.GetAltitude ();
	if (ship.GroundContact ()) std::snprintf (b, sizeof b, "%s, on the ground", name);
	else if (alt < 1e4) std::snprintf (b, sizeof b, "%s, %.0f m", name, alt);
	else if (alt < 1e6) std::snprintf (b, sizeof b, "%s, %.0f km", name, alt / 1e3);
	else std::snprintf (b, sizeof b, "%s, %.0f 000 km", name, alt / 1e6);
	next.place = body ? b : "", next.date = Date (oapiGetSimMJD (), false), next.file = std::string (ship.GetName ()) + " " + Date (oapiGetSimMJD (), true);
	for (auto &p : photo) if (p.file == next.file) next.file += "b";
	shotAge = 0, shotAt = oapiGetSysTime ();
	oapiAudioClick (2);
}

void DgvComfort::Keep (Photo p)
{
	photo.push_back (p);
	if ((int)photo.size () > MAX_PHOTOS) { if (photo.front ().pic) oapiDestroySurface (photo.front ().pic); photo.pop_front (); }
	onBoard = -1;
}

void DgvComfort::DrawBoard ()
{
	if (!set || !cards) return;
	oapi::Sketchpad *skp = oapiGetSketchpad (cards);
	if (!skp) return;
	onBoard = (int)photo.size ();
	for (int i = 0; i < MAX_PHOTOS; i++) for (unsigned g : CARD[i]) Group (board, g, i < onBoard);
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < onBoard; i++) {
		const int x = CW * (i % 3), y = CH * (i / 3);
		if (pass) { if (photo[i].pic) { RECT s = {0, 0, PW, PH}, t = {x + 16, y + 16, x + 496, y + 336}; skp->StretchRect (photo[i].pic, &s, &t); } continue; }
		DgvDraw d (skp, fonts, x, y, x + CW, y + CH, 1);
		d.Box (-1, -1, CW + 2, CH + 2, DgvDraw::RGB_ (236, 234, 226));
		d.Text (18, 368, photo[i].place, 28, DgvDraw::RGB_ (40, 46, 60), -1), d.Text (18, 402, photo[i].date, 25, DgvDraw::RGB_ (96, 100, 110), -1, false);
	}
	oapiReleaseSketchpad (skp);
}

void DgvComfort::DrawPhotos (oapi::Sketchpad *skp, int w, int h, int back)
{
	DgvDraw d (skp, fonts, 0, 0, w, h, h / 540.0);
	d.Box (-1, -1, d.W + 2, d.H + 2, DgvDraw::BLACK);
	if (photo.empty ()) { d.Text (d.W / 2, d.H / 2, "NO PHOTOGRAPHS YET", 24, DgvDraw::GREY); return; }
	const int n = (int)photo.size (), i = n - 1 - (back % n + n) % n;
	const double pw = std::min (d.W - 20, (d.H - 110) * 1.5), ph = pw / 1.5, k = h / 540.0;
	if (photo[i].pic) { RECT s = {0, 0, PW, PH}, t = {(LONG)((d.W - pw) / 2 * k), (LONG)(44 * k), (LONG)((d.W + pw) / 2 * k), (LONG)((44 + ph) * k)}; skp->StretchRect (photo[i].pic, &s, &t); }
	d.Text (12, 30, "Photograph " + std::to_string (i + 1) + " of " + std::to_string (n), 22, DgvDraw::GREEN, -1);
	d.Text (d.W / 2, 44 + ph + 28, photo[i].place, 23, DgvDraw::WHITE), d.Text (d.W / 2, 44 + ph + 54, photo[i].date, 20, DgvDraw::GREY, 0, false);
}

// ==============================================================

bool DgvComfort::Get (const std::string &n, double &v) const
{
	if (n == "playing") v = playing;
	else if (n == "track") v = track;
	else if (n == "volume") v = volume;
	else if (n == "call") v = oapiGetSysTime () < callUntil;
	else if (n == "photos") v = (double)photo.size ();
	else if (n == "drops") v = (double)drops.size ();
	else if (n == "drop_size") { v = 0; for (auto &d : drops) v = std::max (v, d.q.shape[0].r); }
	else if (n == "food") {                               // [person days] in the ship's store and the bay, which fills it
		v = 0;
		if (ship.Host ().Active ()) ship.Host ().Channel ("sys:store:food", v);
		v += ship.Bay ().Food ();
	}
	else if (n == "sips") v = sips;
	else if (n.size () > 6 && !n.compare (0, 4, "meal") && n[4] >= '1' && n[4] <= '3') {
		const Meal &m = meal[n[4] - '1'];
		const std::string q = n.substr (6);
		v = q == "bites" ? m.bites : q == "temp" ? m.temp : q == "open" ? m.open : m.warmer;
	} else return false;
	return true;
}

bool DgvComfort::Set (const std::string &n, double v)
{
	if (n == "press" && v >= 0 && v < NKEY) { Press ((int)v); return true; }
	if (n == "shoot" && CameraHeld ()) { Shoot (); return true; }
	return false;
}

void DgvComfort::Save (FILEHANDLE scn) const
{
	char b[256];
	auto line = [&](const char *k) { oapiWriteScenario_string (scn, (char*)k, b); };
	if (playing || track || volume != 3 || source) std::snprintf (b, sizeof b, "%d %d %d %d", playing, track, volume, source), line ("AUDIO");
	for (int i = 0; i < 3; i++) if (const Meal &m = meal[i]; m.open || m.bites != BITES || m.warmer || m.temp > ROOM + 1) std::snprintf (b, sizeof b, "%d %d %d %d %.1f", i, m.bites, m.open, m.warmer, m.temp), line ("MEAL");
	if (sips != SIPS) std::snprintf (b, sizeof b, "%d", sips), line ("SIPS");
	if (const double fed = ship.Host ().Active () ? ship.Host ().Sys ().Air ().Fed () : 0; fed > 0) std::snprintf (b, sizeof b, "%.6f", fed), line ("FED");
	for (auto &p : photo) std::snprintf (b, sizeof b, "%s|%s|%s", p.file.c_str (), p.place.c_str (), p.date.c_str ()), line ("PHOTO");
}

bool DgvComfort::ParseLine (const char *s)
{
	int a, b, c, d;
	double t;
	if (std::sscanf (s, " AUDIO %d %d %d %d", &a, &b, &c, &d) == 4) {
		track = std::clamp (b, 0, NTRACK - 1), volume = std::clamp (c, 0, 6), source = d ? 1 : 0;
		if ((playing = a != 0)) Start (track);
		return true;
	}
	if (std::sscanf (s, " MEAL %d %d %d %d %lf", &a, &b, &c, &d, &t) == 5) {
		if (a < 0 || a > 2) return true;
		Meal &m = meal[a];
		m.bites = std::clamp (b, 0, BITES), m.open = c != 0, m.warmer = d != 0, m.temp = std::isfinite (t) ? std::clamp (t, 0.0, 80.0) : ROOM, m.told = m.temp > WARM;
		if (m.warmer) loose.Lay (first + a, Tray ());
		return true;
	}
	if (std::sscanf (s, " SIPS %d", &a) == 1) { sips = std::clamp (a, 0, SIPS); return true; }
	if (std::sscanf (s, " FED %lf", &t) == 1) { if (ship.Host ().Active ()) ship.Host ().Sys ().Air ().SetFed (t); return true; }
	while (*s == ' ' || *s == '\t') s++;
	if (!std::strncmp (s, "PHOTO ", 6)) {
		const std::string q = s + 6;
		const size_t i = q.find ('|'), k = i == std::string::npos ? i : q.find ('|', i + 1);
		if (k == std::string::npos) return true;
		Photo p;
		p.file = q.substr (0, i), p.place = q.substr (i + 1, k - i - 1), p.date = q.substr (k + 1);
		const std::string path = "Photos/" + p.file + ".jpg";
		std::error_code e;
		if (p.file.find ("..") != std::string::npos || p.file.find ('/') != std::string::npos || p.file.find ('\\') != std::string::npos || !std::filesystem::exists (path, e)) return true;   // (thrown away since)
		p.pic = oapiLoadSurfaceEx (path.c_str (), OAPISURFACE_TEXTURE, true);
		Keep (p);
		return true;
	}
	return false;
}

// ==============================================================
// The display's page

int CabinMfd::Register (VESSEL4 *v)
{
	static char name[] = "Cabin";
	MFDMODESPECEX spec;
	spec.name = name, spec.key = OAPI_KEY_K, spec.context = NULL, spec.msgproc = CabinMfd::MsgProc;
	return v->RegisterMFDMode (spec);
}

OAPI_MSGTYPE CabinMfd::MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam)
{
	if (msg == OAPI_MSG_MFD_OPENED) return (OAPI_MSGTYPE)(new CabinMfd (LOWORD(wparam), HIWORD(wparam), (VESSEL*)lparam));
	return 0;
}

CabinMfd::CabinMfd (DWORD w, DWORD h, VESSEL *v): MFD2 (w, h, v), dg ((DeltaGliderV*)v) {}

bool CabinMfd::Update (oapi::Sketchpad *skp)
{
	DgvComfort &c = dg->Comfort ();
	if (page == PHOTOS) { c.DrawPhotos (skp, W, H, back); return true; }
	if (page == SAFETY) {
		Title (skp, "Cabin: safety");
		DgvDraw s (skp, fonts, 0, 0, W, H, H / 540.0);
		dg->Safety ().Draw (s);
		return true;
	}
	Title (skp, "Cabin");
	typedef DgvDraw D;
	D d (skp, fonts, 0, 0, W, H, H / 540.0);
	const double x = 24, r = d.W - 24;
	const int s = (int)c.At ();
	char b[64];
	auto row = [&](double y, const char *a, const std::string &v, DWORD col) { d.Text (x, y, a, 22, D::GREY, -1, false), d.Text (r, y, v, 22, col, 1); };
	d.Text (x, 84, c.Title (), 34, c.Playing () ? D::GREEN : D::WHITE, -1);
	std::snprintf (b, sizeof b, "%d:%02d", s / 60, s % 60);
	d.Text (r, 84, c.Playing () ? b : "stopped", 26, D::GREY, 1, false);
	for (int i = 0; i < 6; i++) d.Box (x + (r - x) / 6 * i, 104, (r - x) / 6 - 6, 12, i < c.Volume () ? D::GREEN : D::RGB_ (30, 44, 34));
	d.Line (x, 146, r, 146, D::RGB_ (60, 70, 64), 1.2);
	const std::string call = c.Calling ();
	row (186, "Call to the cabin", call.empty () ? "ready" : "speaking", call.empty () ? D::GREEN : D::AMBER);
	double v = 0;
	row (226, "Passengers", std::to_string (dg->Passengers ()), D::GREEN);
	c.Get ("food", v);
	std::snprintf (b, sizeof b, "%.1f days for one", v);
	row (266, "Food aboard", b, v < 1 ? D::AMBER : D::GREEN);
	for (int i = 0; i < 3; i++) {
		double bites = 0, temp = 0, warmer = 0;
		const std::string m = "meal" + std::to_string (i + 1);
		c.Get (m + ":bites", bites), c.Get (m + ":temp", temp), c.Get (m + ":warmer", warmer);
		std::snprintf (b, sizeof b, warmer > 0 ? "in the warmer, %.0f \u00B0C" : bites <= 0 ? "eaten" : temp > 30 ? "warm, %.0f \u00B0C" : bites < BITES ? "opened" : "in its place", temp);
		row (306 + 34 * i, MENU[i], b, D::WHITE);
	}
	row (420, "Photographs", std::to_string (c.Photos ()), D::GREEN);
	return true;
}

namespace {
struct Key { const char *label, *words; DWORD key; char sel; };
const Key KEYS[3][8] = {
	{{"PLY", "Play or stop", OAPI_KEY_P, 'P'}, {"PRV", "Previous piece", OAPI_KEY_B, 'B'}, {"NXT", "Next piece", OAPI_KEY_N, 'N'}, {"VL-", "Softer", OAPI_KEY_S, 'S'}, {"VL+", "Louder", OAPI_KEY_L, 'L'}, {"CAL", "Call the cabin", OAPI_KEY_C, 'C'},
		{"PHO", "Photographs", OAPI_KEY_F, 'F'}, {"SAF", "Cabin safety", OAPI_KEY_Y, 'Y'}},
	{{}, {"PRV", "Previous photograph", OAPI_KEY_B, 'B'}, {"NXT", "Next photograph", OAPI_KEY_N, 'N'}, {}, {}, {}, {"BCK", "Back", OAPI_KEY_F, 'F'}, {}},
	{{"SIM", "Simulate cabin faults", OAPI_KEY_S, 'S'}, {"FLT", "A fault now", OAPI_KEY_N, 'N'}, {"MSK", "Oxygen masks", OAPI_KEY_O, 'O'}, {}, {}, {}, {}, {"BCK", "Back", OAPI_KEY_Y, 'Y'}},
};
}

char *CabinMfd::ButtonLabel (int bt) { return bt < 8 ? (char*)KEYS[page][bt].label : 0; }

int CabinMfd::ButtonMenu (const MFDBUTTONMENU **menu) const
{
	static MFDBUTTONMENU m[3][8];
	for (int i = 0; i < 8; i++) m[page][i] = {KEYS[page][i].words, 0, KEYS[page][i].sel};
	if (menu) *menu = m[page];
	return 8;
}

bool CabinMfd::ConsumeKeyBuffered (DWORD key)
{
	for (int i = 0; i < 8; i++) if (KEYS[page][i].label && KEYS[page][i].key == key) return ConsumeButton (i, PANEL_MOUSE_LBDOWN);
	return false;
}

bool CabinMfd::ConsumeButton (int bt, int event)
{
	if (!(event & PANEL_MOUSE_LBDOWN) || bt > 7 || !KEYS[page][bt].label) return false;
	if (page == PHOTOS) { if (bt == 6) page = MAIN; else back += bt == 1 ? 1 : -1; }
	else if (page == SAFETY) {
		DgvSafety &s = dg->Safety ();
		if (bt == 0) dg->Host ().SetControl ("faults", s.Simulated () ? 0 : 1);
		else if (bt == 1) { if (!s.Fault (0)) dg->Notice ("One fault at a time: deal with this one first"); }
		else if (bt == 2) s.Masks ();
		else page = MAIN;
	}
	else if (bt == 6) page = PHOTOS, back = 0;
	else if (bt == 7) page = SAFETY;
	else { static const int KEY[6] = {DgvComfort::PLAY, DgvComfort::PREV, DgvComfort::NEXT, DgvComfort::SOFTER, DgvComfort::LOUDER, DgvComfort::CALL}; dg->Comfort ().Press (KEY[bt]); }
	InvalidateButtons (), InvalidateDisplay ();
	return true;
}
