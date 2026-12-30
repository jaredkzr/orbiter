// The DeltaGlider V's Systems MFD (see SystemsMfd.h).
#include "SystemsMfd.h"
#include "DeltaGliderV.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

namespace {
const char *PAGES[5] = {"POWER", "HEAT", "HULL", "AIR", "ALERTS"};
const char *RXSTATE[4] = {"OFF", "START", "ON", "SCRAM"};
const char *CREW[3] = {"nominal", "IMPAIRED", "INCAPACITATED"};
const DWORD WHITE = 0xFFFFFF, GREEN = 0x00FF00, AMBER = 0x00C0FF, RED = 0x4040FF, GREY = 0x909090; // (BGR)
}

int SystemsMfd::Register (VESSEL4 *v)
{
	static char name[] = "Systems";
	MFDMODESPECEX spec;
	spec.name = name;
	spec.key = OAPI_KEY_E;
	spec.context = NULL;
	spec.msgproc = SystemsMfd::MsgProc;
	return v->RegisterMFDMode (spec);
}

OAPI_MSGTYPE SystemsMfd::MsgProc (UINT msg, UINT mfd, WPARAM wparam, LPARAM lparam)
{
	if (msg == OAPI_MSG_MFD_OPENED) return (OAPI_MSGTYPE)(new SystemsMfd (LOWORD(wparam), HIWORD(wparam), (VESSEL*)lparam));
	return 0;
}

SystemsMfd::SystemsMfd (DWORD w, DWORD h, VESSEL *v): MFD2 (w, h, v), dg ((DeltaGliderV*)v) {}

std::vector<std::string> SystemsMfd::Switches (const DeltaGliderV *dg)
{
	std::vector<std::string> out;
	DeltaGliderV *d = const_cast<DeltaGliderV*>(dg);
	if (!d->Host().Active ()) return out;
	for (auto &c : d->Host().Sys().Desc().controls)
		if (c.positions == 2 && c.id != "rad_deployed" && c.id != "module" && c.id.compare (0, 4, "mod_") && c.id.compare (0, 5, "open_") && c.id.compare (0, 5, "lock_") && c.id != "nose_vent" && c.id != "nose_in_open" && c.id != "nose_out_open" && c.id != "suited" && c.id != "mask_drop" && c.id != "hull_hot" && c.id != "hull_over" && c.id.compare (0, 9, "cargo_arm") && c.id.compare (0, 8, "sat_feed") && c.id != "h2_dump" && c.id != "rx_count" && c.id.compare (0, 3, "cb_") && c.id.compare (0, 4, "rx1_") && c.id.compare (0, 4, "rx2_")) // (the guarded ones and the breakers: on the panel)
			out.push_back (c.id);
	return out;
}

void SystemsMfd::Line (oapi::Sketchpad *skp, int row, const char *text, DWORD col)
{
	skp->SetTextColor (col ? col : GREEN);
	skp->Text (cw / 2, (int)(ch * (row + 1.5)), text, (int)std::strlen (text));
}

bool SystemsMfd::Update (oapi::Sketchpad *skp)
{
	char buf[128];
	std::snprintf (buf, sizeof buf, "Systems: %s", PAGES[page]);
	Title (skp, buf);
	SystemsHost &h = dg->Host ();
	if (!h.Active ()) { Line (skp, 1, "No systems loaded", AMBER); Line (skp, 2, h.LoadError().c_str(), GREY); return true; }
	const osys::ShipSystems &s = h.Sys ();
	const auto &el = s.Elec ();
	// master caution / warning on every page
	bool warn = s.Warn().MasterWarning (), caut = s.Warn().MasterCaution ();
	if (warn || caut) {
		skp->SetTextColor (warn ? RED : AMBER);
		const char *t = warn ? "MASTER WARNING" : "MASTER CAUTION";
		skp->Text ((int)W - (int)(cw * (std::strlen (t) + 1)), 0, t, (int)std::strlen (t));
	}
	if (h.CrewLocked ()) { Line (skp, 0, "CREW INCAPACITATED", RED); return true; }
	int row = 0;
	switch (page) {
	case 0: { // POWER
		for (const char *rx : {"rx1", "rx2"}) {
			int st = (int)el.ReactorState (rx);
			std::snprintf (buf, sizeof buf, "%s %-5s %5.1f/%4.1f kW thr %3.0f%%", rx, RXSTATE[st & 3], el.SourceOutput (rx) / 1e3,
				el.ReactorCapacity (rx) / 1e3, 100 * el.ThrustAvailable (rx));
			Line (skp, row++, buf, st == 3 ? RED : st == 2 ? GREEN : AMBER);
		}
		std::snprintf (buf, sizeof buf, "BAT %3.0f%%  %+5.1f kW", 100 * el.BatterySoc ("bat"), el.SourceOutput ("bat") / 1e3);
		Line (skp, row++, buf);
		std::snprintf (buf, sizeof buf, "BUS A %s  B %s  ESS %s", el.BusPowered ("main_a") ? "ok" : "--", el.BusPowered ("main_b") ? "ok" : "--",
			el.BusPowered ("ess") ? "ok" : "--");
		Line (skp, row++, buf);
		row++;
		auto sw = Switches (dg);
		int rows = (int)(H / ch) - row - 3;
		int first = std::max (0, std::min (cursor - rows / 2, (int)sw.size () - rows));
		for (int i = first; i < (int)sw.size () && i < first + rows; i++) {
			bool on = s.Control (sw[i]) != 0;
			bool pw = true;
			for (auto &l : s.Desc().loads) if (l.id == sw[i]) pw = el.LoadPowered (l.id);
			std::snprintf (buf, sizeof buf, "%c %-13s %s%s", i == cursor ? '>' : ' ', sw[i].c_str (), on ? "ON " : "off", on && !pw ? " (no power)" : "");
			Line (skp, row++, buf, i == cursor ? WHITE : on ? GREEN : GREY);
		}
		break; }
	case 1: { // HEAT
		for (auto &n : s.Therm().NodeIds ()) {
			double T = s.Therm().Temp (n), mx = s.Therm().MaxTemp (n);
			std::snprintf (buf, sizeof buf, "%-13s %6.1f K", n.c_str (), T);
			Line (skp, row++, buf, mx > 0 && T > mx ? RED : GREEN);
		}
		row++;
		std::snprintf (buf, sizeof buf, "Radiator: switch %s, %s", s.Control ("rad_switch") ? "DEPLOY" : "stow",
			s.Control ("rad_deployed") ? "deployed" : dg->door[DeltaGliderV::RADIATOR].pos > 0 ? "moving" : "stowed");
		Line (skp, row++, buf);
		break; }
	case 2:   // HULL: each point's temperature and what it stands; those behind a cover only when they are in the flow, or hot
		for (int pass = 0; pass < 2; pass++) for (auto &q : dg->Skin ()) {
			const bool behind = (q.flags & HEATPOINT_COVERED) != 0;
			if (behind != (pass == 0) || (behind && !(q.flags & (HEATPOINT_EXPOSED | HEATPOINT_BURNT)))) continue;
			const char *state = q.flags & HEATPOINT_LOST ? "LOST" : q.flags & HEATPOINT_BURNT ? "BURNT" : 0;
			const double f = q.temp / q.maxtemp;
			if (state) std::snprintf (buf, sizeof buf, "%-18s %5s", q.name, state);
			else std::snprintf (buf, sizeof buf, "%-18s %5.0f/%4.0f C", q.name, q.temp - 273.15, q.maxtemp - 273.15);
			Line (skp, row++, buf, state || f > 0.93 ? RED : f > 0.82 || behind ? AMBER : GREEN);
		}
		break;
	case 3: { // AIR
		const std::string vol = s.Desc().crew.volume;
		std::snprintf (buf, sizeof buf, "Cabin %6.1f kPa", s.Air().Pressure (vol) / 1e3); Line (skp, row++, buf);
		std::snprintf (buf, sizeof buf, "pO2   %6.1f kPa", s.Air().PO2 (vol) / 1e3); Line (skp, row++, buf);
		std::snprintf (buf, sizeof buf, "pCO2  %6.2f kPa", s.Air().PCO2 (vol) / 1e3); Line (skp, row++, buf);
		std::snprintf (buf, sizeof buf, "Temp  %6.1f K (set %.0f)", s.Therm().Temp ("cabin"), s.Control ("cabin_temp_set")); Line (skp, row++, buf);
		int o2 = s.Store().Find ("o2");
		if (o2 >= 0) { std::snprintf (buf, sizeof buf, "O2 store %5.1f kg", s.Store().Mass (o2)); Line (skp, row++, buf); }
		const int n2 = s.Store().Find ("n2");
		if (n2 >= 0) { std::snprintf (buf, sizeof buf, "N2 store %5.1f kg", s.Store().Mass (n2)); Line (skp, row++, buf); }
		std::snprintf (buf, sizeof buf, "Nose airlock %5.1f kPa", s.Air().Pressure ("nose") / 1e3); Line (skp, row++, buf);
		int c = (int)s.Warn().Crew ();
		std::snprintf (buf, sizeof buf, "Crew: %s", CREW[c]);
		Line (skp, row++, buf, c ? AMBER : GREEN);
		std::snprintf (buf, sizeof buf, "Aboard: pilot, %d of %d passengers", dg->Passengers (), DeltaGliderV::MAX_PASSENGERS);
		Line (skp, row++, buf);
		if (dg->GroundContact () || dg->DockingStatus (0)) Line (skp, row++, "UP / DN: passengers aboard", GREY);
		break; }
	case 4: { // ALERTS
		auto &a = s.Warn().Active ();
		if (a.empty ()) Line (skp, row++, "No alerts");
		for (auto &x : a) {
			std::snprintf (buf, sizeof buf, "%s %s", x.level == osys::AlertLevel::Warning ? "WARN" : "CAUT", x.text.empty () ? x.code.c_str () : x.text.c_str ());
			Line (skp, row++, buf, x.level == osys::AlertLevel::Warning ? RED : AMBER);
		}
		std::snprintf (buf, sizeof buf, "Failures: %s", s.FailuresEnabled () ? "can end the flight" : "warnings only");
		Line (skp, row + 1, buf, GREY);
		break; }
	}
	return true;
}

char *SystemsMfd::ButtonLabel (int bt)
{
	static char *label[6] = {(char*)"PG", (char*)"UP", (char*)"DN", (char*)"TGL", (char*)"QS", (char*)"CLD"};
	return bt < 6 ? label[bt] : 0;
}

int SystemsMfd::ButtonMenu (const MFDBUTTONMENU **menu) const
{
	static const MFDBUTTONMENU mnu[6] = {
		{"Next page", 0, 'P'}, {"Cursor up", 0, 'U'}, {"Cursor down", 0, 'N'},
		{"Toggle switch", 0, 'T'}, {"Quick start", "(all systems on)", 'Q'}, {"Cold and dark", "(all off)", 'C'}};
	if (menu) *menu = mnu;
	return 6;
}

bool SystemsMfd::ConsumeKeyBuffered (DWORD key)
{
	SystemsHost &h = dg->Host ();
	auto sw = Switches (dg);
	switch (key) {
	case OAPI_KEY_P: page = (page + 1) % 5; InvalidateDisplay (); return true;
	case OAPI_KEY_U: if (page == 3) dg->Board (dg->Passengers () + 1); else if (cursor > 0) cursor--; InvalidateDisplay (); return true;
	case OAPI_KEY_N: if (page == 3) dg->Board (dg->Passengers () - 1); else if (cursor + 1 < (int)sw.size ()) cursor++; InvalidateDisplay (); return true;
	case OAPI_KEY_T:
		if (page == 0 && cursor < (int)sw.size ()) {
			if (sw[cursor] == "rad_switch") dg->ToggleRadiator ();
			else if (sw[cursor] == "inner_valve") dg->ToggleAirlock (osys::Airlock::INNER);
			else if (sw[cursor] == "outer_valve") dg->ToggleAirlock (osys::Airlock::OUTER);
			else if (sw[cursor] == "nose_in") dg->ToggleNose (osys::Airlock::INNER);
			else if (sw[cursor] == "nose_out") dg->ToggleNose (osys::Airlock::OUTER);
			else if (sw[cursor] == "cab_vent") dg->ToggleCabinVent ();
			else h.Toggle (sw[cursor]);
		}
		InvalidateDisplay (); return true;
	case OAPI_KEY_Q: h.QuickStart (); InvalidateDisplay (); return true;
	case OAPI_KEY_C: dg->MasterShutdown (); InvalidateDisplay (); return true;
	}
	return false;
}

bool SystemsMfd::ConsumeButton (int bt, int event)
{
	if (!(event & PANEL_MOUSE_LBDOWN)) return false;
	static const DWORD key[6] = {OAPI_KEY_P, OAPI_KEY_U, OAPI_KEY_N, OAPI_KEY_T, OAPI_KEY_Q, OAPI_KEY_C};
	return bt < 6 && ConsumeKeyBuffered (key[bt]);
}
