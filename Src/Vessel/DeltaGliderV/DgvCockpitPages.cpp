// The displays of the panel's Reactors, Systems and Docking pages (DgvCockpit.h).
#include "DgvCockpit.h"
#include "DeltaGliderV.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <functional>

namespace {
using D = DgvDraw;
const DWORD LINE = D::RGB_ (150, 200, 40), DIM = D::RGB_ (44, 47, 51), ORANGE = D::RGB_ (255, 140, 60), RIM = D::RGB_ (205, 208, 212), FAINT = D::RGB_ (120, 125, 130);
std::string Fmt (const char *f, double v) { char b[48]; std::snprintf (b, sizeof b, f, v); return b; }
bool Starts (const std::string &s, const char *with) { return !s.compare (0, std::char_traits<char>::length (with), with); }
double Frac (double v, double lo, double hi) { return std::clamp ((v - lo) / (hi - lo), 0.0, 1.0); }

// a round gauge, 270 degrees from the lower left; zones: up to where [0..1], colour
struct Zone { double to; DWORD col; };
void Gauge (D &d, double x, double y, double r, double v, const std::vector<Zone> &zones, double width)
{
	auto ang = [](double f) { return (-135 + 270 * f) * RAD; };
	double from = 0;
	for (auto &z : zones) { d.Arc (x, y, r, ang (from), ang (z.to), z.col, width); from = z.to; }
	for (int i = 0; i <= 10; i++) {
		const double a = ang (i / 10.0), l = r * (i % 5 ? 0.13 : 0.2), r1 = r - width * 1.4;
		d.Line (x + r1 * std::sin (a), y - r1 * std::cos (a), x + (r1 - l) * std::sin (a), y - (r1 - l) * std::cos (a), LINE, 1.2);
	}
	const double a = ang (std::clamp (v, 0.0, 1.0));
	d.Line (x + 0.22 * r * std::sin (a), y - 0.22 * r * std::cos (a), x + 0.86 * r * std::sin (a), y - 0.86 * r * std::cos (a), D::WHITE, r > 70 ? 3 : 2);
}
void Bar (D &d, double x, double y, double w, double h, double v, DWORD col)
{
	d.Box (x + 2, y + 2, (w - 4) * std::clamp (v, 0.0, 1.0), h - 4, col);
	d.Frame (x, y, w, h, RIM, 1.2);
}
void Tank (D &d, double x, double y, double w, double h, double v, DWORD col)
{
	v = std::clamp (v, 0.0, 1.0);
	d.Box (x + 3, y + 3 + (h - 6) * (1 - v), w - 6, (h - 6) * v, col);
	d.Frame (x, y, w, h, RIM, 1.5);
}
const char *RXID[2] = {"rx1", "rx2"}, *CORE[2] = {"rx1_core", "rx2_core"};
using Rx = osys::Electrical::RxState;
}

// a legend window: lit, or its letters just to be seen
void DgvCockpit::Window (DgvDraw &d, const char *text, bool on, DWORD col)
{
	if (AllLamps ()) on = true;
	d.Text (d.W / 2, d.H / 2 + 4.3, text, 12, on ? col : DIM);
}

// ==============================================================
// Reactors

void DgvCockpit::DrawReactors (const std::string &name, DgvDraw &d)
{
	if (name == "MasterSystems") { DrawMasterSystems (d); return; }
	if (name == "Gimbals") { DrawGimbals (d); return; }
	if (name == "WinGimbal") {
		const bool aut = ship.GimbalAuto ();
		if (!ship.GimbalPower ()) Window (d, "NO HYDR", true, D::RED);
		else Window (d, aut ? "AUTO" : "MANUAL", true, aut ? D::GREEN : D::AMBER);
		return;
	}
	auto &sys = ship.Host ().Sys ();
	const auto &el = sys.Elec ();
	if (name == "WinXfeed") { const bool on = Power ("x_feed"); Window (d, on ? "CROSS-FEED" : "ISOLATED", true, on ? D::AMBER : D::WHITE); return; }
	if (name == "WinRadiator") { DrawSystems (name, d); return; }
	if (name == "WinRadRequired") {
		const bool need = el.ReactorState ("rx1") == Rx::On || el.ReactorState ("rx2") == Rx::On;
		Window (d, "RADIATOR REQUIRED", need && ship.door[DeltaGliderV::RADIATOR].pos < 1, D::AMBER);
		return;
	}
	const int i = name.find ("Rx2") != std::string::npos;
	const Rx st = el.ReactorState (RXID[i]);
	const std::string pre = i ? "Rx2" : "Rx1";
	if (name == "Win" + pre + "Off") Window (d, "OFF", st == Rx::Off, D::WHITE);
	else if (name == "Win" + pre + "Starting") Window (d, "STARTING", st == Rx::Starting, D::AMBER);
	else if (name == "Win" + pre + "On") Window (d, "ON", st == Rx::On, D::GREEN);
	else if (name == "Win" + pre + "Scram") Window (d, "SCRAM", st == Rx::Scrammed, D::RED);
	else if (name == "Win" + pre + "Cooling") Window (d, "COOLING", el.CoolFlow (RXID[i]) > 0, D::BLUE);
	else if (name == "Win" + pre + "Manual") Window (d, "MANUAL", Sw (i ? "rx2_manual" : "rx1_manual") != 0, D::AMBER);
	else if (name == "Win" + pre + "Inhibited") Window (d, "INHIBITED", Sw (i ? "rx2_inhibit" : "rx1_inhibit") != 0, D::RED);
	else if (name == "Read" + pre + "Time") {
		// starting: the time left; running: until the core reaches its derating temperature
		double t = -1;
		if (st == Rx::Starting && Sw (i ? "rx2_mstart" : "rx1_mstart") == 0) { for (auto &s : sys.Desc ().sources) if (s.id == RXID[i]) t = std::max (0.0, s.startTime - el.ReactorElapsed (RXID[i])); }
		else if (st == Rx::On) t = sys.TimeToLimit (RXID[i]);
		const std::string s = t < 0 || t > 360000 ? "- - -" : t < 600 ? Fmt ("%.0f:", std::floor (t / 60)) + Fmt ("%02.0f", std::floor (std::fmod (t, 60))) : t < 7200 ? Fmt ("%.0f m", t / 60) : Fmt ("%.0f h", t / 3600);
		d.Text (d.W - 6, d.H / 2 + 6, s, 16, st == Rx::Starting ? D::AMBER : D::GREEN, 1);
	}
	else if (name == "Gauges" + pre) DrawRxGauges (i, d);
	else if (name == "Integrity" + pre) {
		const double c = el.CoreCondition (RXID[i]);
		const DWORD col = c > 0.7 ? LINE : c > 0.3 ? D::AMBER : D::RED;
		d.Text (d.W / 2, 25, "CORE", 12.5, LINE);
		d.Text (d.W / 2, 39, "INTEGRITY", 12.5, LINE);
		Tank (d, 43, 52, 48, 190, c, col);
		for (int k = 0; k <= 4; k++) d.Line (32, 52 + 47.5 * k, 41, 52 + 47.5 * k, D::WHITE, 1.3);
		d.Text (d.W / 2, 274, Fmt ("%.0f %%", std::floor (c * 100)), 18, c > 0.7 ? D::GREEN : col);
	}
}

void DgvCockpit::DrawRxGauges (int i, DgvDraw &d)
{
	auto &sys = ship.Host ().Sys ();
	const auto &el = sys.Elec ();
	const double T = sys.Therm ().Temp (CORE[i]), n = el.NeutronPower (RXID[i]), inner = d.W - 44;
	const osys::SourceDesc *src = nullptr;
	for (auto &s : sys.Desc ().sources) if (s.id == RXID[i]) src = &s;
	if (!src) return;
	const double limit = src->limitTemp, scramT = src->scramTemp;
	auto at = [](double K) { return Frac (K, 300, 900); };
	const DWORD tc = T < limit ? D::GREEN : T < scramT ? D::AMBER : D::RED;
	Gauge (d, 141, 109, 87, at (T), {{at (limit), LINE}, {at (scramT), D::YELLOW}, {1, D::RED}}, 6);
	d.Text (141, 157, Fmt ("%.0f K", T), 18, tc);
	d.Text (80, 198, "300", 11, LINE, 0, false); d.Text (203, 198, "900", 11, LINE, 0, false);
	d.Text (141, 217, "CORE TEMPERATURE", 12.5, LINE);
	const Rx st = el.ReactorState (RXID[i]);
	const double flux = st == Rx::On ? n : st == Rx::Starting ? n * 0.999 : 0;
	Gauge (d, 421, 109, 87, flux, {{0.03, D::YELLOW}, {0.97, LINE}, {1, D::YELLOW}}, 6);
	d.Text (421, 157, flux <= 0 ? "0 %" : flux < 0.001 ? Fmt ("%.0e", flux) : flux < 0.1 ? Fmt ("%.1f %%", flux * 100) : Fmt ("%.0f %%", flux * 100), 18, D::GREEN);
	d.Text (360, 198, "0", 11, LINE, 0, false); d.Text (483, 198, "100", 11, LINE, 0, false);
	d.Text (421, 217, "NEUTRON FLUX", 12.5, LINE);

	// where the heat goes: into the propellant, the ship's electricity, the radiator
	double thrust = 0;                                    // [W] of the jets this reactor heats: its main engine, half of the others
	auto jet = [&](THRUSTER_HANDLE t, double share) { thrust += share * ship.GetThrusterLevel (t) * ship.GetThrusterMax0 (t) * ship.GetThrusterIsp0 (t) / 2; };
	jet (ship.GetGroupThruster (THGROUP_MAIN, i), 1);
	for (THGROUP_TYPE g : {THGROUP_HOVER, THGROUP_RETRO}) for (DWORD k = 0; k < ship.GetGroupThrusterCount (g); k++) jet (ship.GetGroupThruster (g, k), 0.5);
	const double elec = st == Rx::On ? el.SourceOutput (RXID[i]) : 0, waste = elec * (1 / src->efficiency - 1), sum = thrust + elec + waste;
	d.Text (22, 261, "THERMAL POWER", 12, D::WHITE, -1);
	d.Text (d.W - 22, 261, sum >= 1e9 ? Fmt ("%.2f GW", sum / 1e9) : sum >= 1e6 ? Fmt ("%.0f MW", sum / 1e6) : Fmt ("%.1f kW", sum / 1e3), 12, D::GREEN, 1);
	double x = 24;
	const struct { const char *n; double w; DWORD col; } part[3] = {{"THRUST", thrust, D::BLUE}, {"ELEC", elec, D::YELLOW}, {"RADIATOR", waste, ORANGE}};
	if (sum > 0) for (auto &p : part) {
		const double w = (inner - 4) * p.w / sum;
		if (w < 1) continue;
		d.Box (x, 271, w, 21, p.col);
		if (w > 72 || (w > 40 && p.n[0] == 'E')) d.Text (x + w / 2, 286, p.n, 11.5, D::BLACK);
		x += w;
	}
	d.Frame (22, 269, inner, 25, RIM, 1.3);
	// decay heat, after the reactor stopped; the interlock: it starts again only below its derating temperature
	osys::Electrical::RxSave s;
	double decay = 0;
	if (st != Rx::On && el.GetReactor (RXID[i], s)) decay = osys::Electrical::DecayEnergy (src->decayFraction, s.p0, s.opTime, s.since, s.since + 1);
	d.Text (22, 326, "DECAY HEAT", 12, D::WHITE, -1);
	if (decay > 0) d.Text (120, 326, decay >= 1e6 ? Fmt ("%.1f MW", decay / 1e6) : Fmt ("%.1f kW", decay / 1e3), 12, ORANGE, -1);
	d.Text (d.W - 22, 326, Fmt ("RESTART INTERLOCK %.0f K", limit), 12, T < limit ? D::GREEN : D::RED, 1);
	Bar (d, 22, 332, inner, 14, s.p0 > 0 ? decay / (src->decayFraction * s.p0) : 0, ORANGE);
}

void DgvCockpit::DrawMasterSystems (DgvDraw &d)
{
	const auto P = D::P;
	auto &sys = ship.Host ().Sys ();
	const auto &el = sys.Elec ();
	d.Text (304, 32, "HYDROGEN FEED", 13, D::BLUE);
	d.Line (34, 42, 574, 42, D::BLUE, 5);
	const bool feed = Power ("x_feed");
	for (double x = 240; x < 368; x += 24) d.Line (x, 220, std::min (x + (feed ? 24 : 15), 368.0), 220, feed ? D::AMBER : FAINT, 2);
	d.Text (304, 208, "X-FEED", 11.5, feed ? D::AMBER : FAINT);
	for (int i = 0; i < 2; i++) {
		const double x = i ? 460 : 148;
		const Rx st = el.ReactorState (RXID[i]);
		const double T = sys.Therm ().Temp (CORE[i]), n = el.NeutronPower (RXID[i]);
		const THRUSTER_HANDLE th = ship.GetGroupThruster (THGROUP_MAIN, i);
		const double lvl = ship.GetThrusterLevel (th), flow = lvl * ship.GetThrusterMax0 (th) / ship.GetThrusterIsp0 (th), cool = el.CoolFlow (RXID[i]);
		const bool open = Power ("main_valves");
		const DWORD pipe = open || cool > 0 ? D::BLUE : D::RGB_ (36, 72, 88);
		// the feed and its valve
		d.Line (x, 44, x, 124, pipe, 3.5);
		d.Box (x - 11, 57, 22, 20, D::BLACK);
		d.Path ({P (x - 9, 58), P (x + 9, 75), P (x + 9, 58), P (x - 9, 75)}, pipe, 2, true);
		// the vessel, the core glowing with its heat, the drums turned by the power
		d.Path ({P (x - 80, 102), P (x + 80, 102), P (x + 92, 114), P (x + 92, 282), P (x + 80, 294), P (x - 80, 294), P (x - 92, 282), P (x - 92, 114)}, D::WHITE, 2.2, true);
		const double g = Frac (T, 300, 750);
		d.Box (x - 46, 122, 92, 152, D::RGB_ ((int)(40 + 215 * g), (int)(18 + 105 * g), (int)(14 + 28 * g)));
		for (int k = -1; k <= 1; k++) d.Line (x + 23 * k, 122, x + 23 * k, 274, D::BLACK, 2.2);
		d.Frame (x - 46, 122, 92, 152, D::WHITE, 1.3);
		// (absorber, red: towards the core when shut)
		const double turn = (st == Rx::On ? 0.25 + 0.75 * n : st == Rx::Starting ? 0.15 : 0) * PI;
		for (int k = 0; k < 4; k++) for (int side : {-1, 1}) {
			const double cx = x + side * 69, cy = 138 + 40 * k, a0 = (side < 0 ? PI05 : -PI05) + turn * side;
			std::vector<oapi::FVECTOR2> half;
			for (int m = 0; m <= 12; m++) { const double a = a0 - PI05 + PI * m / 12; half.push_back (P (cx + 16 * std::sin (a), cy - 16 * std::cos (a))); }
			d.Fill (half, D::RED);
			d.Arc (cx, cy, 16, 0, PI2, D::WHITE, 1.5);
		}
		// the nozzle and its jet, turned with the gimbal's yaw (from above: the nose pushed right swings them right)
		const double yaw = ship.GimbalAt (i).yaw * RAD, c = std::cos (yaw), s1 = std::sin (yaw);
		auto N = [&](double u, double v) { return P (x + u * c + (v - 312) * s1, 312 + (v - 312) * c - u * s1); };
		if (lvl > 0.005) {
			const double w = 0.35 + 0.65 * lvl;
			d.Fill ({N (-13, 338), N (13, 338), N (52, 338 + 116 * w), N (-52, 338 + 116 * w)}, D::RGB_ (24 + (int)(20 * lvl), 70 + (int)(40 * lvl), 88 + (int)(50 * lvl)));
		}
		d.Path ({P (x - 46, 294), N (-14, 336), N (-58, 424), N (58, 424), N (14, 336), P (x + 46, 294)}, D::WHITE, 2.2);
		const int mode = RxMode (i);
		const char *s = st == Rx::Off ? "OFF" : st == Rx::Starting ? "STARTING" : st == Rx::Scrammed ? "SCRAM" : lvl > 0.005 ? "THRUST"
			: Sw (i ? "rx2_manual" : "rx1_manual") != 0 ? "MANUAL" : mode == 1 ? "COLD STANDBY" : mode == 4 ? "HOT STANDBY" : "POWER";
		d.Text (x, 477, std::string (i ? "RX 2  " : "RX 1  ") + s, 15, st == Rx::On ? D::GREEN : st == Rx::Off ? FAINT : st == Rx::Scrammed ? D::RED : D::AMBER);
		d.Text (x, 501, Fmt ("%.2f kg/s", flow + cool), 15, D::BLUE);
	}
}

// the main engines' gimbals: a dial an engine, 15 degrees to its ring; the dot where the thrust pushes the nose, the green
// circle where it passes through the centre of mass, the white one what is set by hand
void DgvCockpit::DrawGimbals (DgvDraw &d)
{
	const bool aut = ship.GimbalAuto (), hyd = ship.GimbalPower ();
	const DeltaGliderV::Gimbal cg = ship.GimbalTrue ();
	const double r = 58, k = r / DeltaGliderV::GIMBAL_MAX, cy = 66;
	for (int i = 0; i < 2; i++) {
		const double cx = d.W * (i ? 0.75 : 0.25);
		const DeltaGliderV::Gimbal &g = ship.GimbalAt (i), set = ship.GimbalSet (i);
		d.Line (cx - r, cy, cx + r, cy, FAINT, 1);
		d.Line (cx, cy - r, cx, cy + r, FAINT, 1);
		for (int m = 1; m <= 3; m++) d.Arc (cx, cy, r * m / 3, 0, PI2, m == 3 ? LINE : FAINT, m == 3 ? 1.8 : 1);
		d.Arc (cx + cg.yaw * k, cy - cg.pitch * k, 7.5, 0, PI2, D::GREEN, 1.8);
		if (!aut) d.Arc (cx + set.yaw * k, cy - set.pitch * k, 5, 0, PI2, D::WHITE, 1.5);
		std::vector<oapi::FVECTOR2> dot;
		for (int m = 0; m < 14; m++) dot.push_back (D::P (cx + g.yaw * k + 3.4 * std::cos (PI2 * m / 14), cy - g.pitch * k + 3.4 * std::sin (PI2 * m / 14)));
		d.Fill (dot, !hyd ? D::RED : aut ? D::GREEN : D::AMBER);
		auto part = [](double v, const char *plus, const char *minus) { return Fmt ("%.1f", std::fabs (v)) + (std::fabs (v) < 0.05 ? "" : v > 0 ? plus : minus); };
		d.Text (cx - 8, 145, part (g.pitch, " UP", " DN"), 12, D::GREEN, 1);
		d.Text (cx + 8, 145, part (g.yaw, " R", " L"), 12, D::GREEN, -1);
	}
	// thrust vectoring: dark off (in MANUAL and without hydraulics too), green on, the box lit while the engines steer
	const bool on = AllLamps () || (ship.Vectoring () && hyd), lit = AllLamps () || (on && ship.Steering ());
	if (lit) d.Box (d.W / 2 - 37, 118.5, 74, 14, D::GREEN);
	d.Text (d.W / 2, 129.3, "VECTORING", 10.5, lit ? D::BLACK : on ? D::GREEN : DIM);
}

// ==============================================================
// Systems

void DgvCockpit::DrawSystems (const std::string &name, DgvDraw &d)
{
	auto &sys = ship.Host ().Sys ();
	const auto &el = sys.Elec ();
	if (name == "Battery") {
		const double soc = el.BatterySoc ("bat");
		d.Box (2, 2, (d.W - 4) * std::clamp (soc, 0.0, 1.0), d.H - 4, soc > 0.3 ? D::RGB_ (14, 100, 38) : D::RGB_ (140, 50, 20));
		d.Text (d.W / 2, d.H / 2 + 4.3, Fmt ("BATTERY  %.0f %%", soc * 100), 12, D::WHITE);
	}
	else if (Starts (name, "WinBus")) {
		const bool on = el.BusPowered (name == "WinBusA" ? "main_a" : name == "WinBusB" ? "main_b" : "ess");
		Window (d, name == "WinBusA" ? "BUS A" : name == "WinBusB" ? "BUS B" : "ESSENTIAL", true, on ? D::GREEN : D::RED);
	}
	else if (name == "ReactorOutput") {
		d.Text (d.W / 2, 19, "REACTOR OUTPUT", 12, LINE);
		const char *st[4] = {"OFF", "START", "ON", "SCRAM"};
		double cap = 0, need = 0;
		for (int i = 0; i < 2; i++) {
			const Rx s = el.ReactorState (RXID[i]);
			cap += el.ReactorCapacity (RXID[i]);
			d.Text (10, 47 + 24 * i, std::string (i ? "RX 2  " : "RX 1  ") + st[(int)s], 11.5, D::WHITE, -1);
			d.Text (d.W - 10, 47 + 24 * i, Fmt ("%.1f kW", el.SourceOutput (RXID[i]) / 1e3), 12, D::GREEN, 1);
		}
		for (const char *b : {"main_a", "main_b", "ess"}) need += el.BusDemand (b);
		d.Text (10, 100, "LOAD", 11.5, D::WHITE, -1);
		d.Text (d.W - 10, 100, Fmt ("%.1f", need / 1e3) + Fmt ("/%.0f", cap / 1e3), 11.5, need > cap ? D::AMBER : D::GREEN, 1);
		Bar (d, 10, 106, d.W - 20, 12, cap > 0 ? need / cap : 0, need > cap ? D::AMBER : D::GREEN);
	}
	else if (name == "WinDump") Window (d, "DUMPING", Sw ("h2_dump") != 0 && Power ("aux_valves"), D::RED);
	else if (name == "WinRadiator") {
		const DgvDoor &q = ship.door[DeltaGliderV::RADIATOR];
		Window (d, q.pos >= 1 ? "EXTENDED" : q.pos <= 0 ? "RETRACTED" : "MOVING", true, q.pos >= 1 ? D::GREEN : q.pos <= 0 ? D::WHITE : D::AMBER);
	}
	else if (name == "Propellant") DrawPropellant (d);
	else if (name == "Temperatures") {
		// the hull from above, its points as warm as they are: green, amber near what they stand, red over it, crossed out
		// gone; what lies behind the skin (the docking port, the wells) as a square, only while it is in the flow
		d.Text (d.W / 2, 18, "HULL TEMPERATURE", 12.5, LINE);
		const double k = 9.0, cx = d.W / 2, cy = 142;
		auto at = [&](double x, double z) { return D::P (cx + x * k, cy - z * k); };
		static const double OUT[][2] = {{0.35, 10.6}, {1.0, 9.4}, {1.45, 8}, {1.85, 6.4}, {2.2, 4.4}, {2.45, 3.2}, {4.1, 0.8}, {5.1, -0.4}, {7.5, -3}, {8.7, -3.6}, {9, -7.4}, {7.6, -7.2}, {3.2, -7.2}, {2.6, -8}, {1, -8}};
		std::vector<oapi::FVECTOR2> hull;
		const int n = sizeof OUT / sizeof OUT[0];
		for (int i = 0; i < 2 * n; i++) hull.push_back (i < n ? at (OUT[i][0], OUT[i][1]) : at (-OUT[2 * n - 1 - i][0], OUT[2 * n - 1 - i][1]));
		d.Path (hull, LINE, 1.6, true);
		const HEATPOINTINFO *worst = nullptr;
		double most = -1;
		std::vector<oapi::FVECTOR2> put;                      // (one behind the other or below it: side by side)
		for (auto &q : ship.Skin ()) {
			const bool behind = (q.flags & HEATPOINT_COVERED) != 0, gone = (q.flags & (HEATPOINT_LOST | HEATPOINT_BURNT)) != 0;
			if (behind && !(q.flags & (HEATPOINT_EXPOSED | HEATPOINT_BURNT))) continue;
			const double f = q.temp / q.maxtemp;
			const DWORD col = gone || f > 0.93 ? D::RED : f > 0.82 ? ORANGE : D::GREEN;
			auto p = at (q.pos.x == 0 ? 0 : std::copysign (std::max (std::fabs (q.pos.x), 0.75), q.pos.x), q.pos.z);
			for (bool moved = true; moved; ) {
				moved = false;
				for (auto &o : put) if (std::fabs (o.x - p.x) < 10 && std::fabs (o.y - p.y) < 10) p.y = o.y + 11, moved = true;
			}
			put.push_back (p);
			if (gone) { d.Line (p.x - 4, p.y - 4, p.x + 4, p.y + 4, col, 2); d.Line (p.x - 4, p.y + 4, p.x + 4, p.y - 4, col, 2); }
			else if (behind) d.Box (p.x - 4.5, p.y - 4.5, 9, 9, col);
			else { std::vector<oapi::FVECTOR2> dot; for (int m = 0; m < 12; m++) dot.push_back (D::P (p.x + 4 * std::cos (PI2 * m / 12), p.y + 4 * std::sin (PI2 * m / 12))); d.Fill (dot, col); }
			if (!gone && f > most) most = f, worst = &q;
		}
		if (worst) {
			std::string l = worst->name;
			for (char &c : l) c = (char)std::toupper ((unsigned char)c);
			const DWORD col = most > 0.93 ? D::RED : most > 0.82 ? ORANGE : D::GREEN;
			d.Text (d.W / 2, 257, l, 10.5, D::WHITE);
			d.Text (d.W / 2, 273, Fmt ("%.0f", worst->temp - 273.15) + Fmt (" / %.0f °C", worst->maxtemp - 273.15), 12, col);
		}
		const struct { const char *n, *node; double cold, hot; } q[3] = {{"CABIN", "cabin", 14, 30}, {"AVIONICS", "avionics", -10, 47}, {"RADIATOR", "radiator", 0, 100}};
		for (int i = 0; i < 3; i++) {
			const double T = sys.Therm ().Temp (q[i].node) - 273.15, y = 291 + 14.5 * i;
			d.Text (13, y, q[i].n, 11, D::WHITE, -1);
			d.Text (d.W - 13, y, Fmt ("%.0f °C", T), 11, T < q[i].cold ? D::BLUE : T > q[i].hot ? ORANGE : D::GREEN, 1);
		}
	}
	else if (name == "ReadCabin" || name == "ReadLock") {
		const double p = sys.Air ().Pressure (name == "ReadCabin" ? "cabin" : "airlock") / 1e3;
		d.Text (d.W - 8, d.H / 2 + 6, Fmt (p < 9.95 ? "%.1f" : "%.0f", p), 16, p > 70 ? D::GREEN : D::AMBER, 1);
	}
	else if (name == "Atmosphere") {
		const auto &air = sys.Air ();
		d.Text (d.W / 2, 20, "CABIN ATMOSPHERE", 12.5, LINE);
		const double p = air.Pressure ("cabin") / 1e3, o = air.PO2 ("cabin") / 1e3, c = air.PCO2 ("cabin") / 1e3;
		// (the zones: the alerts' limits)
		const double x[3] = {d.W / 6, d.W / 2, d.W * 5 / 6}, r = 38;
		Gauge (d, x[0], 76, r, p / 120, {{55 / 120.0, D::RED}, {70 / 120.0, D::YELLOW}, {1, LINE}}, 4);
		Gauge (d, x[1], 76, r, o / 32, {{16 / 32.0, D::RED}, {19 / 32.0, D::YELLOW}, {1, LINE}}, 4);
		Gauge (d, x[2], 76, r, c / 1.5, {{0.7 / 1.5, LINE}, {1 / 1.5, D::YELLOW}, {1, D::RED}}, 4);
		const DWORD G = D::GREEN;
		d.Text (x[0], 122, Fmt ("%.0f kPa", p), 11.5, p < 70 ? D::AMBER : G); d.Text (x[1], 122, Fmt ("%.1f kPa", o), 11.5, o < 19 ? D::AMBER : G); d.Text (x[2], 122, Fmt ("%.2f kPa", c), 11.5, c > 0.7 ? D::AMBER : G);
		d.Text (x[0], 139, "PRESSURE", 11.5, LINE); d.Text (x[1], 139, "O2 PARTIAL", 11.5, LINE); d.Text (x[2], 139, "CO2 PARTIAL", 11.5, LINE);
		for (int i = 0; i < 2; i++) {
			const int k = sys.Store ().Find (i ? "n2" : "o2");
			const double y = 174 + 40 * i;
			d.Text (16, y, i ? "N2 STORE" : "O2 STORE", 12, D::WHITE, -1);
			if (k >= 0) { d.Text (d.W - 16, y, Fmt ("%.1f kg", sys.Store ().Mass (k)), 12, G, 1); Bar (d, 16, y + 5, d.W - 32, 12, sys.Store ().Mass (k) / std::max (1e-6, sys.Store ().Capacity (k)), G); }
		}
		const double days = ship.Supplies ();                 // (the bar: a fortnight)
		d.Text (16, 254, "FOOD, WATER, OXYGEN", 12, D::WHITE, -1), d.Text (d.W - 16, 254, Fmt (days < 9.95 ? "%.1f d" : "%.0f d", days), 12, days < 2 ? D::AMBER : G, 1);
		Bar (d, 16, 259, d.W - 32, 12, days / 14, days < 2 ? D::AMBER : G);
		const osys::CrewStatus crew = sys.Warn ().Crew ();
		d.Text (d.W / 2, 305, crew == osys::CrewStatus::Nominal ? "CREW NOMINAL" : crew == osys::CrewStatus::Impaired ? "CREW IMPAIRED" : "CREW LOST", 14, crew == osys::CrewStatus::Nominal ? G : D::RED);
	}
	else if (name == "Caution") DrawCaution (d);
	else if (name == "WinLockInner" || name == "WinLockOuter") {
		const auto k = name == "WinLockInner" ? osys::Airlock::INNER : osys::Airlock::OUTER;
		const double p = ship.Lock ().Pos (k);
		const bool wait = p <= 0 && Sw (k == osys::Airlock::INNER ? "inner_valve" : "outer_valve") != 0;
		Window (d, p >= 1 ? "OPEN" : wait ? "EQUALISE" : p <= 0 ? "CLOSED" : "MOVING", true, p >= 1 ? D::GREEN : p <= 0 && !wait ? D::WHITE : D::AMBER);
	}
	else if (name == "WinCabVent") { const bool on = Sw ("cab_vent") != 0; Window (d, on ? "OPEN" : "CLOSED", true, on ? D::AMBER : D::WHITE); }
	else if (name == "ReadExt") { const double p = ship.GetAtmPressure () / 1e3; d.Text (d.W - 8, d.H / 2 + 6, Fmt (p < 9.95 ? "%.1f" : "%.0f", p), 16, p > 70 ? D::GREEN : D::AMBER, 1); }
	else DrawDocking (name, d);                            // (the top hatch and the nose lock)
}

void DgvCockpit::DrawPropellant (DgvDraw &d)
{
	d.Text (d.W / 2, 22, "PROPELLANT STATUS", 12.5, LINE);
	auto kilo = [](double v) { std::string s = Fmt ("%.0f", v); if (s.size () > 3) s.insert (s.size () - 3, " "); return s; };
	auto item = [&](double x, double y, const char *l, const std::string &v, DWORD col) { d.Text (x, y, l, 10.5, D::WHITE, -1); d.Text (x, y + 19, v, 14.5, col, -1); };
	for (int i = 0; i < 2; i++) {
		const PROPELLANT_HANDLE ph = ship.Tank (i);
		if (!ph) continue;
		const double x = i ? 172 : 18, m = ship.GetPropellantMass (ph), f = m / std::max (1.0, ship.GetPropellantMaxMass (ph));
		double flow = ship.GetPropellantFlowrate (ph);
		if (!i) flow += ship.Host ().Sys ().Elec ().CoolFlow ("rx1") + ship.Host ().Sys ().Elec ().CoolFlow ("rx2");
		d.Text (x + 18, 46, i ? "RCS" : "H2", 12, D::WHITE);
		Tank (d, x, 54, 36, 132, f, f < 0.1 ? D::RED : i ? D::YELLOW : D::BLUE);
		item (x + 48, 66, "Mass [kg]", kilo (m), D::GREEN);
		item (x + 48, 114, "Flow [kg/s]", Fmt ("%.2f", flow), D::GREEN);
		item (x + 48, 162, "Level", Fmt ("%.0f %%", f * 100), f < 0.1 ? D::RED : D::GREEN);
	}
	d.Line (304, 40, 304, 200, FAINT, 1.3);
	VECTOR3 G = {0, 0, 0};
	ship.GetWeightVector (G);
	const double w = length (G) / 9806.65, lift = ship.HoverLift () / 9806.65;
	item (318, 66, "Weight here [t]", Fmt ("%.1f", w), D::GREEN);
	item (318, 114, "Hover lift here [t]", Fmt ("%.1f", lift), D::GREEN);
	item (318, 162, "Hover margin [t]", Fmt ("%+.1f", lift - w), lift > w ? D::GREEN : D::AMBER);
}

void DgvCockpit::DrawCaution (DgvDraw &d)
{
	std::vector<std::string> list[3];                     // warnings, cautions, advisories
	for (auto &a : ship.Host ().Sys ().Warn ().Active ()) list[a.level == osys::AlertLevel::Warning ? 0 : 1].push_back (a.text);
	for (auto &c : ship.Host ().Sys ().Desc ().controls) if (Starts (c.id, "cb_") && Sw (c.id.c_str ()) == 0) {
		std::string n = c.id.substr (3);
		for (char &k : n) k = k == '_' ? ' ' : (char)std::toupper ((unsigned char)k);
		list[1].push_back (n + " BREAKER OPEN");
	}
	auto &adv = list[2];
	if (ship.door[DeltaGliderV::RADIATOR].pos > 0) adv.push_back (ship.door[DeltaGliderV::RADIATOR].pos < 1 ? "RADIATOR MOVING" : "RADIATOR EXTENDED");
	if (const auto &b = ship.door[DeltaGliderV::BRAKE]; b.target > 0.5 && b.pos < 0.99 && ship.GetDynPressure () > 25e3) adv.push_back ("AIRBRAKE HELD BY AIR LOAD");
	if (ship.door[DeltaGliderV::BAY].pos > 0) adv.push_back ("BAY DOORS OPEN");
	if (ship.Lock ().Open (osys::Airlock::INNER)) adv.push_back ("AIRLOCK INNER OPEN");
	if (ship.Lock ().Open (osys::Airlock::OUTER)) adv.push_back ("AIRLOCK OUTER OPEN");
	if (ship.NoseHatch (osys::Airlock::INNER) > 0) adv.push_back ("NOSE LOCK INNER OPEN");
	if (ship.NoseHatch (osys::Airlock::OUTER) > 0) adv.push_back ("NOSE LOCK OUTER OPEN");
	if (Sw ("cab_vent") != 0) adv.push_back ("CABIN VENT OPEN");
	if (Sw ("suited") != 0) adv.push_back ("CREW IN SUITS");
	if (ship.door[DeltaGliderV::HATCH].pos > 0) adv.push_back ("TOP HATCH OPEN");
	if (ship.door[DeltaGliderV::NOSE].pos > 0) adv.push_back ("NOSECONE OPEN");
	if (Sw ("rx1_manual") != 0) adv.push_back ("REACTOR 1 MANUAL");
	if (Sw ("rx2_manual") != 0) adv.push_back ("REACTOR 2 MANUAL");
	if (Power ("x_feed")) adv.push_back ("THERMAL CROSS-FEED");
	if (Sw ("park_brk") != 0) adv.push_back ("PARKING BRAKE SET");
	const char *head[3] = {"WARNING", "CAUTION", "ADVISORY"};
	const DWORD col[3] = {D::RED, D::AMBER, D::GREEN};
	const double x[3] = {20, 470, 920}, wide = 450;        // a column for each kind, two for the advisories; what has no room is counted
	const int rows = std::max (1, (int)((d.H - 40) / 25));
	for (int i = 0; i < 3; i++) {
		d.Text (x[i], 27, head[i], 17, list[i].empty () ? D::GREEN : col[i], -1);
		if (list[i].empty ()) { d.Text (x[i], 54, "NONE", 17, D::GREEN, -1, false); continue; }
		const int room = rows * (i == 2 ? 2 : 1), n = (int)list[i].size (), show = n <= room ? n : room - 1;
		for (int k = 0; k < std::min (n, room); k++) d.Text (x[i] + wide * (k / rows), 54 + 25 * (k % rows), k < show ? list[i][k] : Fmt ("AND %.0f MORE", n - show), 17, col[i], -1, false);
	}
}

// a legend over the displays: red or amber with an alert of its kind, dark otherwise
void DgvCockpit::DrawLegend (const std::string &name, DgvDraw &d)
{
	const std::string what = name.substr (4);
	int level = 0;                                         // 1 amber, 2 red
	bool hull = false;                                     // (the ice's legend says HULL while the hull is too hot: never both)
	if (ship.Host ().Active ()) for (auto &a : ship.Host ().Sys ().Warn ().Active ()) {
		const std::string &c = a.code;
		const auto has = [&](const char *w) { return c.find (w) != std::string::npos; };
		const char *of = Starts (c.c_str (), "RX_") || Starts (c.c_str (), "NODE_HOT:rx") ? (has ("rx2") ? "Rx2" : "Rx1") : has ("hydraulic") ? "Hyd" : c == "WINDSHIELD_ICE" || has ("windshield") || Starts (c.c_str (), "HULL_") ? "Ice" : has ("H2_STORE") || has ("valves") ? "Prop"
			: Starts (c.c_str (), "BUS_DEAD") || Starts (c.c_str (), "BAT_LOW") || Starts (c.c_str (), "LOAD_SHED") || Starts (c.c_str (), "FUSE") || Starts (c.c_str (), "NODE_HOT") ? "Elec" : "Cabin";
		if (what == of) level = std::max (level, a.level == osys::AlertLevel::Warning ? 2 : 1), hull = hull || Starts (c.c_str (), "HULL_");
	}
	auto &door = ship.door;
	if (what == "Doors") for (int k : {DeltaGliderV::NOSE, DeltaGliderV::HATCH, DeltaGliderV::BAY, DeltaGliderV::RADIATOR}) if (door[k].pos > 0) level = 1;
	if (what == "Doors" && (ship.Lock ().Open (osys::Airlock::OUTER) || ship.NoseHatch (osys::Airlock::OUTER) > 0)) level = 1;
	if (what == "Elec" && ship.Host ().Active ()) for (auto &c : ship.Host ().Sys ().Desc ().controls) if (Starts (c.id.c_str (), "cb_") && Sw (c.id.c_str ()) == 0) level = std::max (level, 1);   // (a breaker open: a caution)
	if (what == "Hyd" && !level && !Power ("hydraulics")) level = 1;
	if (what == "Prop" && (ship.MainHydrogen () < 0.1 || ship.RcsPropellant () < 0.1)) level = std::max (level, 1);
	if (AllLamps ()) level = 1;
	static const std::map<std::string, const char*> TEXT = {{"Rx1", "RX 1"}, {"Rx2", "RX 2"}, {"Elec", "ELEC"}, {"Hyd", "HYD"}, {"Cabin", "CABIN"}, {"Doors", "DOORS"}, {"Ice", "ICE"}, {"Prop", "PROP"}};
	if (level) d.Box (0, 0, d.W, d.H, level == 2 ? D::RED : D::AMBER);
	d.Text (d.W / 2, d.H / 2 + 4.8, hull ? "HULL" : TEXT.at (what), 13, level == 2 ? D::WHITE : level ? D::BLACK : DIM);
}

// ==============================================================
// Docking and bay

void DgvCockpit::DrawDocking (const std::string &name, DgvDraw &d)
{
	auto door = [&](int k) { const DgvDoor &q = ship.door[k]; Window (d, q.pos >= 1 ? "OPEN" : q.pos <= 0 ? "CLOSED" : "MOVING", true, q.pos >= 1 ? D::GREEN : q.pos <= 0 ? D::WHITE : D::AMBER); };
	if (name == "WinNosecone") door (DeltaGliderV::NOSE);
	else if (name == "WinHatch") door (DeltaGliderV::HATCH);
	else if (name == "WinBay") door (DeltaGliderV::BAY);
	else if (name == "WinNoseInner" || name == "WinNoseOuter") {
		const double p = ship.NoseHatch (name == "WinNoseInner" ? osys::Airlock::INNER : osys::Airlock::OUTER);
		const bool wait = p <= 0 && Sw (name == "WinNoseInner" ? "nose_in" : "nose_out") != 0;      // (its valve evening out the pressure)
		Window (d, p >= 1 ? "OPEN" : wait ? "EQUALISE" : p <= 0 ? "CLOSED" : "MOVING", true, p >= 1 ? D::GREEN : p <= 0 && !wait ? D::WHITE : D::AMBER);
	}
	else if (name == "ReadNose") { const double p = ship.Host ().Active () ? ship.Host ().Sys ().Air ().Pressure ("nose") / 1e3 : 0; d.Text (d.W - 8, d.H / 2 + 6, Fmt (p < 9.95 ? "%.1f" : "%.0f", p), 16, p > 70 ? D::GREEN : D::AMBER, 1); }
	else if (name == "WinSeal") { const bool s = ship.DockCount () && ship.DockingStatus (0); Window (d, s ? "SEALED" : "NO SEAL", true, s ? D::GREEN : D::WHITE); }
	else if (name == "WinBayPower") { const bool on = Power ("bay_power"); Window (d, on ? "1.5 kW" : "OFF", true, on ? D::GREEN : D::WHITE); }
	else if (name == "ReadInterlock") { const double q = ship.GetDynPressure () / 1e3; d.Text (d.W - 8, d.H / 2 + 6, Fmt (q < 99.95 ? "%.1f" : "%.0f", q), 16, q > 5 ? D::AMBER : D::GREEN, 1); }
	else if (name == "WinLatch") {                          // how the chosen slot holds its payload
		const int key = ship.CargoSlot ();
		const osys::PayloadType *t = ship.CargoType (key);
		const bool armed = t && ship.CargoArmed (key), open = ship.door[DeltaGliderV::BAY].pos >= 1;
		Window (d, !t ? "EMPTY" : !t->releasable ? "FIXED" : !armed ? "LATCHED" : open ? "ARMED" : "DOORS SHUT", true, !t ? DIM : armed ? open ? D::GREEN : D::AMBER : D::WHITE);
	}
	else if (name == "WinPayload") DrawPayload (d);
}

// the payload section's display: the slots beside their keys, the chosen payload's values, its keys' legends beside them
void DgvCockpit::DrawPayload (DgvDraw &d)
{
	const int key = ship.CargoSlot ();
	const double A = 192, B = d.W - 168;
	const DWORD off = D::RGB_ (112, 118, 124);            // empty, or not now: still to be read
	auto upper = [](std::string s) { for (char &c : s) c = (char)std::toupper ((unsigned char)c); return s; };
	auto shown = [&](const std::string &s) { return s.find_first_of ("0123456789") == std::string::npos ? upper (s) : s; };   // (a figure's unit stays as it is)
	for (int k = 1; k <= 4; k++) {
		const osys::PayloadType *t = ship.CargoType (k);
		const double y = d.H * (k - 0.5) / 4;
		if (k == key) d.Box (6, y - 24, A - 18, 48, D::RGB_ (14, 70, 32));
		const bool armed = t && ship.CargoArmed (k);
		d.Text (14, y + (armed ? 0 : 7), t ? upper (t->name) : "EMPTY", 19, !t ? off : k == key ? D::WHITE : D::GREEN, -1);
		if (armed) d.Text (14, y + 18, "ARMED", 14, D::AMBER, -1);
	}
	d.Line (A, 8, A, d.H - 8, DIM), d.Line (B, 8, B, d.H - 8, DIM);
	const osys::PayloadType *t = ship.CargoType (key);
	if (!t) { d.Text ((A + B) / 2, d.H / 2 + 7, "EMPTY", 20, off); return; }
	const osys::BayItem &item = ship.Bay ().Items ()[ship.Bay ().ByKey (key)];
	double y = 38;
	auto row = [&](const std::string &label, const std::string &value, double part, DWORD ink = D::GREEN) {   // part: of its bar, under 0: none
		d.Text (A + 14, y, label, 17, D::WHITE, -1);
		d.Text (B - 14, y, value, 19, ink, 1);
		if (part >= 0) { d.Frame (A + 122, y - 13, 112, 13, DIM); d.Box (A + 124, y - 11, 108 * std::clamp (part, 0.0, 1.0), 9, D::GREEN); }
		y += 46;
	};
	for (const osys::PayloadLine &l : t->lines) {
		double v = 0;
		if (y > 38 + 46 * (osys::PayloadType::ROWS - 1)) break;
		if (!l.when.empty () && !(ship.CargoValue (key, l.when, v) && v > 0)) continue;
		if (!l.text.empty ()) { const bool amber = ship.CargoValue (key, l.caution, v) && v > 0; row (l.label, shown (ship.CargoText (l.text)), -1, amber ? D::AMBER : D::GREEN); continue; }
		if (!ship.CargoValue (key, l.channel, v)) { row (l.label, "- - -", -1); continue; }
		if (!l.names.empty ()) { row (l.label, l.names[(size_t)std::clamp (v, 0.0, (double)l.names.size () - 1)], -1); continue; }
		v = v * l.scale + l.offset;
		char s[48];
		std::snprintf (s, sizeof s, "%.*f %s", l.digits, v, l.unit.c_str ());
		row (l.label, s, l.full > 0 ? v / l.full : -1);
	}
	if (t->hydrogen > 0) row ("HYDROGEN", Fmt ("%.0f kg", item.hydrogen), item.hydrogen / t->hydrogen);
	if (t->o2 > 0) row ("OXYGEN", Fmt ("%.1f kg", item.o2), item.o2 / t->o2);
	if (t->food > 0) row ("FOOD", Fmt ("%.0f %%", 100 * item.food / t->food), item.food / t->food);
	if (y < d.H) row ("MASS", Fmt ("%.0f kg", ship.Bay ().ItemMass (item)), -1);
	for (int k = 0; k < (int)t->keys.size (); k++) {
		double v = 1;
		const bool ready = t->keys[k].ready.empty () || (ship.CargoValue (key, t->keys[k].ready, v) && v > 0);
		d.Text (d.W - 12, d.H * (k + 0.5) / osys::PayloadType::KEYS + 7, ship.CargoLegend (key, t->keys[k]), 19, ready ? D::GREEN : off, 1);
	}
}

// the nearest free docking port within 10 km, as seen from the ship's own (in the compass's window while the HUD is on DOCK)
void DgvCockpit::DrawProximity (DgvDraw &d)
{
	const double cx = d.W / 2, cy = d.H / 2, R = 38;
	const DWORD dark = D::RGB_ (16, 110, 44);
	d.Arc (cx, cy, R, 0, PI2, dark, 1.6); d.Arc (cx, cy, R / 2, 0, PI2, dark, 1.6);
	d.Line (cx - R, cy, cx + R, cy, dark, 1.6); d.Line (cx, cy - R, cx, cy + R, dark, 1.6);
	std::string val[4] = {"- - -", "- - -", "- - -", "- - -"};
	DWORD col = D::GREEN;
	if (ship.DockCount () && ship.DockingStatus (0)) { val[0] = "DOCKED"; val[1] = val[2] = val[3] = ""; }
	else if (ship.DockCount ()) {
		VECTOR3 p0, dir, rot, best = {0, 0, 0}, bdir = {0, 0, 1}, bvel = {0, 0, 0};
		ship.GetDockParams (ship.GetDockHandle (0), p0, dir, rot);
		double range = 1e4;
		MATRIX3 R0;
		ship.GetRotationMatrix (R0);
		for (DWORD i = 0; i < oapiGetVesselCount (); i++) {
			const OBJHANDLE h = oapiGetVesselByIndex (i);
			if (h == ship.GetHandle ()) continue;
			VECTOR3 pos;
			ship.GetRelativePos (h, pos);
			if (length (pos) > 1.2e4) continue;
			VESSEL *v = oapiGetVesselInterface (h);
			for (UINT k = 0; k < v->DockCount (); k++) {
				if (v->DockingStatus (k)) continue;
				VECTOR3 q, qd, qr, g, l, gd;
				v->GetDockParams (v->GetDockHandle (k), q, qd, qr);
				v->Local2Global (q, g);
				ship.Global2Local (g, l);
				if (length (l - p0) >= range) continue;
				range = length (l - p0);
				best = l - p0;
				v->GlobalRot (qd, gd);
				bdir = tmul (R0, gd);
				VECTOR3 vel;
				v->GetRelativeVel (ship.GetHandle (), vel);
				bvel = tmul (R0, vel);
			}
		}
		if (range < 1e4) {
			const VECTOR3 right = crossp (rot, dir);
			const double along = dotp (best, dir), x = dotp (best, right), y = dotp (best, rot), off = std::hypot (x, y);
			const double closure = range > 0.01 ? -dotp (bvel, best) / range : 0, angle = std::acos (std::clamp (-dotp (bdir, dir), -1.0, 1.0)) * DEG;
			val[0] = range < 1000 ? Fmt ("%.1f m", range) : Fmt ("%.2f km", range / 1e3);
			val[1] = Fmt ("%.2f m/s", closure);
			val[2] = off < 1000 ? Fmt ("%.1f m", off) : Fmt ("%.2f km", off / 1e3);
			val[3] = Fmt ("%.1f°", angle);
			if (along < 0) col = D::AMBER;               // (behind the port)
			// the port on the cross: the outer ring 4 m off, at its rim when farther
			const double k = off > 4 ? R / off : R / 4, px = cx + x * k, py = cy - y * k;
			d.Line (px - 7, py, px + 7, py, col, 2.2); d.Line (px, py - 7, px, py + 7, col, 2.2);
		}
	}
	const char *n[4] = {"RANGE", "CLOSURE", "OFFSET", "ALIGN"};
	for (int i = 0; i < 4; i++) {                          // a number in each corner
		const double x = i & 1 ? d.W - 3 : 3, y = i & 2 ? d.H - 17 : 11;
		d.Text (x, y, n[i], 9.5, D::WHITE, i & 1 ? 1 : -1), d.Text (x, y + 13, val[i], 12, col, i & 1 ? 1 : -1);
	}
}
