// A payload of the DeltaGlider V's bay: a box with the mass, size and mesh its file gives (PayloadFile in the class's
// cfg: Config/DeltaGliderV/Payloads). It hangs in the bay by its attachment; released, it flies on its own.
// Its origin is its centre of mass, z towards the ship's nose.
#include "Orbitersdk.h"
#include "PayloadBay.h"
#include "DgvDraw.h"
#include "DgvPayloadMesh.h"
#include "DgvSatellite.h"
#include "DgvWarpRing.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

class DgvPayload : public VESSEL4 {
public:
	DgvPayload (OBJHANDLE h, int fm) : VESSEL4 (h, fm) {}
	void clbkSetClassCaps (FILEHANDLE cfg) override;
	void clbkPreStep (double simt, double simdt, double mjd) override { if (sat) sat->Step (simt, simdt, GetAttachmentStatus (hook)); if (ring) ring->Step (simdt, GetAttachmentStatus (hook)); }
	void clbkPostCreation () override { if (sat) sat->Created (); }
	void clbkLoadStateEx (FILEHANDLE scn, void *vs) override;
	void clbkSaveState (FILEHANDLE scn) override { VESSEL4::clbkSaveState (scn); if (sat) sat->Save (scn); if (ring) ring->Save (scn); if (living) SaveLiving (scn); }
	bool clbkPlaybackEvent (double simt, double event_t, const char *type, const char *event) override { return sat && sat->Playback (simt, type, event); }
	void clbkPostStep (double simt, double simdt, double mjd) override;
	void clbkVisualCreated (VISHANDLE vis, int refcount) override { if (living) living->visual = vis, living->fresh = true; if (ring) ring->Visual (vis); }
	void clbkVisualDestroyed (VISHANDLE vis, int refcount) override { if (living && living->visual == vis) living->visual = nullptr; if (ring) ring->Visual (nullptr); }
	int clbkGeneric (int msgid, int prm, void *context) override;

private:
	// the living module's inside: beds and table for day and night, its lamps and display. It follows the ship it is
	// aboard: controls mod_night, mod_light and mod_emer, the module's power, the cabin's air
	struct Living {
		UINT mesh = 0, table = 0, beds[2] = {0, 0};
		// the table and the two beds (right, left): 0 day .. 1 night, and where each is to go; night and day set all three
		double tableAt = 0, bedAt[2] = {0, 0}, drawnAt = -1;
		bool tableAway = false, bedDown[2] = {false, false}, night = false;
		DgvMoves moves;                                     // drawers, lockers, the washroom's door
		bool read[4] = {false, false, false, false};       // the reading lamps
		struct Loose { double lift = 0, spin = 0; bool out = false; UINT up = 0, turn = 0; } loose[3];   // two cups and a book: they float while there is no weight
		double water = 0, load = 0;                         // [s] the tap runs on for; [g]
		bool weight = true;
		UINT stream = 0;
		bool known = false, fresh = true;                  // the first step: at once as the ship has it
		int look = -1, keys = -1;
		VISHANDLE visual = nullptr;
		SURFHANDLE screen = nullptr;
		DgvFonts fonts;
		std::vector<std::unique_ptr<MGROUP_TRANSFORM>> parts;
		~Living () { if (screen) oapiDestroySurface (screen); }
	};
	std::unique_ptr<Living> living;
	std::unique_ptr<DgvSatellite> sat;
	std::unique_ptr<DgvWarpRing> ring;
	ATTACHMENTHANDLE hook = nullptr;
	void MakeLiving ();
	void SaveLiving (FILEHANDLE scn);
	bool ParseLiving (const char *line);
	void Lamps (bool on, bool emergency);
	bool Use (const char *id);                              // a hand on something in it
	void Screen (OBJHANDLE ship);
};
const double CHANGE_TIME = 6;                           // [s] the table away; a bed down
const char *const LOOSE[3] = {"CupA", "CupB", "Book"};

void DgvPayload::clbkSetClassCaps (FILEHANDLE cfg)
{
	char path[256] = "";
	std::string err = "no PayloadFile in the class's cfg";
	osys::PayloadType p;
	if (oapiReadItem_string (cfg, (char*)"PayloadFile", path)) {
		std::ifstream f (path);
		std::stringstream ss; ss << f.rdbuf ();
		if (!f) err = std::string ("cannot open ") + path;
		else osys::LoadPayload (ss.str (), p, err);
	}
	if (p.id.empty ()) {
		oapiWriteLogV ("DgvPayload: %s: %s", GetClassName (), err.c_str ());
		SetEmptyMass (100); SetSize (1);
		CreateAttachment (true, _V(0,0,0), _V(0,-1,0), _V(0,0,1), "DGVBAY");
		return;
	}
	const osys::PayloadBox b = osys::BodyBox (p);
	const double X = 2 * b.half, Y = b.y1 - b.y0, Z = b.u1 - b.u0, ahead = p.cg - b.u0, behind = ahead - Z;
	SetEmptyMass (p.mass);
	SetSize (0.5 * std::sqrt (X * X + Y * Y + Z * Z));
	SetPMI (_V((Y * Y + Z * Z) / 12, (X * X + Z * Z) / 12, (X * X + Y * Y) / 12));
	SetCrossSections (_V(Y * Z, X * Z, X * Y));
	SetRotDrag (_V(0.5, 0.5, 0.5));
	const double k = p.mass * 9.81 / (4 * 0.005), d = 2 * std::sqrt (k * p.mass / 4);     // it stands 5 mm deep on Earth
	const double h = 0.5 * Y;
	const TOUCHDOWNVTX td[8] = {
		{_V(0, -h, ahead), k, d, 0.6, 0.6}, {_V(-b.half, -h, behind), k, d, 0.6, 0.6}, {_V(b.half, -h, behind), k, d, 0.6, 0.6},
		{_V(-b.half, -h, ahead), k, d, 0.6, 0.6}, {_V(b.half, -h, ahead), k, d, 0.6, 0.6},
		{_V(0, h, ahead), k, d, 0.6, 0.6}, {_V(-b.half, h, behind), k, d, 0.6, 0.6}, {_V(b.half, h, behind), k, d, 0.6, 0.6}
	};
	SetTouchdownPoints (td, 8);
	const UINT mesh = p.mesh.empty () ? 0 : AddMesh (oapiLoadMeshGlobal (p.mesh.c_str ()));
	if (p.beds) MakeLiving ();
	if (!p.systems.empty () && !p.mesh.empty ()) sat = std::make_unique<DgvSatellite> (*this, mesh, p.systems.c_str (), p.mass, GetSize ());
	if (p.warp && !p.mesh.empty ()) ring = std::make_unique<DgvWarpRing> (*this, mesh, p.mass, GetSize ());
	hook = CreateAttachment (true, _V(0,0,0), _V(0,-1,0), _V(0,0,1), "DGVBAY");
	SetEnableFocus (false);                                 // (nothing to fly; F3 would list it)
}

void DgvPayload::clbkLoadStateEx (FILEHANDLE scn, void *vs)
{
	char *line;
	while (oapiReadScenario_nextline (scn, line)) if (!(sat && sat->ParseLine (line)) && !(ring && ring->ParseLine (line)) && !(living && ParseLiving (line))) ParseScenarioLineEx (line, vs);
}

// "ROOM <night> <table: away, how far> <right bed: down, how far> <left bed> <the four reading lamps>", and what stands
// open (DgvMoves). Cups, book and water are not kept: they are back in their places
void DgvPayload::SaveLiving (FILEHANDLE scn)
{
	const Living &l = *living;
	if (!l.known) return;                                  // (never aboard a ship: as new)
	char buf[128];
	std::snprintf (buf, sizeof buf, "%d %d %.4f %d %.4f %d %.4f %d %d %d %d", l.night, l.tableAway, l.tableAt, l.bedDown[0], l.bedAt[0], l.bedDown[1], l.bedAt[1],
		l.read[0], l.read[1], l.read[2], l.read[3]);
	oapiWriteScenario_string (scn, (char*)"ROOM", buf);
	l.moves.Save (scn);
}

bool DgvPayload::ParseLiving (const char *line)
{
	Living &l = *living;
	int night, away, down[2], r[4];
	double t, b[2];
	if (std::sscanf (line, " ROOM %d %d %lf %d %lf %d %lf %d %d %d %d", &night, &away, &t, &down[0], &b[0], &down[1], &b[1], &r[0], &r[1], &r[2], &r[3]) != 11) return l.moves.ParseLine (line);
	l.known = true, l.night = night != 0, l.tableAway = away != 0, l.tableAt = std::clamp (t, 0.0, 1.0);
	for (int i = 0; i < 2; i++) l.bedDown[i] = down[i] != 0, l.bedAt[i] = std::clamp (b[i], 0.0, 1.0);
	for (int i = 0; i < 4; i++) l.read[i] = r[i] != 0;
	return true;
}

void DgvPayload::MakeLiving ()
{
	using namespace dgvliving;
	living = std::make_unique<Living> ();
	Living &l = *living;
	l.mesh = AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\Payloads\\living_module_in"));
	SetMeshVisibilityMode (l.mesh, MESHVIS_ALWAYS);
	auto keep = [&](MGROUP_TRANSFORM *t) { l.parts.emplace_back (t); return t; };
	auto turn = [&](UINT *g, UINT n, VECTOR3 at, VECTOR3 axis, double deg) { return keep (new MGROUP_ROTATE (l.mesh, g, n, at, axis, (float)(deg * RAD))); };
	const VECTOR3 X = _V(1,0,0), Z = _V(0,0,1);
	// the table (modelled up): its leg shortens and folds, the front leaf turns over onto the rear one, both hang down the wall
	l.table = CreateAnimation (0);
	ANIMATIONCOMPONENT_HANDLE a = AddAnimationComponent (l.table, 0.6, 1, turn (TableA, NTableA, TABLE_A, X, 90));
	ANIMATIONCOMPONENT_HANDLE b = AddAnimationComponent (l.table, 0.3, 0.6, turn (TableB, NTableB, TABLE_B, X * -1.0, 180), a);
	ANIMATIONCOMPONENT_HANDLE c = AddAnimationComponent (l.table, 0.15, 0.3, turn (Leg, NLeg, LEG, X, 90), b);
	AddAnimationComponent (l.table, 0, 0.15, keep (new MGROUP_SCALE (l.mesh, Leg, NLeg, LEG, _V(1, 0.42, 1))), c);
	// the beds (modelled down): a bench's second half comes out and up, the upper bed down from the wall
	for (int i = 0; i < 2; i++) {
		l.beds[i] = CreateAnimation (1);
		const double s = i ? -1 : 1;
		UINT *ext = i ? ExtL : ExtR, *bunk = i ? BunkL : BunkR;
		const UINT next = i ? NExtL : NExtR, nbunk = i ? NBunkL : NBunkR;
		AddAnimationComponent (l.beds[i], 0, 0.3, keep (new MGROUP_TRANSLATE (l.mesh, ext, next, EXT_IN * -s)));
		AddAnimationComponent (l.beds[i], 0.3, 0.5, keep (new MGROUP_TRANSLATE (l.mesh, ext, next, EXT_DOWN * -1.0)));
		AddAnimationComponent (l.beds[i], 0.4, 1, turn (bunk, nbunk, i ? BUNK_L : BUNK_R, Z, s * 90));
	}
	l.moves.Create (*this, l.mesh, MOVE, NMOVE);
	// loose things turn about themselves on their way up; the water comes out of the tap (modelled running)
	UINT *thing[3] = {CupA, CupB, Book};
	const UINT count[3] = {NCupA, NCupB, NBook};
	const VECTOR3 about[3] = {_V(0.48, 0.60, 0.64), _V(-0.36, 0.48, 0.80), _V(0.60, 0.64, 0.48)};
	for (int i = 0; i < 3; i++) {
		l.loose[i].up = CreateAnimation (0), l.loose[i].turn = CreateAnimation (0);
		ANIMATIONCOMPONENT_HANDLE up = AddAnimationComponent (l.loose[i].up, 0, 1, keep (new MGROUP_TRANSLATE (l.mesh, thing[i], count[i], LOOSE_UP[i])));
		AddAnimationComponent (l.loose[i].turn, 0, 1, turn (thing[i], count[i], LOOSE_AT[i], about[i], 360), up);
	}
	static UINT wet[] = {Stream[0], Blob[0]};
	l.stream = CreateAnimation (0);
	AddAnimationComponent (l.stream, 0, 1, keep (new MGROUP_SCALE (l.mesh, wet, 2, TAP, _V(0.02, 0.02, 0.02))));
}

void DgvPayload::clbkPostStep (double simt, double simdt, double mjd)
{
	if (!living) return;
	Living &l = *living;
	const OBJHANDLE ship = GetAttachmentStatus (hook);
	double night = 0, lamp = 0, power = 0, emer = 0;      // (the emergency lamps have a battery of their own)
	if (ship) oapiVesselChannel (ship, "sys:ctrl:mod_night", &night), oapiVesselChannel (ship, "sys:ctrl:mod_light", &lamp), oapiVesselChannel (ship, "sys:load:module_env", &power), oapiVesselChannel (ship, "sys:ctrl:mod_emer", &emer);
	const bool set = !l.known && ship, dark = night > 0.5;
	if (set || dark != l.night) {                          // (everything for the night, or for the day)
		l.night = l.tableAway = l.bedDown[0] = l.bedDown[1] = dark;
		for (bool &r : l.read) r = dark;
		if (set) l.known = true, l.tableAt = l.bedAt[0] = l.bedAt[1] = dark;
	}
	auto go = [&](double &at, bool to, UINT anim) {        // (no table between beds that are down)
		const double was = at, step = simdt / CHANGE_TIME;
		at += std::clamp ((to ? 1.0 : 0.0) - at, -step, step);
		if (at != was || l.fresh || set) SetAnimation (anim, at);
	};
	go (l.tableAt, l.tableAway || l.bedDown[0] || l.bedDown[1] || l.bedAt[0] > 0 || l.bedAt[1] > 0, l.table);
	for (int i = 0; i < 2; i++) go (l.bedAt[i], l.bedDown[i] && (l.tableAt >= 1 || l.bedAt[i] >= 1), l.beds[i]);
	l.moves.Step (*this, simdt, l.fresh);
	if (VESSEL *v = ship ? oapiGetVesselInterface (ship) : nullptr) l.weight = dgvmove::Weight (*v, simdt, l.load, l.weight);
	for (auto &q : l.loose) {
		if (l.weight || l.tableAt > 0) q.out = false;
		const double was = q.lift, spun = q.spin;
		q.lift += std::clamp ((q.out ? 1.0 : 0.0) - q.lift, -simdt / 1.5, simdt / 5);
		if (q.out) q.spin = std::fmod (q.spin + simdt / 17, 1);
		else if (q.spin > 0) q.spin = q.spin > 0.5 ? (q.spin + simdt / 1.5 >= 1 ? 0 : q.spin + simdt / 1.5) : std::max (0.0, q.spin - simdt / 1.5);
		if (q.lift != was || l.fresh) SetAnimation (q.up, dgvmove::Ease (q.lift));
		if (q.spin != spun || l.fresh) SetAnimation (q.turn, q.spin);
	}
	if (l.water > 0 || l.fresh) l.water = std::max (0.0, l.water - simdt), SetAnimation (l.stream, 1 - std::clamp (std::min (l.water, 8 - l.water) / 1.5, 0.0, 1.0));
	if (!l.visual) return;
	Lamps (lamp > 0.5 && power > 0.5, emer > 0.5);
	const double now = oapiGetSysTime ();
	const int keys = (lamp > 0.5) | (emer > 0.5) << 1 | l.night << 2;
	if (l.fresh || keys != l.keys || now - l.drawnAt > 0.5) l.drawnAt = now, l.keys = keys, Screen (ship);
	l.fresh = false;
}

void DgvPayload::Lamps (bool on, bool emergency)
{
	using namespace dgvliving;
	Living &l = *living;
	const bool night = l.night, set = l.tableAt <= 0, made[2] = {l.bedAt[0] >= 1, l.bedAt[1] >= 1}, wet = l.water > 0;
	int look = on | night << 1 | made[0] << 2 | made[1] << 3 | set << 4 | emergency << 5 | (wet && l.weight) << 6 | (wet && !l.weight) << 7;
	for (int i = 0; i < 4; i++) look |= (on && l.read[i]) << (8 + i);
	DEVMESHHANDLE dev = look != l.look || l.fresh ? GetDevMesh (l.visual, l.mesh) : nullptr;
	if (!dev) return;
	l.look = look;
	auto show = [dev](const UINT *g, UINT n, bool s) {
		GROUPEDITSPEC ge = {};
		ge.flags = s ? GRPEDIT_DELUSERFLAG : GRPEDIT_ADDUSERFLAG, ge.UsrFlag = 0x2;
		for (UINT i = 0; i < n; i++) oapiEditMeshGroup (dev, g[i], &ge);
	};
	show (Day, NDay, on && !night), show (Night, NNight, on && night);
	show (Emer, NEmer, emergency);
	show (StrapsR, NStrapsR, made[0]), show (BeddingR, NBeddingR, made[0]), show (StrapsL, NStrapsL, made[1]), show (BeddingL, NBeddingL, made[1]);
	show (CupA, NCupA, set), show (CupB, NCupB, set), show (Book, NBook, set);   // (cups and book are put away first)
	show (Stream, NStream, wet && l.weight), show (Blob, NBlob, wet && !l.weight);
	show (ReadR1, NReadR1, on && l.read[0]), show (ReadR2, NReadR2, on && l.read[1]), show (ReadL1, NReadL1, on && l.read[2]), show (ReadL2, NReadL2, on && l.read[3]);
}

// the display on the washroom's rear wall, the panel's three keys and the two small displays of the galley: places
// as dgv_payload_paint.py SCREEN
void DgvPayload::Screen (OBJHANDLE ship)
{
	Living &l = *living;
	DEVMESHHANDLE dev = GetDevMesh (l.visual, l.mesh);
	if (!dev) return;
	if (!l.screen) l.screen = oapiCreateSurfaceEx (512, 512, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
	oapi::Sketchpad *skp = l.screen ? oapiGetSketchpad (l.screen) : nullptr;
	if (!skp) return;
	if (l.fresh) oapiSetTexture (dev, dgvliving::T_Screen, l.screen);
	{
		DgvDraw d (skp, l.fonts, 0, 0, 512, 512, 1);
		using C = DgvColour;
		const DWORD dim = C::RGB_ (51, 80, 92), good = C::RGB_ (127, 224, 160), text = C::RGB_ (216, 228, 234), hot = C::RGB_ (240, 176, 64);
		d.Box (-1, -1, 514, 514, DgvDraw::BLACK);
		double active = 0, bus = 1, light = 0, emer = 0;
		if (ship) oapiVesselChannel (ship, "sys:active", &active);
		if (ship) oapiVesselChannel (ship, "sys:ctrl:mod_light", &light), oapiVesselChannel (ship, "sys:ctrl:mod_emer", &emer);
		// a key: its legend, lit up while on
		auto key = [&](double x, const char *s, bool on, DWORD lit, DWORD faint) { d.Box (x, 330, 160, 80, on ? lit : C::RGB_ (16, 18, 20)); d.Text (x + 80, 383, s, 36, on ? DgvDraw::BLACK : faint); };
		key (340, "EMER", emer > 0.5, C::RGB_ (255, 70, 45), C::RGB_ (170, 50, 36));   // (on its battery)
		if (active && oapiVesselChannel (ship, "sys:load:module_env", &bus) && !bus) active = 0;   // (its breaker is out: dark)
		if (active) {
			d.Box (0, 0, 512, 320, C::RGB_ (6, 22, 28));
			d.Text (20, 37, "LIVING MODULE", 26, text, -1);
			d.Line (20, 50, 492, 50, dim, 2);
			const struct { const char *name, *channel; double unit, off, full, lo, hi; const char *fmt; } row[] = {
				{"PRESSURE", "sys:press:module", 1e-3, 0, 120, 70, 110, "%.0f kPa"}, {"OXYGEN", "sys:pO2", 1e-3, 0, 30, 18, 26, "%.1f kPa"}, {"CO2", "sys:pCO2", 1e-3, 0, 2, -1, 0.8, "%.1f kPa"},
				{"CABIN", "sys:node:cabin", 1, -273.15, 40, 16, 28, "%.0f \u00B0C"}, {"SUPPLIES", "dgv:supplies", 1, 0, 14, 2, 1e9, "%.0f d"}};
			for (int i = 0; i < 5; i++) {
				double v = 0;
				const bool have = oapiVesselChannel (ship, row[i].channel, &v);
				v = v * row[i].unit + row[i].off;
				const double y = 80 + 46 * i;
				const DWORD col = v < row[i].lo || v > row[i].hi ? hot : good;
				char s[32] = "--";
				if (have) std::snprintf (s, sizeof s, row[i].fmt, v);
				d.Text (20, y + 8, row[i].name, 22, text, -1, false);
				d.Frame (190, y - 9, 180, 18, dim, 2);
				if (have) d.Box (193, y - 6, 174 * std::clamp (v / row[i].full, 0.0, 1.0), 12, col);
				d.Text (492, y + 8, s, 24, col, 1);
			}
			const DWORD white = C::RGB_ (255, 240, 204), blue = C::RGB_ (143, 180, 255);
			if (l.night) key (0, "NIGHT", true, blue, blue); else key (0, "DAY", true, white, white);
			key (170, "LIGHTS", light > 0.5, white, C::RGB_ (150, 142, 122));
			d.Text (70, 468, "65 \u00B0C", 36, hot);
			d.Box (160, 420, 120, 60, C::RGB_ (31, 122, 60)), d.Text (220, 459, "VACANT", 24, text);
		}
	}
	oapiReleaseSketchpad (skp);
}

bool DgvPayload::Use (const char *id)
{
	Living &l = *living;
	for (int i = 0; i < 2; i++) if (!std::strcmp (id, i ? "BedL" : "BedR")) { l.bedDown[i] = !l.bedDown[i], l.tableAway = true; return true; }
	if (!std::strcmp (id, "Table")) { l.tableAway = !(l.tableAway || l.tableAt > 0); return true; }
	if (!std::strcmp (id, "Tap")) { l.water = l.water > 0 ? std::min (l.water, 1.5) : 8; return true; }
	if (!std::strncmp (id, "Read", 4) && id[4] >= '0' && id[4] < '4') { l.read[id[4] - '0'] = !l.read[id[4] - '0']; return true; }
	for (int i = 0; i < 3; i++) if (!std::strcmp (id, LOOSE[i])) { l.loose[i].out = !l.loose[i].out && !l.weight; return true; }
	return l.moves.Toggle (id);
}

// "dgv:night"; "at:<id>" how far open, down or away a part is, "on:<id>" what its last use asked for; the action "use:<id>"
int DgvPayload::clbkGeneric (int msgid, int prm, void *context)
{
	if (ring && msgid == VMSG_PARTLOST) { ring->Break (); return 0; }
	if (ring && msgid == VMSG_CHANNEL_GET && !std::strcmp (((VESSELCHANNEL*)context)->name, "ring:broken")) { ((VESSELCHANNEL*)context)->value = ring->Broken (); return 1; }
	if (living && msgid == VMSG_ACTION && !std::strncmp ((const char*)context, "use:", 4)) return Use ((const char*)context + 4) ? 1 : 0;
	if (living && msgid == VMSG_CHANNEL_GET) {
		VESSELCHANNEL *c = (VESSELCHANNEL*)context;
		const std::string name = c->name;
		const Living &l = *living;
		auto is = [&](double v) { c->value = v; return 1; };
		if (name == "dgv:night") return is (0.5 * l.tableAt + 0.25 * (l.bedAt[0] + l.bedAt[1]));   // (0: day .. 1: the table away, both beds down)
		const bool on = !name.compare (0, 3, "on:");
		if (on || !name.compare (0, 3, "at:")) {
			const std::string id = name.substr (3);
			if (id == "Table") return is (on ? l.tableAway || l.tableAt > 0 : l.tableAt);
			if (id == "BedR" || id == "BedL") return is (on ? l.bedDown[id == "BedL"] : l.bedAt[id == "BedL"]);
			if (id == "Tap") return is (l.water > 0);
			if (id.size () == 5 && !id.compare (0, 4, "Read") && id[4] >= '0' && id[4] < '4') return is (l.read[id[4] - '0']);
			for (int i = 0; i < 3; i++) if (id == LOOSE[i]) return is (on ? l.loose[i].out : dgvmove::Ease (l.loose[i].lift));
			const int i = l.moves.Find (id.c_str ());
			if (i >= 0) return is (on ? l.moves.Goal (i) : l.moves.At (i));
		}
	}
	if (sat && (msgid == VMSG_CHANNEL_GET || msgid == VMSG_CHANNEL_SET || msgid == VMSG_ACTION)) if (const int r = sat->Generic (msgid, context)) return r;
	return VESSEL4::clbkGeneric (msgid, prm, context);
}

DLLCLBK VESSEL *ovcInit (OBJHANDLE h, int fm) { return new DgvPayload (h, fm); }
DLLCLBK void ovcExit (VESSEL *v) { delete (DgvPayload*)v; }
