// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flights] Creator mode: the Flights workbench (design 5, 5.3 to 5.6;
// milestone M8; FlightsModel.h is its model). Coming back from a hangar
// flight opens it with that flight shown.
// - Left: the flights, newest first: outcome, duration, goals met, the stage
//   bars, a star (starred flights are never dropped). A click shows one,
//   "Compare" picks the one it is compared with.
// - Middle: the summary row (with the differences), the plots stacked on
//   one axis (event to event, over altitude, over time, downrange, speed),
//   the compared flight dashed, events as lines, goals as dashed levels,
//   the hover reading both flights; the controls strip under them (the
//   pitch command and throttle flown, a tick for every key).
// - Right: goals (5.4: add, change, remove; flights/goals.json), changed on
//   the ship, flown differently and its verdict, the ship as flown and the
//   flying, findings, and the actions: Fly again (Ctrl+F anywhere in the
//   hangar), Fly on from an event (restart points: decision 10), Put the
//   ship back as in that flight.
// =======================================================================

#include "FlightsUI.h"
#include "FlightsModel.h"
#include "FlightGoals.h"
#include "FlightLog.h"
#include "Hangar.h"
#include "Stages.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace creator {
namespace flightsui {

namespace fs = std::filesystem;
using flights::Flight;
using json = flights::json;

namespace {
	struct State {
		std::string dir;                 // the flights folder read
		std::vector<flights::Row> rows;
		int shown = 0, compared = 0;     // flight numbers (0: none)
		Flight a, b;                     // loaded (with data)
		int axis = flights::EVENTS;
		std::vector<std::string> chans = { "alt", "airspeed", "load", "dynp" };
		std::vector<goals::Goal> goals;
		bool goalsRead = false;
		double reread = 0;
		bool selectNewest = false;
	};
	State &S () { static State s; return s; }
	double lastWhere = -1, lastFuel = 1;  // the last Fly's choices (Fly again)
	bool returning = false;               // a flight from the hangar: show it when it is back

	std::string Dir () { return flightlog::FlightsDir (H().doc.Dir ()); }
	std::string Fmt (const char *f, double x) { char b[64]; snprintf (b, sizeof (b), f, x); return b; }
	std::string Read (const fs::path &p) { std::ifstream f (p, std::ios::binary); std::stringstream s; s << f.rdbuf (); return s.str (); }

	bool BeginArea (const char *id, ImVec2 pos, ImVec2 size)
	{
		ImGui::SetNextWindowPos (pos);
		ImGui::SetNextWindowSize (size);
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor (2);
		return r;
	}
	void Header (const char *icon, const char *t)
	{
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", icon, t);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	void Note (const std::string &t) { ImGui::PushTextWrapPos (0); ui::TextDim ("%s", t.c_str ()); ImGui::PopTextWrapPos (); }

	void LoadIfChanged ()
	{
		State &s = S();
		std::string dir = Dir ();
		double now = ImGui::GetTime ();
		if (dir != s.dir || now - s.reread > 2.0 || now < s.reread) { // (a new session's clock starts again)
			bool fresh = dir != s.dir;
			s.dir = dir, s.reread = now;
			s.rows = flights::List (dir);
			if (fresh) s.goalsRead = false, s.shown = s.compared = 0, s.a = Flight (), s.b = Flight ();
		}
		if (!s.goalsRead) {
			s.goalsRead = true;
			std::string err;
			s.goals.clear ();
			goals::Read (Read (fs::path (dir) / "goals.json"), s.goals, err);
		}
		if (s.selectNewest && !s.rows.empty ()) { s.shown = s.rows.front ().n; s.compared = s.rows.size () > 1 ? s.rows[1].n : 0; s.selectNewest = false; }
		if (!s.shown && !s.rows.empty ()) s.shown = s.rows.front ().n;
		if (s.shown && s.a.n != s.shown) flights::Load (dir, s.shown, s.a, true);
		if (s.compared && s.b.n != s.compared) flights::Load (dir, s.compared, s.b, true);
		if (!s.compared) s.b = Flight ();
	}
	void SaveGoals ()
	{
		State &s = S();
		fs::create_directories (s.dir);
		std::ofstream o (fs::path (s.dir) / "goals.json", std::ios::binary | std::ios::trunc);
		o << goals::Write (s.goals);
	}

	// ---- the list -----------------------------------------------------------------------

	void DrawList (const stages::Layout &l)
	{
		State &s = S();
		float x = l.m + stages::RailWidth (), y = l.top + l.m, w = l.lw - stages::RailWidth ();
		if (!BeginArea ("##flist", ImVec2(x, y), ImVec2(w, l.ds.y - y - l.m))) { ImGui::End (); return; }
		Header (ICON_LC_CHART_LINE, "FLIGHTS");
		if (s.rows.empty ()) Note ("No flights yet. Fly the ship from the hangar (Fly, or Ctrl+F): every flight is recorded here with its plots, goals and restart points.");
		int k = 0;
		for (const flights::Row &r : s.rows) {
			ImGui::PushID (r.n);
			bool shown = r.n == s.shown, comp = r.n == s.compared;
			ImVec2 p0 = ImGui::GetCursorScreenPos ();
			float rw = ImGui::GetContentRegionAvail ().x, rh = ui::Px (64);
			ImGui::InvisibleButton ("##row", ImVec2(rw, rh));
			if (ImGui::IsItemClicked ()) { s.shown = r.n; if (s.compared == r.n) s.compared = 0; }
			uianchor::SetItem (("flights.row." + std::to_string (r.n)).c_str ());
			ImDrawList *dl = ImGui::GetWindowDrawList ();
			ImVec2 p1 (p0.x + rw, p0.y + rh);
			dl->AddRectFilled (p0, p1, ui::Col32 (shown ? ui::RAISED_HOVER : ui::RAISED, shown ? 1.0f : 0.6f), ui::Px (8));
			if (shown) dl->AddRect (p0, p1, ui::Col32 (ui::ACCENT), ui::Px (8), 0, 1.5f);
			if (comp) dl->AddRect (p0, p1, ui::Col32 (ui::TEXT_DIM), ui::Px (8), 0, 1.0f);
			char t[160];
			snprintf (t, sizeof (t), "%s%s  %s%s", r.starred ? ICON_LC_STAR " " : "", r.title.c_str (), r.outcome.c_str (), r.fromRestart ? " (from a restart point)" : "");
			dl->AddText (ImVec2(p0.x + ui::Px (10), p0.y + ui::Px (6)), ui::Col32 (ui::TEXT), t);
			snprintf (t, sizeof (t), "%.0f s, goals %d of %d%s", r.duration, r.goalsMet, r.goals, comp ? "   (compared)" : "");
			dl->AddText (ImVec2(p0.x + ui::Px (10), p0.y + ui::Px (26)), ui::Col32 (ui::TEXT_DIM), t);
			// the stage bars
			float bx = p0.x + ui::Px (10), bw = (rw - ui::Px (20)) / std::max<size_t> (1, r.bars.size ());
			int bi = 0;
			for (const json &bar : r.bars) {
				ImU32 c = ui::Col32 (ui::ACCENT, 0.8f);
				if (bar.contains ("colour") && bar["colour"].is_array () && bar["colour"].size () >= 3)
					c = IM_COL32 ((int)(255 * bar["colour"][0].get<double> ()), (int)(255 * bar["colour"][1].get<double> ()), (int)(255 * bar["colour"][2].get<double> ()), 220);
				dl->AddRectFilled (ImVec2(bx + bi * bw, p0.y + ui::Px (48)), ImVec2(bx + (bi + 1) * bw - ui::Px (3), p0.y + ui::Px (54)), c, ui::Px (2));
				bi++;
			}
			// star and compare
			ImGui::SetCursorScreenPos (ImVec2(p1.x - ui::Px (64), p0.y + ui::Px (4)));
			if (ui::IconButton (r.starred ? ICON_LC_STAR : ICON_LC_STAR_OFF, r.starred ? "Starred: never dropped (click: unstar)" : "Star it: never dropped")) {
				flights::SetStarred (s.dir, r.n, !r.starred);
				s.reread = 0;
			}
			uianchor::SetItem (("flights.star." + std::to_string (r.n)).c_str ());
			ImGui::SameLine ();
			if (!shown && ui::IconButton (ICON_LC_GIT_COMPARE, comp ? "Compared: click to stop comparing" : "Compare with the flight shown")) s.compared = comp ? 0 : r.n;
			uianchor::SetItem (("flights.compare." + std::to_string (r.n)).c_str ());
			ImGui::SetCursorScreenPos (ImVec2(p0.x, p1.y + ui::Px (6)));
			ImGui::Dummy (ImVec2(0, 0));
			ImGui::PopID ();
			if (++k >= flightfolder::KEEP + 10) break;
		}
		ui::ScrollFade ();
		ImGui::End ();
	}

	// ---- the plots ------------------------------------------------------------------------

	struct Chan { const char *id, *label; double scale; const char *unit; };
	const Chan CHANS[] = { { "alt", "Altitude", 1e-3, "km" }, { "airspeed", "Speed", 1, "m/s" }, { "load", "Load", 1, "g" }, { "dynp", "Air pressure", 1e-3, "kPa" },
		{ "pitch", "Pitch", 1, "deg" }, { "in_main", "Throttle", 100, "%" }, { "mass", "Mass", 1e-3, "t" }, { "thrust", "Thrust", 1e-3, "kN" },
		{ "aoa", "Angle of attack", 1, "deg" }, { "vspeed", "Vertical speed", 1, "m/s" }, { "skintemp", "Skin", 1, "K" }, { "fuel", "Fuel (tanks' sum)", 1, "kg" } };
	const Chan *ChanOf (const std::string &id) { for (const Chan &c : CHANS) if (id == c.id) return &c; return nullptr; }
	// the goals drawn as levels on a channel
	double GoalLevel (const goals::Goal &g, const std::string &ch)
	{
		if (g.kind == "maxLoad" && ch == "load") return g.value;
		if (g.kind == "maxQ" && ch == "dynp") return g.value;
		if (g.kind == "highest" && ch == "alt") return g.value;
		if (g.kind == "maxTemp" && ch == "skintemp") return g.value;
		return NAN;
	}

	void Polyline (ImDrawList *dl, const std::vector<ImVec2> &pts, ImU32 c, float th, bool dashed)
	{
		for (size_t i = 1; i < pts.size (); i++) {
			if (dashed && (i / 3) % 2) continue;
			dl->AddLine (pts[i - 1], pts[i], c, th);
		}
	}

	void DrawPlots (ImVec2 p0, ImVec2 size)
	{
		State &s = S();
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		bool cmp = s.b.n != 0;
		flights::Align al = flights::Shared (s.a, cmp ? &s.b : nullptr);
		flights::Axis ax = (flights::Axis)s.axis;
		std::vector<double> xa = flights::Across (s.a, 0, al, ax), xb = cmp ? flights::Across (s.b, 1, al, ax) : std::vector<double> ();
		double x0 = 1e30, x1 = -1e30;
		for (double x : xa) x0 = std::min (x0, x), x1 = std::max (x1, x);
		for (double x : xb) x0 = std::min (x0, x), x1 = std::max (x1, x);
		if (!(x1 > x0)) { x0 = 0, x1 = 1; }
		int n = (int)s.chans.size ();
		float strip = ui::Px (70), gap = ui::Px (8);
		float ph = (size.y - strip - gap * n) / std::max (1, n);
		auto X = [&](double x) { return p0.x + ui::Px (54) + (float)((x - x0) / (x1 - x0)) * (size.x - ui::Px (64)); };
		ImVec2 mp = ImGui::GetIO ().MousePos;
		bool hover = mp.x > X (x0) && mp.x < X (x1) && mp.y > p0.y && mp.y < p0.y + size.y && ImGui::IsWindowHovered ();
		double hx = x0 + (mp.x - X (x0)) / std::max (1.0f, X (x1) - X (x0)) * (x1 - x0);
		auto rowAt = [&](const std::vector<double> &xs) { size_t best = 0; double bd = 1e30; for (size_t i = 0; i < xs.size (); i++) if (std::fabs (xs[i] - hx) < bd) bd = std::fabs (xs[i] - hx), best = i; return best; };
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL - 2);
		for (int k = 0; k < n; k++) {
			const Chan *c = ChanOf (s.chans[k]);
			if (!c) continue;
			float y0 = p0.y + k * (ph + gap), y1 = y0 + ph;
			dl->AddRectFilled (ImVec2(p0.x, y0), ImVec2(p0.x + size.x, y1), ui::Col32 (ui::RAISED, 0.5f), ui::Px (6));
			std::vector<double> va = flights::Channel (s.a, c->id), vb = cmp ? flights::Channel (s.b, c->id) : std::vector<double> ();
			double lo = 1e30, hi = -1e30;
			for (double v : va) lo = std::min (lo, v * c->scale), hi = std::max (hi, v * c->scale);
			for (double v : vb) lo = std::min (lo, v * c->scale), hi = std::max (hi, v * c->scale);
			for (const goals::Goal &g : s.goals) { double gl = GoalLevel (g, c->id); if (!std::isnan (gl)) lo = std::min (lo, gl * c->scale), hi = std::max (hi, gl * c->scale * 1.05); }
			if (!(hi > lo)) { lo -= 1, hi += 1; }
			auto Y = [&](double v) { return y1 - ui::Px (6) - (float)((v * c->scale - lo) / (hi - lo)) * (ph - ui::Px (12)); };
			auto pts = [&](const std::vector<double> &xs, const std::vector<double> &vs) {
				std::vector<ImVec2> p;
				for (size_t i = 0; i < xs.size () && i < vs.size (); i++) p.push_back (ImVec2(X (xs[i]), Y (vs[i])));
				return p;
			};
			if (cmp) Polyline (dl, pts (xb, vb), ui::Col32 (ui::TEXT_DIM), 1.5f, true);
			Polyline (dl, pts (xa, va), ui::Col32 (ui::ACCENT), 2.0f, false);
			for (const goals::Goal &g : s.goals) {
				double gl = GoalLevel (g, c->id);
				if (std::isnan (gl)) continue;
				float gy = Y (gl);
				for (float gx = X (x0); gx < X (x1); gx += ui::Px (12)) dl->AddLine (ImVec2(gx, gy), ImVec2(gx + ui::Px (6), gy), ui::Col32 (ui::CAUTION, 0.9f), 1.2f);
			}
			char lab[64];
			snprintf (lab, sizeof (lab), "%s [%s]", c->label, c->unit);
			dl->AddText (ImVec2(p0.x + ui::Px (6), y0 + ui::Px (4)), ui::Col32 (ui::TEXT_DIM), lab);
			dl->AddText (ImVec2(p0.x + ui::Px (6), y0 + ui::Px (18)), ui::Col32 (ui::TEXT_FAINT), Fmt ("%.4g", hi).c_str ());
			dl->AddText (ImVec2(p0.x + ui::Px (6), y1 - ui::Px (16)), ui::Col32 (ui::TEXT_FAINT), Fmt ("%.4g", lo).c_str ());
			uianchor::Set ((std::string ("flights.plot.") + c->id).c_str (), p0.x + size.x * 0.5f, (y0 + y1) * 0.5f);
			if (hover && !xa.empty ()) {
				size_t ra = rowAt (xa);
				std::string r = Fmt ("%.4g", va.empty () ? NAN : va[ra] * c->scale);
				if (cmp && !xb.empty () && !vb.empty ()) r += " / " + Fmt ("%.4g", vb[rowAt (xb)] * c->scale);
				dl->AddText (ImVec2(mp.x + ui::Px (8), y0 + ui::Px (4)), ui::Col32 (ui::TEXT), r.c_str ());
			}
		}
		// events: lines with labels (shared ones in both; one flight's alone named)
		float yb = p0.y + size.y - strip;
		auto evline = [&](double x, const std::string &label, ImU32 col, int row) {
			float sx = X (x);
			dl->AddLine (ImVec2(sx, p0.y), ImVec2(sx, yb), col, 1.0f);
			dl->AddText (ImVec2(sx + ui::Px (3), p0.y + ui::Px (2) + row * ui::Px (12)), col, label.c_str ());
		};
		if (ax == flights::EVENTS || ax == flights::TIME) {
			for (size_t k = 0; k < al.keys.size (); k++) evline (flights::AcrossT (s.a, 0, al, ax, al.ta[k]), al.labels[k], ui::Col32 (ui::TEXT_DIM, 0.8f), (int)(k % 3));
			if (cmp)
				for (const flights::Ev &e : s.b.events)
					if (std::find_if (s.a.events.begin (), s.a.events.end (), [&](const flights::Ev &x) { return x.key == e.key; }) == s.a.events.end ()) evline (flights::AcrossT (s.b, 1, al, ax, e.t), s.b.Title () + " only: " + e.label, ui::Col32 (ui::CAUTION, 0.7f), 3);
			for (const flights::Ev &e : s.a.events)
				if (cmp && std::find_if (s.b.events.begin (), s.b.events.end (), [&](const flights::Ev &x) { return x.key == e.key; }) == s.b.events.end ()) evline (flights::AcrossT (s.a, 0, al, ax, e.t), s.a.Title () + " only: " + e.label, ui::Col32 (ui::CAUTION, 0.7f), 4);
			// (each stretch's own durations)
			for (size_t k = 0; k + 1 < al.keys.size () && ax == flights::EVENTS; k++) {
				std::string d = Fmt ("%.0f s", al.ta[k + 1] - al.ta[k]);
				if (cmp && al.tb.size () == al.ta.size ()) d += " / " + Fmt ("%.0f s", al.tb[k + 1] - al.tb[k]);
				dl->AddText (ImVec2((X (k) + X (k + 1)) * 0.5f - ui::Px (20), yb - ui::Px (14)), ui::Col32 (ui::TEXT_FAINT), d.c_str ());
			}
		}
		// the controls strip: the pitch command and the throttle flown, a tick for each key
		dl->AddRectFilled (ImVec2(p0.x, yb + ui::Px (4)), ImVec2(p0.x + size.x, p0.y + size.y), ui::Col32 (ui::RAISED, 0.35f), ui::Px (6));
		dl->AddText (ImVec2(p0.x + ui::Px (6), yb + ui::Px (6)), ui::Col32 (ui::TEXT_DIM), "Controls: pitch, throttle, keys");
		uianchor::Set ("flights.controls", p0.x + size.x * 0.5f, yb + strip * 0.5f);
		auto strip1 = [&](const Flight &f, const std::vector<double> &xs, bool dashed, ImU32 c) {
			std::vector<double> th = flights::Channel (f, "in_main"), pi = flights::Channel (f, "in_pitch");
			std::vector<ImVec2> a, b;
			float sy0 = yb + ui::Px (20), sy1 = p0.y + size.y - ui::Px (6);
			for (size_t i = 0; i < xs.size (); i++) {
				if (i < th.size ()) a.push_back (ImVec2(X (xs[i]), sy1 - (float)std::clamp (th[i], 0.0, 1.0) * (sy1 - sy0)));
				if (i < pi.size ()) b.push_back (ImVec2(X (xs[i]), (sy0 + sy1) * 0.5f - (float)std::clamp (pi[i], -1.0, 1.0) * (sy1 - sy0) * 0.45f));
			}
			Polyline (dl, a, c, 1.5f, dashed);
			Polyline (dl, b, ui::Col32 (ui::CAUTION, dashed ? 0.5f : 0.9f), 1.0f, dashed);
			for (const json &e : f.head.value ("events", json::array ())) {
				std::string type = e.value ("type", std::string ());
				if (type != "input" && type != "action" && type != "step") continue;
				float tx = (ax == flights::EVENTS || ax == flights::TIME) ? X (flights::AcrossT (f, &f == &s.b, al, ax, e.value ("t", 0.0))) : -1;
				if (tx >= X (x0)) dl->AddLine (ImVec2(tx, dashed ? sy1 - ui::Px (6) : sy0), ImVec2(tx, dashed ? sy1 : sy0 + ui::Px (6)), c, 1.5f);
			}
		};
		if (cmp) strip1 (s.b, xb, true, ui::Col32 (ui::TEXT_DIM));
		strip1 (s.a, xa, false, ui::Col32 (ui::ACCENT));
		if (hover) dl->AddLine (ImVec2(mp.x, p0.y), ImVec2(mp.x, p0.y + size.y), ui::Col32 (ui::TEXT, 0.4f), 1.0f);
		ui::PopFont ();
	}

	void DrawMiddle (const stages::Layout &l)
	{
		State &s = S();
		float x = l.lw + l.m * 2, y = l.top + l.m, w = l.ds.x - l.rw - l.lw - l.m * 4;
		if (!BeginArea ("##fmid", ImVec2(x, y), ImVec2(w, l.ds.y - y - l.m))) { ImGui::End (); return; }
		if (!s.a.n) { Note ("Pick a flight on the left."); ImGui::End (); return; }
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::Text ("%s: %s", s.a.Title ().c_str (), s.a.head.value ("outcome", std::string ()).c_str ());
		ui::PopFont ();
		if (s.b.n) { ImGui::SameLine (); ui::TextDim ("   compared with %s (dashed)", s.b.Title ().c_str ()); }
		// the summary row
		for (const flights::Figure &f : flights::Summary (s.a, s.b.n ? &s.b : nullptr)) {
			double k = f.unit == "m" ? 1e-3 : f.unit == "Pa" ? 1e-3 : 1;
			std::string unit = f.unit == "m" ? "km" : f.unit == "Pa" ? "kPa" : f.unit;
			const char *fm = f.unit == "g" ? "%.2f" : "%.1f";
			std::string v = std::isnan (f.a) ? "-" : Fmt (fm, f.a * k) + " " + unit;
			if (!std::isnan (f.b) && !std::isnan (f.a)) v += " (" + Fmt (f.unit == "g" ? "%+.2f" : "%+.1f", (f.a - f.b) * k) + ")";
			ImGui::BeginGroup ();
			ui::TextDim ("%s", f.label.c_str ());
			ImGui::TextUnformatted (v.c_str ());
			ImGui::EndGroup ();
			ImGui::SameLine (0, ui::Px (18));
		}
		ImGui::NewLine ();
		if (s.b.n) {
			flights::Align al = flights::Shared (s.a, &s.b);
			std::string at;
			for (size_t k = 0; k < al.keys.size () && k < 3; k++) at += (at.empty () ? "" : ";  ") + flights::AtShared (s.a, s.b, al, al.keys.size () > 3 ? al.keys.size () - 3 + k : k);
			if (!at.empty ()) ui::TextDim ("%s", at.c_str ());
		}
		// the axis and the channels
		ImGui::SetNextItemWidth (ui::Px (180));
		ui::Segmented ("##fax", flights::AXIS_NAMES, 5, &s.axis);
		{
			ImVec2 a = ImGui::GetItemRectMin (), b = ImGui::GetItemRectMax ();
			for (int i = 0; i < 5; i++) uianchor::Set ((std::string ("flights.axis.") + std::to_string (i)).c_str (), a.x + (b.x - a.x) * (i + 0.5f) / 5, (a.y + b.y) * 0.5f);
		}
		for (const Chan &c : CHANS) {
			bool on = std::find (s.chans.begin (), s.chans.end (), c.id) != s.chans.end ();
			if (ImGui::Checkbox (c.label, &on)) {
				if (on && s.chans.size () < 6) s.chans.push_back (c.id);
				else if (!on && s.chans.size () > 1) s.chans.erase (std::find (s.chans.begin (), s.chans.end (), c.id));
			}
			uianchor::SetItem ((std::string ("flights.chan.") + c.id).c_str ());
			ImGui::SameLine ();
			if (ImGui::GetCursorPosX () > ImGui::GetContentRegionMax ().x - ui::Px (140)) ImGui::NewLine ();
		}
		ImGui::NewLine ();
		ImVec2 p0 = ImGui::GetCursorScreenPos ();
		ImVec2 sz (ImGui::GetContentRegionAvail ().x, ImGui::GetContentRegionAvail ().y - ui::Px (4));
		DrawPlots (p0, sz);
		ImGui::End ();
	}

	// ---- the right side: goals, the report, the actions -----------------------------------

	void DrawGoals ()
	{
		State &s = S();
		Header (ICON_LC_FLAG, "GOALS");
		int gone = -1;
		std::map<std::string, std::string> status;
		if (s.a.n) for (const json &g : s.a.head.value ("goals", json::array ())) status[g.value ("goal", std::string ())] = g.value ("status", std::string ());
		for (size_t i = 0; i < s.goals.size (); i++) {
			goals::Goal &g = s.goals[i];
			ImGui::PushID ((int)i);
			std::string d = goals::Describe (g), st = status.count (d) ? status[d] : std::string ("not flown");
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (st == "met" || st == "holding" ? ui::ACCENT : st == "failed" ? ui::WARNING : ui::TEXT_DIM));
			ImGui::Text ("%s  %s", st == "met" || st == "holding" ? ICON_LC_CIRCLE_CHECK : st == "failed" ? ICON_LC_CIRCLE_X : ICON_LC_CIRCLE, d.c_str ());
			ImGui::PopStyleColor ();
			// [impl18] in the player's units (150 km, 10 %, 4.0 g), never "1.5e+05" or "0.1" beside "10 %"
			goals::Unit u = goals::UnitOf (g);
			double v = g.value * u.scale, lo = 0.0;
			ImGui::SetNextItemWidth (ImGui::GetContentRegionAvail ().x - ui::Px (36));
			if (ImGui::DragScalar ("##gv", ImGuiDataType_Double, &v, (float)u.step, &lo, nullptr, u.format)) g.value = std::max (0.0, v) / u.scale;
			if (ImGui::IsItemDeactivatedAfterEdit ()) SaveGoals ();
			uianchor::SetItem (("flights.goal." + std::to_string (i)).c_str ());
			ImGui::SameLine ();
			if (ui::IconButton (ICON_LC_TRASH_2, "Remove the goal")) gone = (int)i;
			ImGui::PopID ();
		}
		if (gone >= 0) { s.goals.erase (s.goals.begin () + gone); SaveGoals (); }
		static const char *kinds[][2] = { { "orbit", "Reach orbit" }, { "highest", "Highest point at least" }, { "land", "Land near a place" }, { "maxLoad", "Load never above" },
			{ "maxQ", "Air pressure never above" }, { "maxTemp", "Skin never hotter than" }, { "stageLeft", "Fuel left in the ship (of the launch fuel)" }, { "stageLast", "Fuel left in the last stage" },
			{ "attached", "A part still attached" }, { "duration", "No longer than" } };
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::BeginCombo ("##addgoal", ICON_LC_PLUS "  Add a goal")) {
			for (auto &k : kinds)
				if (ui::ComboItem (k[1], false)) {
					goals::Goal g;
					g.kind = k[0];
					bool last = g.kind == "stageLast"; // [impl18] (a stageLeft goal on what is still attached)
					if (last) g.kind = "stageLeft";
					g.value = std::string (k[0]) == "orbit" ? 150000 : std::string (k[0]) == "highest" ? 100000 : std::string (k[0]) == "maxLoad" ? 4 : std::string (k[0]) == "maxQ" ? 35000
						: std::string (k[0]) == "maxTemp" ? 1500 : std::string (k[0]) == "duration" ? 600 : std::string (k[0]) == "land" ? 1000 : 0.1;
					if (g.kind == "land") g.speed = 10, g.lat = s.a.head.value ("start", json::object ()).value ("lat", 0.0), g.lng = s.a.head.value ("start", json::object ()).value ("lng", 0.0);
					if (g.kind == "stageLeft") g.stage = last ? "last" : "ship", g.fuel = true, g.at = "end";
					if (g.kind == "attached" && !H().doc.def.parts.empty ()) g.part = H().doc.def.parts.back ().id;
					s.goals.push_back (g);
					SaveGoals ();
				}
			ImGui::EndCombo ();
		}
		uianchor::SetItem ("flights.goal.add");
		Note ("A goal is a number you chose; it is checked live on the test-flight card and in every flight's report.");
	}

	void DrawReport ()
	{
		State &s = S();
		if (!s.a.n) return;
		bool cmp = s.b.n != 0;
		flights::Flown fl;
		if (cmp) {
			Header (ICON_LC_GIT_COMPARE, ("CHANGED ON THE SHIP SINCE " + s.b.Title ()).c_str ());
			std::vector<std::string> d = flights::DefDiff (s.b.def, s.a.def);
			if (d.empty ()) Note ("Nothing: the same version of the ship.");
			for (size_t i = 0; i < d.size () && i < 12; i++) { ImGui::Bullet (); ImGui::SameLine (); Note (d[i]); }
			if (d.size () > 12) Note ("... and " + std::to_string (d.size () - 12) + " more");
			uianchor::SetItem ("flights.changed");
			Header (ICON_LC_HAND, "HOW IT WAS FLOWN");
			fl = flights::FlownDifferently (s.a, s.b);
			for (const flights::Measure &m : fl.measures)
				if (m.differs) { ImGui::Bullet (); ImGui::SameLine (); Note (m.name + ": " + m.a + " against " + m.b); }
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (fl.alike ? ui::ACCENT : ui::CAUTION));
			ImGui::PushTextWrapPos (0);
			ImGui::TextUnformatted (fl.verdict.c_str ());
			ImGui::PopTextWrapPos ();
			ImGui::PopStyleColor ();
			uianchor::SetItem ("flights.verdict");
		}
		Header (ICON_LC_ROCKET, "THE SHIP AND THE FLYING");
		for (const std::string &l : flights::ShipAndFlying (s.a, cmp ? &s.b : nullptr)) Note (l);
		{
			std::string hash = s.a.head.value ("hash", std::string ());
			flights::Spread sp = flights::SpreadOf (s.dir, hash, "dvUsed");
			if (sp.flights >= 2) Note (Fmt ("Your own spread: delta-v used varies by %.0f m/s over ", sp.hi - sp.lo) + std::to_string (sp.flights) + " flights of this version.");
			else Note ("Fly a version twice to see how much is your flying.");
		}
		std::vector<std::string> fs_ = flights::Findings (s.a, cmp && !fl.alike);
		if (!fs_.empty ()) {
			Header (ICON_LC_LIGHTBULB, "FINDINGS");
			for (const std::string &f : fs_) { ImGui::Bullet (); ImGui::SameLine (); Note (f); }
		}
	}

	void DrawActions ()
	{
		State &s = S();
		Hangar &h = H();
		Header (ICON_LC_PLANE_TAKEOFF, "FLY");
		if (ui::PrimaryButton (ICON_LC_ROTATE_CCW "  Fly again (Ctrl+F)", ImVec2(-FLT_MIN, 0))) FlyAgain ();
		uianchor::SetItem ("flights.flyagain");
		if (!s.a.n) return;
		std::vector<flights::Restart> rs = flights::Restarts (s.a);
		if (!rs.empty ()) {
			bool changed = !flights::DefDiff (s.a.def, h.doc.Text ()).empty ();
			ui::TextDim ("Fly on from an event of %s:", s.a.Title ().c_str ());
			for (const flights::Restart &r : rs) {
				ImGui::PushID (r.name.c_str ());
				if (ui::SecondaryButton ((r.name + Fmt ("  (%.0f s)", r.t)).c_str (), ImVec2(-FLT_MIN, 0))) {
					std::string path = (fs::path (s.a.dir) / r.file).string ();
					returning = true;
					if (!flightlog::FlyFrom (path)) h.status = "Could not fly on from " + r.name, h.statusError = true, h.statusT = 0;
				}
				uianchor::SetItem (("flights.from." + r.name).c_str ());
				ImGui::PopID ();
			}
			if (changed) {
				// (does the change touch what was flying before the point: the mass says)
				vdef::VesselDef was, now = h.doc.def;
				std::vector<vdef::Finding> fi;
				double dm = 0;
				if (vdef::Parse (s.a.def, was, fi)) dm = vdef::ComputeMassProps (now).mass - vdef::ComputeMassProps (was).mass;
				Note (Fmt ("The ship has changed since this flight (dry mass %+.0f kg): a start from its restart points is not one the changed ship would have reached.", dm));
			}
		}
		if (ui::SecondaryButton (("Put the ship back as in " + s.a.Title ()).c_str (), ImVec2(-FLT_MIN, 0))) {
			vdef::VesselDef was;
			std::vector<vdef::Finding> fi;
			if (!s.a.def.empty () && vdef::Parse (s.a.def, was, fi) && !h.doc.readOnly) {
				ReplaceDef (h.doc.def, std::move (was)); // [impl17] (kept to the frame's end)
				Edited ();
				h.status = "The ship is back as it was in " + s.a.Title () + " (Ctrl+Z undoes it)", h.statusError = false, h.statusT = 0;
			}
		}
		uianchor::SetItem ("flights.restore");
	}

	void DrawRight (const stages::Layout &l)
	{
		float y = l.top + l.m;
		if (!BeginArea ("##fright", ImVec2(l.ds.x - l.m - l.rw, y), ImVec2(l.rw, l.ds.y - y - l.m))) { ImGui::End (); return; }
		ImGui::BeginChild ("##frs", ImVec2(0, 0));
		DrawActions ();
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		DrawGoals ();
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		DrawReport ();
		ui::ScrollFade ();
		ImGui::EndChild ();
		ImGui::End ();
	}
}

void Draw (const stages::Layout &l)
{
	LoadIfChanged ();
	DrawList (l);
	DrawMiddle (l);
	DrawRight (l);
}

bool FlyAgain ()
{
	Hangar &h = H();
	if (lastWhere < 0) { h.status = "Fly the ship once (Fly) to choose where it starts", h.statusError = true, h.statusT = 0; return false; }
	return Fly ((int)lastWhere, lastFuel);
}

void Flown (int where, double fuel)
{
	lastWhere = where, lastFuel = fuel;
	returning = true;
}

void Opened ()
{
	S().dir.clear ();
	if (returning) {
		returning = false;
		S().selectNewest = true;
		stages::SetBench (stages::FLIGHTS);
	}
}

bool Keys ()
{
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput) return false;
	if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_F, false)) { FlyAgain (); return true; }
	return false;
}

} // namespace flightsui
} // namespace creator
