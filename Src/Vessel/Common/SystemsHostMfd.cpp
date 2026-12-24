// A Systems MFD for any vessel with a SystemsHost (see SystemsHostMfd.h).
#include "SystemsHostMfd.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

namespace {
std::map<VESSEL*, SystemsHostMfd::Of> &Known () { static std::map<VESSEL*, SystemsHostMfd::Of> m; return m; }
const char *PAGES[3] = {"POWER", "HEAT", "ALERTS"};
const DWORD WHITE = 0xFFFFFF, GREEN = 0x00FF00, AMBER = 0x00C0FF, RED = 0x4040FF, GREY = 0x909090; // (BGR)
}

int SystemsHostMfd::Register (VESSEL4 *v, const Of &of)
{
	Known ()[v] = of;
	static char name[] = "Systems";
	MFDMODESPECEX spec;
	spec.name = name;
	spec.key = OAPI_KEY_E;
	spec.context = NULL;
	spec.msgproc = MsgProc;
	return v->RegisterMFDMode (spec);
}

void SystemsHostMfd::Forget (VESSEL4 *v) { Known ().erase (v); }

OAPI_MSGTYPE SystemsHostMfd::MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam)
{
	if (msg == OAPI_MSG_MFD_OPENED) return (OAPI_MSGTYPE)(new SystemsHostMfd (LOWORD(wparam), HIWORD(wparam), (VESSEL*)lparam));
	return 0;
}

std::vector<std::string> SystemsHostMfd::Switches (const Of &of) const
{
	std::vector<std::string> out;
	for (auto &c : of.host->Sys ().Desc ().controls)
		if (c.positions == 2 && std::find (of.derived.begin (), of.derived.end (), c.id) == of.derived.end ()) out.push_back (c.id);
	return out;
}

void SystemsHostMfd::Line (oapi::Sketchpad *skp, int row, const char *text, DWORD col)
{
	skp->SetTextColor (col);
	skp->Text (cw / 2, (int)(ch * (row + 1.5)), text, (int)std::strlen (text));
}

bool SystemsHostMfd::Update (oapi::Sketchpad *skp)
{
	char buf[128];
	std::snprintf (buf, sizeof buf, "Systems: %s", PAGES[page]);
	Title (skp, buf);
	auto k = Known ().find (v);
	if (k == Known ().end () || !k->second.host->Active ()) { Line (skp, 1, "No systems loaded", AMBER); return true; }
	const Of &of = k->second;
	const osys::ShipSystems &s = of.host->Sys ();
	const auto &el = s.Elec ();
	const bool warn = s.Warn ().MasterWarning (), caut = s.Warn ().MasterCaution ();
	if (warn || caut) {
		skp->SetTextColor (warn ? RED : AMBER);
		const char *t = warn ? "WARNING" : "CAUTION";
		skp->Text ((int)W - (int)(cw * (std::strlen (t) + 1)), 0, t, (int)std::strlen (t));
	}
	int row = 0;
	if (page == 0) {
		for (auto &q : s.Desc ().sources) {
			const double w = el.SourceOutput (q.id);
			if (q.type == osys::SourceType::Battery) std::snprintf (buf, sizeof buf, "%-9s %3.0f%%  %+6.0f W", q.id.c_str (), 100 * el.BatterySoc (q.id), w);
			else std::snprintf (buf, sizeof buf, "%-9s       %6.0f W", q.id.c_str (), w);
			Line (skp, row++, buf, q.type == osys::SourceType::Battery && el.BatterySoc (q.id) < 0.25 ? AMBER : GREEN);
		}
		for (auto &b : s.Desc ().buses) {
			std::snprintf (buf, sizeof buf, "%-9s  %s  %6.0f W", b.id.c_str (), el.BusPowered (b.id) ? "ok" : "--", el.BusDemand (b.id));
			Line (skp, row++, buf, el.BusPowered (b.id) ? GREEN : AMBER);
		}
		if (of.status) Line (skp, row++, of.status ().c_str (), GREEN);
		row++;
		const auto sw = Switches (of);
		const int rows = std::max (1, (int)(H / ch) - row - 3), first = std::max (0, std::min (cursor - rows / 2, (int)sw.size () - rows));
		for (int i = first; i < (int)sw.size () && i < first + rows; i++) {
			const bool on = s.Control (sw[i]) != 0;
			bool powered = true;
			for (auto &l : s.Desc ().loads) if (l.id == sw[i]) powered = el.LoadPowered (l.id);
			std::snprintf (buf, sizeof buf, "%c %-11s %s%s", i == cursor ? '>' : ' ', sw[i].c_str (), on ? "ON " : "off", on && !powered ? " (idle)" : "");
			Line (skp, row++, buf, i == cursor ? WHITE : on ? GREEN : GREY);
		}
	} else if (page == 1) {
		for (auto &n : s.Therm ().NodeIds ()) {
			const double T = s.Therm ().Temp (n), top = s.Therm ().MaxTemp (n);
			std::snprintf (buf, sizeof buf, "%-11s %6.1f C", n.c_str (), T - 273.15);
			Line (skp, row++, buf, top > 0 && T > top ? RED : GREEN);
		}
	} else {
		auto &a = s.Warn ().Active ();
		if (a.empty ()) Line (skp, row++, "No alerts", GREEN);
		for (auto &x : a) {
			const bool w = x.level == osys::AlertLevel::Warning;
			std::snprintf (buf, sizeof buf, "%s %s", w ? "WARN" : "CAUT", x.text.empty () ? x.code.c_str () : x.text.c_str ());
			Line (skp, row++, buf, w ? RED : AMBER);
		}
	}
	return true;
}

char *SystemsHostMfd::ButtonLabel (int bt)
{
	static char *label[4] = {(char*)"PG", (char*)"UP", (char*)"DN", (char*)"TGL"};
	return bt < 4 ? label[bt] : 0;
}

int SystemsHostMfd::ButtonMenu (const MFDBUTTONMENU **menu) const
{
	static const MFDBUTTONMENU mnu[4] = {{"Next page", 0, 'P'}, {"Cursor up", 0, 'U'}, {"Cursor down", 0, 'N'}, {"Toggle switch", 0, 'T'}};
	if (menu) *menu = mnu;
	return 4;
}

bool SystemsHostMfd::ConsumeKeyBuffered (DWORD key)
{
	auto k = Known ().find (v);
	if (k == Known ().end () || !k->second.host->Active ()) return false;
	const auto sw = Switches (k->second);
	switch (key) {
	case OAPI_KEY_P: page = (page + 1) % 3; break;
	case OAPI_KEY_U: if (cursor > 0) cursor--; break;
	case OAPI_KEY_N: if (cursor + 1 < (int)sw.size ()) cursor++; break;
	case OAPI_KEY_T: if (page == 0 && cursor < (int)sw.size ()) k->second.host->Toggle (sw[cursor]); break;
	default: return false;
	}
	InvalidateDisplay ();
	return true;
}

bool SystemsHostMfd::ConsumeButton (int bt, int event)
{
	if (!(event & PANEL_MOUSE_LBDOWN)) return false;
	static const DWORD key[4] = {OAPI_KEY_P, OAPI_KEY_U, OAPI_KEY_N, OAPI_KEY_T};
	return bt < 4 && ConsumeKeyBuffered (key[bt]);
}
