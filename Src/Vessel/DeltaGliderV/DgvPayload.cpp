// A payload of the DeltaGlider V's bay: a box with the mass, size and mesh its file gives (PayloadFile in the class's
// cfg: Config/DeltaGliderV/Payloads). It hangs in the bay by its attachment; released, it flies on its own.
// Its origin is its centre of mass, z towards the ship's nose.
#include "Orbitersdk.h"
#include "PayloadBay.h"
#include "DgvDraw.h"
#include "DgvPayloadMesh.h"
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>

class DgvPayload : public VESSEL4 {
public:
	DgvPayload (OBJHANDLE h, int fm) : VESSEL4 (h, fm) {}
	void clbkSetClassCaps (FILEHANDLE cfg) override;
	void clbkPostStep (double simt, double simdt, double mjd) override;
	void clbkVisualCreated (VISHANDLE vis, int refcount) override { if (living) living->visual = vis, living->fresh = true; }
	void clbkVisualDestroyed (VISHANDLE vis, int refcount) override { if (living && living->visual == vis) living->visual = nullptr; }
	int clbkGeneric (int msgid, int prm, void *context) override;

private:
	// the living module's inside: beds and table for day and night, its lamps and display. It follows the ship it is
	// aboard: controls mod_night, mod_light and mod_emer, the module's power, the cabin's air
	struct Living {
		UINT mesh = 0, table = 0, beds = 0;
		double state = 0, drawnAt = -1;                     // 0: day, 1: night
		bool known = false, fresh = true;                  // the first step: at once as the ship has it
		int look = -1, keys = -1;
		VISHANDLE visual = nullptr;
		SURFHANDLE screen = nullptr;
		DgvFonts fonts;
		std::vector<std::unique_ptr<MGROUP_TRANSFORM>> parts;
		~Living () { if (screen) oapiDestroySurface (screen); }
	};
	std::unique_ptr<Living> living;
	ATTACHMENTHANDLE hook = nullptr;
	void MakeLiving ();
	void Lamps (bool on, bool emergency);
	void Screen (OBJHANDLE ship);
};
const double CHANGE_TIME = 12;                          // [s] from day to night: the table away, then the beds down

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
	if (!p.mesh.empty ()) AddMesh (oapiLoadMeshGlobal (p.mesh.c_str ()));
	if (p.beds) MakeLiving ();
	hook = CreateAttachment (true, _V(0,0,0), _V(0,-1,0), _V(0,0,1), "DGVBAY");
	SetEnableFocus (false);                                 // (nothing to fly; F3 would list it)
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
	l.beds = CreateAnimation (1);
	for (int i = 0; i < 2; i++) {
		const double s = i ? -1 : 1;
		UINT *ext = i ? ExtL : ExtR, *bunk = i ? BunkL : BunkR;
		const UINT next = i ? NExtL : NExtR, nbunk = i ? NBunkL : NBunkR;
		AddAnimationComponent (l.beds, 0, 0.3, keep (new MGROUP_TRANSLATE (l.mesh, ext, next, EXT_IN * -s)));
		AddAnimationComponent (l.beds, 0.3, 0.5, keep (new MGROUP_TRANSLATE (l.mesh, ext, next, EXT_DOWN * -1.0)));
		AddAnimationComponent (l.beds, 0.4, 1, turn (bunk, nbunk, i ? BUNK_L : BUNK_R, Z, s * 90));
	}
}

void DgvPayload::clbkPostStep (double simt, double simdt, double mjd)
{
	if (!living) return;
	Living &l = *living;
	const OBJHANDLE ship = GetAttachmentStatus (hook);
	double night = 0, lamp = 0, power = 0, emer = 0;      // (the emergency lamps have a battery of their own)
	if (ship) oapiVesselChannel (ship, "sys:ctrl:mod_night", &night), oapiVesselChannel (ship, "sys:ctrl:mod_light", &lamp), oapiVesselChannel (ship, "sys:load:module_env", &power), oapiVesselChannel (ship, "sys:ctrl:mod_emer", &emer);
	const double to = night > 0.5 ? 1 : 0, was = l.state;
	if (l.known) l.state += std::clamp (to - l.state, -simdt / CHANGE_TIME, simdt / CHANGE_TIME);
	else l.state = to, l.known = ship != nullptr;
	if (l.state != was || l.fresh) {
		SetAnimation (l.table, std::min (1.0, 2 * l.state));
		SetAnimation (l.beds, std::max (0.0, 2 * l.state - 1));
	}
	if (!l.visual) return;
	Lamps (lamp > 0.5 && power > 0.5, emer > 0.5);
	const double now = oapiGetSysTime ();
	const int keys = (lamp > 0.5) | (emer > 0.5) << 1 | (l.state > 0.5) << 2;
	if (l.fresh || keys != l.keys || now - l.drawnAt > 0.5) l.drawnAt = now, l.keys = keys, Screen (ship);
	l.fresh = false;
}

void DgvPayload::Lamps (bool on, bool emergency)
{
	using namespace dgvliving;
	Living &l = *living;
	const bool night = l.state > 0.5, made = l.state >= 1, set = l.state <= 0;
	const int look = on | night << 1 | made << 2 | set << 3 | emergency << 4;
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
	show (StrapsL, NStrapsL, made), show (StrapsR, NStrapsR, made), show (Bedding, NBedding, made);
	show (Things, NThings, set);                          // (cups and book are put away first)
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
			if (l.state > 0.5) key (0, "NIGHT", true, blue, blue); else key (0, "DAY", true, white, white);
			key (170, "LIGHTS", light > 0.5, white, C::RGB_ (150, 142, 122));
			d.Text (70, 468, "65 \u00B0C", 36, hot);
			d.Box (160, 420, 120, 60, C::RGB_ (31, 122, 60)), d.Text (220, 459, "VACANT", 24, text);
		}
	}
	oapiReleaseSketchpad (skp);
}

int DgvPayload::clbkGeneric (int msgid, int prm, void *context)
{
	if (msgid == VMSG_CHANNEL_GET && living && !std::strcmp (((VESSELCHANNEL*)context)->name, "dgv:night")) { ((VESSELCHANNEL*)context)->value = living->state; return 1; }
	return VESSEL4::clbkGeneric (msgid, prm, context);
}

DLLCLBK VESSEL *ovcInit (OBJHANDLE h, int fm) { return new DgvPayload (h, fm); }
DLLCLBK void ovcExit (VESSEL *v) { delete (DgvPayload*)v; }
