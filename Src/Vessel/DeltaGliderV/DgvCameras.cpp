// The DG-V's outside cameras (see DgvCameras.h).
#include "DgvCameras.h"
#include "DeltaGliderV.h"
#include <cstdio>

namespace {
const double FOV = 50 * RAD;                             // [rad] upright, zoom 1
const char *NAME[DgvCameras::NCAM] = {"", "NOSE", "BELLY", "BAY", "TAIL"};
const struct { VECTOR3 pos, dir, up; } MOUNT[DgvCameras::NCAM] = {
	{},
	{{0, -0.385, 8.90}, {0, 0, 1}, {0, 1, 0}},            // in the docking tunnel's hatch, which moves out with the port
	{{0, -1.42, 1.60}, {0, -1, 0}, {0, 0, 1}},            // straight down; the picture's top is ahead
	{{0, 1.05, 2.75}, {0, -0.42, -1}, {0, 1, 0}},         // under the bay's front edge, looking aft
	{{0, 0.45, -7.60}, {0, -0.05, -1}, {0, 1, 0}},        // between the engines
};
std::vector<CameraMfd*> open_;
double drawnAt = 0;
}

void DgvCameras::Zoom (double by) { zoom = std::clamp (zoom * by, 1.0, 10.0); }

bool DgvCameras::Ask ()
{
	if (!picture) picture = oapiCreateSurfaceEx (W, H, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET);
	if (!picture) return false;
	RENDERVIEWSPEC v = {};
	v.hVessel = ship.GetHandle ();
	v.pos = MOUNT[at].pos, v.dir = MOUNT[at].dir, v.up = MOUNT[at].up;
	if (at == NOSE) v.pos.z += ship.door[DeltaGliderV::NOSE].pos * 1.0;
	v.fov = 2 * std::atan (std::tan (FOV / 2) / zoom);
	v.surf = picture;
	asked++;
	return oapiRenderView (&v);
}

void DgvCameras::Draw (oapi::Sketchpad *skp, DgvFonts &fonts, int w, int h)
{
	typedef DgvDraw D;
	const bool live = at && Ask ();
	if (live) {
		const double a = (double)w / h, wide = std::min (1.0, a * H / W), high = std::min (1.0, (double)W / H / a);
		RECT s = {(LONG)(W * (1 - wide) / 2), (LONG)(H * (1 - high) / 2), (LONG)(W * (1 + wide) / 2), (LONG)(H * (1 + high) / 2)}, t = {0, 0, w, h};
		skp->StretchRect (picture, &s, &t);
	}
	D d (skp, fonts, 0, 0, w, h, h / 540.0);
	if (!live) { d.Box (-1, -1, d.W + 2, d.H + 2, D::BLACK); d.Text (d.W / 2, d.H / 2 + 8, at ? "NO SIGNAL" : "CAMERA OFF", 22, D::GREY); return; }
	const double cx = d.W / 2, cy = d.H / 2;
	auto text = [&](double x, double y, const std::string &s, DWORD col, int align) { d.Text (x + 1.5, y + 1.5, s, 20, D::BLACK, align); d.Text (x, y, s, 20, col, align); };
	for (int i = 0; i < 4; i++) {                          // (the middle of the picture)
		const double x = i < 2 ? (i ? 1 : -1) : 0, y = i < 2 ? 0 : i == 2 ? -1 : 1;
		d.Line (cx + 12 * x, cy + 12 * y, cx + 34 * x, cy + 34 * y, D::GREEN, 1.6);
	}
	char b[48];
	std::snprintf (b, sizeof b, "x%.1f", zoom);
	text (16, d.H - 16, NAME[at], D::GREEN, -1);
	text (d.W - 16, d.H - 16, b, D::GREEN, 1);
	if (at == BELLY && ship.GetAltitude (ALTMODE_GROUND) < 1e4) {
		std::snprintf (b, sizeof b, "ALT %.0f m", ship.GetAltitude (ALTMODE_GROUND));
		text (cx, d.H - 16, b, D::GREEN, 0);
	}
	if (at == NOSE && ship.door[DeltaGliderV::NOSE].pos < 1) text (cx, 34, "NOSE CONE CLOSED", D::AMBER, 0);
	if (at == BAY && ship.door[DeltaGliderV::BAY].pos <= 0) text (cx, 34, "BAY CLOSED", D::AMBER, 0);
}

// ==============================================================
// The display page

int CameraMfd::Register (VESSEL4 *v)
{
	static char name[] = "External Viewer";
	MFDMODESPECEX spec;
	spec.name = name;
	spec.key = OAPI_KEY_V;
	spec.context = NULL;
	spec.msgproc = CameraMfd::MsgProc;
	return v->RegisterMFDMode (spec);
}

OAPI_MSGTYPE CameraMfd::MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam)
{
	if (msg == OAPI_MSG_MFD_OPENED) return (OAPI_MSGTYPE)(new CameraMfd (LOWORD(wparam), HIWORD(wparam), (VESSEL*)lparam));
	return 0;
}

CameraMfd::CameraMfd (DWORD w, DWORD h, VESSEL *v): MFD2 (w, h, v), dg ((DeltaGliderV*)v)
{
	open_.push_back (this);
	if (!dg->cameras.at) dg->cameras.at = DgvCameras::BELLY;
}

CameraMfd::~CameraMfd () { open_.erase (std::find (open_.begin (), open_.end (), this)); }

bool CameraMfd::Open (const VESSEL *v)
{
	for (auto *m : open_) if ((const VESSEL*)m->dg == v) return true;
	return false;
}

void CameraMfd::Step (const VESSEL *v)
{
	const double now = oapiGetSysTime ();
	if (now - drawnAt < 0.05 && now >= drawnAt) return;
	for (auto *m : open_) if ((const VESSEL*)m->dg == v) drawnAt = now, m->InvalidateDisplay ();
}

bool CameraMfd::Update (oapi::Sketchpad *skp)
{
	dg->cameras.Draw (skp, fonts, W, H);
	return true;
}

char *CameraMfd::ButtonLabel (int bt)
{
	static char *label[6] = {(char*)"NOS", (char*)"BEL", (char*)"BAY", (char*)"TAI", (char*)"Z-", (char*)"Z+"};
	return bt < 6 ? label[bt] : 0;
}

int CameraMfd::ButtonMenu (const MFDBUTTONMENU **menu) const
{
	static const MFDBUTTONMENU mnu[6] = {
		{"Nose camera", 0, 'N'}, {"Belly camera", 0, 'B'}, {"Cargo bay camera", 0, 'C'}, {"Tail camera", 0, 'T'},
		{"Zoom out", 0, 'O'}, {"Zoom in", 0, 'I'}};
	if (menu) *menu = mnu;
	return 6;
}

bool CameraMfd::ConsumeKeyBuffered (DWORD key)
{
	DgvCameras &c = dg->cameras;
	switch (key) {
	case OAPI_KEY_N: c.at = DgvCameras::NOSE; break;
	case OAPI_KEY_B: c.at = DgvCameras::BELLY; break;
	case OAPI_KEY_C: c.at = DgvCameras::BAY; break;
	case OAPI_KEY_T: c.at = DgvCameras::TAIL; break;
	case OAPI_KEY_O: c.Zoom (1 / 1.5); break;
	case OAPI_KEY_I: c.Zoom (1.5); break;
	default: return false;
	}
	InvalidateDisplay ();
	return true;
}

bool CameraMfd::ConsumeButton (int bt, int event)
{
	if (!(event & PANEL_MOUSE_LBDOWN)) return false;
	static const DWORD key[6] = {OAPI_KEY_N, OAPI_KEY_B, OAPI_KEY_C, OAPI_KEY_T, OAPI_KEY_O, OAPI_KEY_I};
	return bt >= 0 && bt < 6 && ConsumeKeyBuffered (key[bt]);
}
