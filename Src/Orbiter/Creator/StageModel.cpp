// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [stages] The Stages workbench's model (StageModel.h).

#include "StageModel.h"
#include "VesselDefExpr.h"
#include "TechLevel.h" // [r19] (task 6.4: tech::StackLaunch)
#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <set>

namespace creator {
namespace stages {

using vdef::json;
using vdef::VesselDef;
namespace vs = vdef::stack;

namespace {
	Vec3 Add (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	Vec3 Mul (const Vec3 &a, double s) { return Vec3{ a[0] * s, a[1] * s, a[2] * s }; }
	double Dot (const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	Vec3 Cross (const Vec3 &a, const Vec3 &b) { return Vec3{ a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
	double Len (const Vec3 &a) { return std::sqrt (Dot (a, a)); }
	Vec3 Unit (const Vec3 &a) { double l = Len (a); return l > 1e-12 ? Mul (a, 1.0 / l) : Vec3{ 0, 0, 1 }; }
	Vec3 MulM (const Mat3 &R, const Vec3 &v)
	{
		return Vec3{ R[0] * v[0] + R[1] * v[1] + R[2] * v[2], R[3] * v[0] + R[4] * v[1] + R[5] * v[2], R[6] * v[0] + R[7] * v[1] + R[8] * v[2] };
	}
	Mat3 MulMM (const Mat3 &A, const Mat3 &B)
	{
		Mat3 C{};
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
			double s = 0;
			for (int k = 0; k < 3; k++) s += A[i * 3 + k] * B[k * 3 + j];
			C[i * 3 + j] = s;
		}
		return C;
	}
	// a dock's frame: its dir, its rot made perpendicular, their cross product
	void Basis (const Vec3 &dir, const Vec3 &rot, Vec3 &a, Vec3 &b, Vec3 &c)
	{
		a = Unit (dir);
		b = Sub (rot, Mul (a, Dot (a, rot)));
		if (Len (b) < 1e-9) b = std::fabs (a[1]) < 0.9 ? Vec3{ 0, 1, 0 } : Vec3{ 1, 0, 0 }, b = Sub (b, Mul (a, Dot (a, b)));
		b = Unit (b);
		c = Cross (a, b);
	}
	std::string Fmt (const char *f, double v) { char b[64]; snprintf (b, sizeof(b), f, v); return b; }
	const vdef::Dock *FindDock (const VesselDef &d, const std::string &id)
	{
		for (const auto &k : d.docks) if (k.id == id) return &k;
		return nullptr;
	}
	bool IsStdGroup (const std::string &t) { return t == "ship" || t == "main"; }
	// the engines of a definition that burn on paper: its main group's, with a tank
	struct Eng { double F, Fsl, mdot; std::string tank; std::vector<std::string> feed; std::string part; std::string id; }; // [impl13] feed, part; [impl18] id
	std::vector<Eng> Engines (const VesselDef &d)
	{
		std::vector<Eng> out;
		for (const auto &id : d.groups.main) {
			const vdef::Thruster *t = d.FindThruster (id);
			std::string mem, tid; // [r19] (a docked member's tank: "et/lh2", crossfeed)
			if (!t || t->tank.empty () || (!d.FindTank (t->tank) && !vdef::SplitMemberTank (t->tank, mem, tid)) || t->isp <= 0 || t->thrust <= 0) continue;
			Eng e;
			e.F = t->thrust;
			e.mdot = t->thrust / t->isp;
			e.Fsl = t->ispRef ? e.mdot * *t->ispRef : t->thrust;
			e.tank = t->tank;
			e.id = t->id; // [impl18]
			e.part = t->part; // [impl13] (its part: gone with it)
			if (e.part.empty ()) { auto f = t->extra.find ("from"); if (f != t->extra.end () && f->is_string ()) e.part = f->get<std::string> (); }
			auto fd = t->extra.find ("feed");
			if (fd != t->extra.end () && fd->is_array ())
				for (const auto &x : *fd) if (x.is_string () && (d.FindTank (x.get<std::string> ()) || vdef::SplitMemberTank (x.get<std::string> (), mem, tid))) e.feed.push_back (x.get<std::string> ());
			if (e.feed.empty ()) e.feed.push_back (e.tank);
			out.push_back (e);
		}
		return out;
	}
	bool HasEngines (const VesselDef *d) { return d && !Engines (*d).empty (); }
}

Vec3 Xform::Apply (const Vec3 &p) const { return Add (t, MulM (R, p)); }
Vec3 Xform::Dir (const Vec3 &d) const { return MulM (R, d); }
Xform Xform::operator* (const Xform &o) const
{
	Xform x;
	x.R = MulMM (R, o.R);
	x.t = Apply (o.t);
	return x;
}

Xform DockedFrame (const vdef::Dock &da, const vdef::Dock &db)
{
	// b's dir turned onto -(a's dir), b's rot onto a's rot (Vessel::RelDockingPos)
	Vec3 as, bs, cs, at, bt, ct;
	Basis (db.dir, db.rot, as, bs, cs);
	Basis (Mul (da.dir, -1.0), da.rot, at, bt, ct);
	Xform x;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			x.R[i * 3 + j] = at[i] * as[j] + bt[i] * bs[j] + ct[i] * cs[j];
	x.t = Sub (da.pos, MulM (x.R, db.pos));
	return x;
}

int Model::PieceOf (const std::string &id) const
{
	for (size_t i = 0; i < pieces.size(); i++) if (pieces[i].id == id) return (int)i;
	return -1;
}

int Model::GroupOfMember (const std::string &id) const
{
	int p = PieceOf (id);
	return p >= 0 ? pieces[p].group : -1;
}

// =======================================================================
// The burn on paper

namespace {
	struct Sim {
		const Model &m;
		std::vector<VesselDef> res;           // the pieces' definitions (part frames resolved)
		std::vector<std::vector<Eng>> eng;
		std::vector<std::map<std::string, double>> tank, cap;
		std::vector<bool> attached, lit;      // lit: a member ignited
		std::vector<double> lost;             // jettisoned mass, by piece
		std::set<std::string> gone;           // jettisoned parts
		std::set<std::string> held;           // [impl18] engines (a part or a thruster of the ship) held until a step fires them
		enum { AUTO, ON, OFF } shipMain = AUTO;
		double t = 0;

		Sim (const Model &mm): m (mm) {}

		bool AnyMember () const
		{
			for (size_t i = 1; i < attached.size(); i++) if (attached[i]) return true;
			return false;
		}
		bool Lit (size_t p) const
		{
			if (p == 0) return shipMain == ON || (shipMain == AUTO && !AnyMember ());
			return lit[p];
		}
		double Mass () const
		{
			double s = 0;
			for (size_t p = 0; p < m.pieces.size(); p++) {
				if (!attached[p]) continue;
				s += m.pieces[p].dry - lost[p];
				for (auto &k : tank[p]) s += k.second;
			}
			return s;
		}
		struct Burning { size_t piece; const Eng *e; std::string tank; size_t from; }; // [impl13] tank: the one it draws from now; [r19] from: the piece that holds it (a docked member's: crossfeed)
		std::vector<Burning> Engines () const
		{
			std::vector<Burning> out;
			for (size_t p = 0; p < m.pieces.size(); p++) {
				if (!attached[p] || !Lit (p)) continue;
				for (const Eng &e : eng[p]) {
					if (p == 0 && !e.part.empty () && gone.count (e.part)) continue; // [impl13] (its part dropped)
					if (p == 0 && (held.count (e.id) || (!e.part.empty () && held.count (e.part)))) continue; // [impl18] (held until its step)
					for (const auto &id : e.feed) { // (the first of its feed not empty)
						std::string mem, tid;
						if (vdef::SplitMemberTank (id, mem, tid)) { // [r19] a docked member's tank: while it is docked (attached)
							int q = m.PieceOf (mem);
							if (q <= 0 || !attached[(size_t)q]) continue;
							auto it = tank[(size_t)q].find (tid);
							if (it != tank[(size_t)q].end() && it->second > 1e-9) { out.push_back ({ p, &e, tid, (size_t)q }); break; }
							continue;
						}
						auto it = tank[p].find (id);
						if (it != tank[p].end() && it->second > 1e-9) { out.push_back ({ p, &e, id, p }); break; }
					}
				}
			}
			return out;
		}
		// a channel on paper (false: it cannot be known)
		bool Channel (const std::string &n, double &v, const std::vector<std::map<std::string, double>> &tk, size_t next) const
		{
			auto frac = [&](size_t p, const std::string &id) {
				auto c = cap[p].find (id);
				auto k = tk[p].find (id);
				if (!attached[p] || c == cap[p].end() || c->second <= 0 || k == tk[p].end()) return 0.0;
				return k->second / c->second;
			};
			if (n == "stage:step") { v = (double)next; return true; }
			if (n.compare (0, 5, "tank:") == 0) {
				if (!res[0].FindTank (n.substr (5))) return false;
				v = frac (0, n.substr (5));
				return true;
			}
			if (n.compare (0, 6, "stack:") == 0) {
				size_t dot = n.find ('.', 6);
				if (dot == std::string::npos) return false;
				int p = m.PieceOf (n.substr (6, dot - 6));
				std::string ch = n.substr (dot + 1);
				if (p <= 0 || ch.compare (0, 5, "tank:") != 0 || !m.pieces[p].def) return false;
				if (!m.pieces[p].def->FindTank (ch.substr (5))) return false;
				v = frac ((size_t)p, ch.substr (5));
				return true;
			}
			return false;
		}
		bool Knowable (const vdef::Expr &x) const
		{
			if (x.Empty ()) return false;
			double v;
			for (const auto &c : x.Channels ()) if (!Channel (c, v, tank, 0)) return false;
			return true;
		}
		bool True (const vdef::Expr &x, const std::vector<std::map<std::string, double>> &tk, size_t next) const
		{
			const auto &ch = x.Channels ();
			return x.Eval ([&](int i) { double v = 0; Channel (ch[i], v, tk, next); return v; }) != 0.0;
		}
		// the tanks after burning dt more
		std::vector<std::map<std::string, double>> After (const std::vector<Burning> &b, double dt) const
		{
			auto tk = tank;
			for (const auto &x : b) {
				double &k = tk[x.from][x.tank];
				k = std::max (0.0, k - x.e->mdot * dt);
			}
			return tk;
		}
	};
}

static void RunBurn (Model &m)
{
	Burn &B = m.burn;
	B = Burn ();
	const size_t np = m.pieces.size(), ns = m.steps.size();
	B.stepT.assign (ns, -1.0);
	if (np == 0 || !m.pieces[0].def) return;
	Sim s (m);
	s.res.resize (np);
	s.eng.resize (np);
	s.tank.resize (np), s.cap.resize (np);
	s.attached.assign (np, false), s.lit.assign (np, false), s.lost.assign (np, 0.0);
	for (size_t p = 0; p < np; p++) {
		if (!m.pieces[p].def || !m.pieces[p].placed) continue;
		s.res[p] = vdef::Resolved (*m.pieces[p].def);
		s.eng[p] = Engines (s.res[p]);
		for (const auto &k : s.res[p].tanks) s.tank[p][k.id] = k.capacity, s.cap[p][k.id] = k.capacity;
		s.attached[p] = true;
	}
	// the ship's own engines wait for a step that ignites them
	for (const auto &st : m.steps)
		for (const auto &e : st.effects)
			if (e.op == "ignite") for (const auto &t : e.targets) {
				if (IsStdGroup (t)) s.shipMain = Sim::OFF;
				else if (m.PieceOf (t) < 0 && (s.res[0].FindPart (t) || s.res[0].FindThruster (t))) s.held.insert (t); // [impl18] an engine of the ship
			}
	std::vector<vdef::Expr> autoX (ns);
	for (size_t i = 0; i < ns; i++) { std::string err; autoX[i].Parse (m.steps[i].autoWhen, err); }

	// which pieces leave when a joint separates: the side without the ship
	auto subtree = [&](int c) {
		std::vector<int> out;
		for (size_t p = 0; p < np; p++)
			for (int q = (int)p; q > 0; q = m.pieces[q].parent)
				if (q == c) { out.push_back ((int)p); break; }
		return out;
	};
	std::vector<int> leaves (m.groups.size(), -1);
	auto apply = [&](const vs::Effect &e, int step) {
		if (e.op == "ignite" || e.op == "shutdown") {
			bool on = e.op == "ignite";
			for (const auto &t : e.targets) {
				if (IsStdGroup (t)) { s.shipMain = on ? Sim::ON : Sim::OFF; continue; }
				if (m.PieceOf (t) < 0 && (s.res[0].FindPart (t) || s.res[0].FindThruster (t))) { if (on) s.held.erase (t); else s.held.insert (t); continue; } // [impl18]
				int p = m.PieceOf (t);
				if (p > 0 && (!on || s.attached[p])) s.lit[p] = on;
			}
		} else if (e.op == "separate") {
			for (const auto &t : e.targets)
				for (size_t c = 1; c < np; c++) {
					if (m.pieces[c].joint != t || !s.attached[c]) continue;
					for (int p : subtree ((int)c)) {
						if (!s.attached[p]) continue;
						s.attached[p] = false;
						int g = m.pieces[p].group;
						if (g >= 0 && leaves[g] < 0) leaves[g] = step;
					}
				}
		} else if (e.op == "jettison") {
			const VesselDef &d = s.res[0];
			for (const auto &t : e.targets) {
				// the part and the parts hanging from it
				for (const auto &p : d.parts) {
					bool under = false;
					for (const vdef::Part *q = &p; q; q = q->parent.empty () ? nullptr : d.FindPart (q->parent))
						if (q->id == t) { under = true; break; }
					if (under && s.gone.insert (p.id).second) s.lost[0] += vdef::DataOf (d, p).mass;
				}
			}
			// [impl13] the stores in the parts that went: their propellant with them
			for (const auto &k : d.tanks) {
				auto f = k.extra.find ("from");
				if (f == k.extra.end ()) continue;
				std::vector<std::string> in;
				if (f->is_string ()) in.push_back (f->get<std::string> ());
				else if (f->is_array ()) for (const auto &x : *f) if (x.is_string ()) in.push_back (x.get<std::string> ());
				bool all = !in.empty ();
				for (const auto &x : in) if (!s.gone.count (x)) all = false;
				if (all) s.tank[0][k.id] = 0.0;
			}
		}
	};

	size_t next = 0;
	int running = -1;
	size_t runEffect = 0;
	double waitLeft = 0;
	auto cont = [&]() { // the running step's effects up to a wait
		while (running >= 0) {
			const auto &st = m.steps[running];
			if (runEffect >= st.effects.size ()) { running = -1; break; }
			const auto &e = st.effects[runEffect++];
			if (e.op == "wait") { if (e.seconds > 0) { waitLeft = e.seconds; return; } continue; }
			apply (e, running);
		}
	};
	auto run = [&](size_t i) {
		B.stepT[i] = s.t;
		next = i + 1;
		running = (int)i, runEffect = 0, waitLeft = 0;
		cont ();
	};
	B.padMass = s.Mass ();
	for (int guard = 0; guard < 2000; guard++) {
		if (running >= 0 && waitLeft <= 0) { cont (); continue; }
		auto burning = s.Engines ();
		if (running < 0 && next < ns) {
			const auto &st = m.steps[next];
			bool knowable = s.Knowable (autoX[next]);
			if (knowable && s.True (autoX[next], s.tank, next)) { run (next); continue; }
			// [impl16] a step that only releases the launch stand (or waits): the pilot's first press,
			// before anything burns on paper
			if (!knowable && s.t <= 0) {
				bool only = !st.effects.empty ();
				for (const auto &e : st.effects) if (e.op != "release" && e.op != "wait") only = false;
				if (only) { run (next); continue; }
			}
			// [impl13] a Stage-key step that drops parts with engines on them runs when those engines
			// are spent (as a pilot drops spent boosters), the rest still burning
			if (!knowable && !burning.empty ()) {
				const VesselDef &d = s.res[0];
				std::set<std::string> drops;
				for (const auto &e : st.effects)
					if (e.op == "jettison")
						for (const auto &t : e.targets)
							for (const auto &p : d.parts)
								for (const vdef::Part *q = &p; q; q = q->parent.empty () ? nullptr : d.FindPart (q->parent))
									if (q->id == t) { drops.insert (p.id); break; }
				bool engines = false, spent = true;
				for (const Eng &e : s.eng[0])
					if (!e.part.empty () && drops.count (e.part) && !s.gone.count (e.part)) {
						engines = true;
						for (const auto &b : burning) if (b.piece == 0 && b.e == &e) spent = false;
					}
				if (engines && spent) { run (next); continue; }
			}
			if (burning.empty ()) {
				if (knowable)
					B.notes.push_back ("Step " + std::to_string (next + 1) + " \"" + (st.label.empty () ? st.id : st.label)
						+ "\": its condition never comes true on paper (taken by the Stage key)");
				run (next);
				continue;
			}
		}
		if (burning.empty ()) {
			if (running >= 0) { s.t += waitLeft; waitLeft = 0; continue; }
			break;
		}
		// burn until a tank runs dry, a wait ends or the due step's condition holds
		double F = 0, mdot = 0;
		std::map<std::pair<size_t, std::string>, double> rate;
		for (const auto &b : burning) { F += b.e->F; mdot += b.e->mdot; rate[{ b.from, b.tank }] += b.e->mdot; }
		double dt = 1e30;
		for (const auto &r : rate) dt = std::min (dt, s.tank[r.first.first][r.first.second] / r.second);
		if (running >= 0) dt = std::min (dt, waitLeft);
		if (running < 0 && next < ns && s.Knowable (autoX[next])) {
			const vdef::Expr &x = autoX[next];
			if (s.True (x, s.After (burning, dt), next)) {
				// (the first time it holds: sampled, then halved)
				double lo = 0, hi = dt;
				for (int k = 1; k <= 64; k++) {
					double tk = dt * k / 64.0;
					if (s.True (x, s.After (burning, tk), next)) { hi = tk; lo = dt * (k - 1) / 64.0; break; }
				}
				for (int k = 0; k < 50; k++) {
					double mid = 0.5 * (lo + hi);
					if (s.True (x, s.After (burning, mid), next)) hi = mid; else lo = mid;
				}
				dt = hi;
			}
		}
		if (dt >= 1e29) break;
		Burn::Phase ph;
		ph.t0 = s.t, ph.t1 = s.t + dt;
		ph.m0 = s.Mass ();
		ph.m1 = ph.m0 - mdot * dt;
		ph.F = F, ph.mdot = mdot;
		std::set<int> gs;
		for (const auto &b : burning) if (m.pieces[b.piece].group >= 0) gs.insert (m.pieces[b.piece].group);
		ph.groups.assign (gs.begin (), gs.end ());
		B.phases.push_back (ph);
		// the sea-level thrust: the lift-off groups' (those of the first phase) at
		// sea level, the others in vacuum
		const auto &first = B.phases.front ().groups;
		double fs = 0;
		for (const auto &b : burning) {
			int g = m.pieces[b.piece].group;
			fs += std::find (first.begin (), first.end (), g) != first.end () ? b.e->Fsl : b.e->F;
		}
		B.phases.back ().Fsl = fs;
		s.tank = s.After (burning, dt);
		for (auto &tp : s.tank) for (auto &k : tp) if (k.second < 1e-6) k.second = 0;
		s.t += dt;
		if (running >= 0) waitLeft = std::max (0.0, waitLeft - dt);
	}
	// the figures: each phase's delta-v, credited to the burning group that leaves first
	for (auto &g : m.groups) { g.burns = false; g.seaLevel = false; g.dvVac = g.dvSl = g.twr = g.burnTime = 0; g.with.clear (); }
	for (size_t gi = 0; gi < m.groups.size(); gi++) m.groups[gi].leaves = leaves[gi];
	for (size_t k = 0; k < B.phases.size(); k++) {
		Burn::Phase &ph = B.phases[k];
		if (ph.m1 <= 0 || ph.mdot <= 0) continue;
		double lr = std::log (ph.m0 / ph.m1);
		ph.dvVac = ph.F / ph.mdot * lr;
		ph.dvSl = ph.Fsl / ph.mdot * lr;
		B.dvVac += ph.dvVac, B.dvSl += ph.dvSl;
		int best = -1, bestLeave = INT_MAX;
		for (int g : ph.groups) {
			int l = leaves[g] < 0 ? INT_MAX - 1 : leaves[g];
			if (best < 0 || l < bestLeave) best = g, bestLeave = l;
		}
		ph.credit = best;
		for (int g : ph.groups) {
			Group &G = m.groups[g];
			if (!G.burns) { G.burns = true; G.twr = ph.Fsl / (ph.m0 * m.g); }
			G.burnTime += ph.t1 - ph.t0;
		}
		if (best >= 0) {
			Group &G = m.groups[best];
			G.dvVac += ph.dvVac, G.dvSl += ph.dvSl;
			for (int g : ph.groups) if (g != best && std::find (G.with.begin (), G.with.end (), g) == G.with.end ()) G.with.push_back (g);
		}
	}
	// [impl13] the delta-v between the steps (a ship of one vessel: its stages are the steps that
	// drop its parts): segment k before step k runs, the last after the last step
	B.dvBySegment.assign (ns + 1, 0.0);
	for (const auto &ph : B.phases) {
		size_t k = 0;
		while (k < ns && B.stepT[k] >= 0 && B.stepT[k] <= ph.t0 + 1e-9) k++;
		B.dvBySegment[k] += ph.dvVac;
	}
	if (!B.phases.empty ()) {
		for (int g : B.phases.front ().groups) {
			m.groups[g].seaLevel = true;
			m.groups[g].twr = B.phases.front ().Fsl / (B.phases.front ().m0 * m.g);
		}
		B.twrLiftoff = B.phases.front ().Fsl / (B.phases.front ().m0 * m.g);
	}
	for (size_t i = 0; i < ns; i++)
		if (B.stepT[i] < 0) B.notes.push_back ("Step " + std::to_string (i + 1) + " \"" + (m.steps[i].label.empty () ? m.steps[i].id : m.steps[i].label) + "\" is never reached on paper");
}

// =======================================================================
// Build

namespace { bool IsDecoupler (const std::string &kind); } // ([impl16] below)

Model Build (const VesselDef &ship, const std::map<std::string, const VesselDef*> &members, double g)
{
	Model m;
	m.g = g;
	vs::Read (ship, m.stack, m.steps, nullptr);
	Piece sp;
	sp.id = "ship", sp.cls = ship.className, sp.def = &ship, sp.placed = true;
	m.pieces.push_back (sp);
	for (const auto &mb : m.stack.members) {
		Piece p;
		p.id = mb.id, p.cls = mb.cls;
		auto it = members.find (mb.id);
		p.def = it != members.end () ? it->second : nullptr;
		if (!p.def) m.problems.push_back ("Member " + mb.id + ": no definition for class " + mb.cls);
		m.pieces.push_back (p);
	}
	for (auto &p : m.pieces) {
		if (!p.def) continue;
		p.dry = vdef::ComputeMassProps (*p.def).mass;
		p.fuel = 0;
		for (const auto &t : p.def->tanks) p.fuel += t.capacity;
	}
	// placed by the joints, from the ship out
	std::vector<VesselDef> res (m.pieces.size());
	for (size_t i = 0; i < m.pieces.size(); i++) if (m.pieces[i].def) res[i] = vdef::Resolved (*m.pieces[i].def);
	for (bool more = true; more; ) {
		more = false;
		for (const auto &j : m.stack.joints) {
			int a = m.PieceOf (j.a.member), b = m.PieceOf (j.b.member);
			if (a < 0 || b < 0) continue;
			int k = -1, o = -1;
			const vs::JointEnd *ke = nullptr, *oe = nullptr;
			if (m.pieces[a].placed && !m.pieces[b].placed) k = a, o = b, ke = &j.a, oe = &j.b;
			else if (m.pieces[b].placed && !m.pieces[a].placed) k = b, o = a, ke = &j.b, oe = &j.a;
			if (k < 0 || !m.pieces[o].def || !m.pieces[k].def) continue;
			const vdef::Dock *dk = FindDock (res[k], ke->dock), *dob = FindDock (res[o], oe->dock);
			if (!dk || !dob) {
				m.problems.push_back ("Joint " + j.id + ": " + (dk ? oe->member + " has no dock \"" + oe->dock : ke->member + " has no dock \"" + ke->dock) + "\"");
				continue;
			}
			Piece &P = m.pieces[o];
			P.T = m.pieces[k].T * DockedFrame (*dk, *dob);
			P.placed = true;
			P.parent = k;
			P.joint = j.id;
			Vec3 d = m.pieces[k].T.Dir (dk->dir);
			P.axial = std::fabs (Unit (d)[2]) > 0.7;
			more = true;
		}
	}
	for (size_t i = 1; i < m.pieces.size(); i++)
		if (!m.pieces[i].placed && m.pieces[i].def) m.problems.push_back ("Member " + m.pieces[i].id + " is not joined to the ship");

	// the groups: the ship; the stages along the axis (top to bottom); the side pieces of one class at one stage
	auto depth = [&](int p) { int d = 0; for (; p > 0 && d < 64; p = m.pieces[p].parent) d++; return d; };
	Group gs;
	gs.title = "The ship", gs.ship = true, gs.pieces = { 0 };
	m.pieces[0].group = 0;
	m.groups.push_back (gs);
	std::vector<int> axial, side;
	for (size_t i = 1; i < m.pieces.size(); i++) {
		if (!m.pieces[i].placed) continue;
		bool ax = m.pieces[i].axial;
		for (int q = m.pieces[i].parent; q > 0; q = m.pieces[q].parent) if (!m.pieces[q].axial) ax = false; // (beyond a side piece: at the side)
		(ax ? axial : side).push_back ((int)i);
	}
	std::stable_sort (axial.begin (), axial.end (), [&](int a, int b) { return depth (a) < depth (b); });
	int nax = (int)axial.size ();
	for (int k = 0; k < nax; k++) {
		Group g;
		g.title = "Stage " + std::to_string (nax - k);
		g.pieces = { axial[k] };
		g.level = k + 1;
		m.pieces[axial[k]].group = (int)m.groups.size ();
		m.groups.push_back (g);
	}
	std::stable_sort (side.begin (), side.end (), [&](int a, int b) { return depth (a) < depth (b); });
	for (int i : side) {
		int found = -1;
		for (size_t g = 0; g < m.groups.size (); g++) {
			const Group &G = m.groups[g];
			if (G.axial || G.ship) continue;
			const Piece &f = m.pieces[G.pieces[0]];
			if (f.cls == m.pieces[i].cls && f.parent == m.pieces[i].parent) found = (int)g;
		}
		if (found < 0) {
			Group g;
			g.axial = false;
			g.title = HasEngines (m.pieces[i].def) ? "Boosters" : "Side pieces";
			int pg = m.pieces[m.pieces[i].parent].group;
			g.level = pg >= 0 ? m.groups[pg].level : 0;
			found = (int)m.groups.size ();
			m.groups.push_back (g);
		}
		m.groups[found].pieces.push_back (i);
		m.pieces[i].group = found;
	}
	for (size_t g = 0; g < m.groups.size (); g++) m.groups[g].colour = (int)g;
	RunBurn (m);
	// [impl16] a ship of one vessel: the steps that drop parts, as cards
	if (!m.Staged ()) {
		const VesselDef &d = ship;
		for (size_t k = 0; k < m.steps.size (); k++) {
			Drop dr;
			dr.step = (int)k;
			vs::Effect all;
			all.op = "jettison";
			for (const auto &e : m.steps[k].effects)
				if (e.op == "jettison")
					for (const auto &t : e.targets)
						for (const auto &b : PartsBelow (d, t)) // (what hangs from a part leaves with it)
							if (std::find (dr.parts.begin (), dr.parts.end (), b) == dr.parts.end ()) dr.parts.push_back (b);
			if (dr.parts.empty ()) continue;
			for (const auto &id : dr.parts)
				if (const vdef::Part *p = d.FindPart (id)) dr.dry += vdef::DataOf (d, *p).mass;
			for (const auto &t : d.tanks) {
				auto fr = t.extra.find ("from");
				std::vector<std::string> from;
				if (fr != t.extra.end () && fr->is_string ()) from.push_back (fr->get<std::string> ());
				else if (fr != t.extra.end () && fr->is_array ()) for (const auto &x : *fr) if (x.is_string ()) from.push_back (x.get<std::string> ());
				bool in = !from.empty ();
				for (const auto &x : from) if (std::find (dr.parts.begin (), dr.parts.end (), x) == dr.parts.end ()) in = false;
				if (in) dr.fuel += t.capacity;
			}
			all.targets = dr.parts;
			std::stable_partition (all.targets.begin (), all.targets.end (), [&](const std::string &t) { return !IsDecoupler (PartKind (d, t)); }); // (what they hold first)
			std::string w = EffectText (m, all); // ("Drop 4 boosters and 4 side decouplers (debris)")
			if (w.rfind ("Drop ", 0) == 0) w = w.substr (5);
			size_t dbr = w.rfind (" (debris)");
			if (dbr != std::string::npos) w = w.substr (0, dbr);
			dr.what = w;
			dr.title = m.steps[k].label.empty () ? StepName (m, m.steps[k]) : m.steps[k].label;
			dr.colour = (int)m.drops.size () + 1;
			m.drops.push_back (dr);
		}
	}
	return m;
}

// =======================================================================
// The preview

bool LowestGear (const Model &m, vdef::TouchdownSet &set, int &piece)
{
	// the ship's "down": out of its own first set's plane, away from its middle (a rocket: -z)
	Vec3 down{ 0, 0, -1 };
	// [r19] (task 6.4) a stack launch (a Real or Future one) stands on the stack's tail whatever its root's gear: a
	// winged orbiter's wheels are not the stack's "down"
	if (!m.pieces.empty () && m.pieces[0].def && !tech::StackLaunch (*m.pieces[0].def)) {
		VesselDef r = vdef::Resolved (*m.pieces[0].def);
		if (!r.gear.sets.empty () && r.gear.sets[0].points.size () >= 3) {
			const auto &p = r.gear.sets[0].points;
			Vec3 n = Unit (Cross (Sub (p[1].pos, p[0].pos), Sub (p[2].pos, p[0].pos)));
			Vec3 c = Mul (Add (Add (p[0].pos, p[1].pos), p[2].pos), 1.0 / 3.0);
			Vec3 cg = vdef::ComputeMassProps (r).cg;
			if (Dot (n, Sub (c, cg)) < 0) n = Mul (n, -1.0);
			down = n;
		}
	}
	double best = -1e30;
	piece = -1;
	for (size_t i = 0; i < m.pieces.size (); i++) {
		const Piece &P = m.pieces[i];
		if (!P.def || !P.placed) continue;
		VesselDef r = vdef::Resolved (*P.def);
		if (r.gear.sets.empty () || r.gear.sets[0].points.size () < 3) continue;
		vdef::TouchdownSet s = r.gear.sets[0];
		double lo = -1e30;
		for (auto &q : s.points) { q.pos = P.T.Apply (q.pos); lo = std::max (lo, Dot (q.pos, down)); }
		if (lo > best + 1e-6) best = lo, set = s, piece = (int)i;
	}
	return piece >= 0;
}

void AddStandAttachment (VesselDef &def, const vdef::TouchdownSet *lowest)
{
	vdef::TouchdownSet s;
	if (lowest) s = *lowest;
	else {
		VesselDef r = vdef::Resolved (def);
		if (r.gear.sets.empty ()) return;
		s = r.gear.sets[0];
	}
	if (s.points.size () < 3) return;
	const auto &p = s.points;
	Vec3 c{ 0, 0, 0 };
	for (const auto &q : p) c = Add (c, q.pos);
	c = Mul (c, 1.0 / p.size ());
	Vec3 n = Unit (Cross (Sub (p[1].pos, p[0].pos), Sub (p[2].pos, p[0].pos)));
	Vec3 cg = vdef::ComputeMassProps (def).cg;
	if (Dot (n, Sub (c, cg)) < 0) n = Mul (n, -1.0);
	Vec3 up{ 0, 1, 0 };
	if (std::fabs (Dot (up, n)) > 0.9) up = Vec3{ 1, 0, 0 };
	Vec3 rot = Unit (Sub (up, Mul (n, Dot (up, n))));
	vdef::Attachment a;
	a.id = "stand";
	a.toParent = true;
	a.pos = c, a.dir = n, a.rot = rot;
	a.tag = "STAND";
	for (auto it = def.attachments.begin (); it != def.attachments.end (); ++it)
		if (it->id == a.id) { def.attachments.erase (it); break; }
	def.attachments.push_back (a);
}

namespace {
	// [r19] (task 6.5) a thruster's propellant in a definition made without the stack's members (the preview, the
	// ship alone): a docked member's tank ("<member>/<tank>", a crossfeed: its "tank" and its "feed") named as
	// local (member, tank) gives it, or let go ("": no such tank in it). Left as it was, Orbiter refused the
	// definition ("no member in the stack") and the hangar drew none of the ship's parts
	using LocalTank = std::function<std::string (const std::string &member, const std::string &tank)>;
	void LocalTanks (vdef::Thruster &x, const LocalTank &local)
	{
		auto name = [&](const std::string &t) {
			std::string mem, tid;
			return vdef::SplitMemberTank (t, mem, tid) ? local (mem, tid) : t;
		};
		x.tank = name (x.tank);
		auto f = x.extra.find ("feed");
		if (f == x.extra.end () || !f->is_array ()) return;
		json l = json::array ();
		for (const auto &e : *f) {
			if (!e.is_string ()) continue;
			std::string n = name (e.get<std::string> ());
			if (!n.empty ()) l.push_back (n);
		}
		if (l.empty ()) { x.extra.erase (f); return; }
		*f = l;
		if (x.tank.empty ()) x.tank = l[0].get<std::string> (); // (the member's tank let go: the next it draws from)
	}
}

namespace {
	// [r19] (task 6.6) a stack launch's footprint, the preview's touchdown set: the lowest set (a booster's skirt, in the
	// ship's frame: LowestGear's), and every other piece's base let down to its plane - the stack's tail on the ground,
	// its CG inside what it stands on (Orbiter's CG is the empty ship's: the orbiter's side, past the boosters' skirts).
	// Orbiter lands a ship on its first three points (their plane and their springs' balance), so the three first are
	// the three around the CG with the most room, and they carry the whole stack, full, with about a centimetre of sag
	// (the kit's base springs are a booster's: on them the stack sank 1.3 m). On the Ground apron it stood on one skirt
	// and fell onto the orbiter; on the pad the stand holds it either way
	vdef::TouchdownSet Footprint (const Model &m, const vdef::TouchdownSet &low, const Vec3 &cg)
	{
		const double SAG = 0.01, G = 9.80665; // [m] [m/s^2]
		vdef::TouchdownSet s = low;
		s.extra.erase ("from"); // (the pieces' parts: not the ship's)
		if (low.points.size () < 3) return s;
		double z = low.points[0].pos[2];
		for (const auto &q : low.points) z = std::min (z, q.pos[2]);
		double full = 0;
		for (const Piece &P : m.pieces) {
			if (!P.def || !P.placed) continue;
			full += P.dry + P.fuel;
			VesselDef r = vdef::Resolved (*P.def);
			if (r.gear.sets.empty () || r.gear.sets[0].points.size () < 3) continue;
			for (auto q : r.gear.sets[0].points) {
				q.pos = P.T.Apply (q.pos);
				q.pos[2] = z;
				bool seen = false;
				for (const auto &o : s.points) seen = seen || Len (Sub (o.pos, q.pos)) < 0.01;
				if (!seen) s.points.push_back (q);
			}
		}
		// the three first: the triangle the CG is deepest in (its least distance to an edge, along the ground)
		auto room = [&](const Vec3 &a, const Vec3 &b, const Vec3 &c) {
			const Vec3 *v[3] = { &a, &b, &c };
			const double turn = ((*v[1])[0] - (*v[0])[0]) * ((*v[2])[1] - (*v[0])[1]) - ((*v[1])[1] - (*v[0])[1]) * ((*v[2])[0] - (*v[0])[0]);
			if (std::fabs (turn) < 1e-9) return -1e30;
			double d = 1e30;
			for (int i = 0; i < 3; i++) {
				const Vec3 &p = *v[i], &q = *v[(i + 1) % 3];
				const double ex = q[0] - p[0], ey = q[1] - p[1];
				d = std::min (d, (turn > 0 ? 1 : -1) * (ex * (cg[1] - p[1]) - ey * (cg[0] - p[0])) / std::sqrt (ex * ex + ey * ey));
			}
			return d;
		};
		size_t bi = 0, bj = 1, bk = 2;
		double best = room (s.points[0].pos, s.points[1].pos, s.points[2].pos);
		for (size_t i = 0; i < s.points.size (); i++)
			for (size_t j = i + 1; j < s.points.size (); j++)
				for (size_t k = j + 1; k < s.points.size (); k++) {
					const double r = room (s.points[i].pos, s.points[j].pos, s.points[k].pos);
					if (r > best + 1e-9) best = r, bi = i, bj = j, bk = k;
				}
		std::vector<vdef::TouchdownPoint> pts{ s.points[bi], s.points[bj], s.points[bk] };
		for (size_t i = 0; i < s.points.size (); i++) if (i != bi && i != bj && i != bk) pts.push_back (s.points[i]);
		s.points = pts;
		const double k = full * G / (SAG * 3); // (each of the three's share of the weight)
		for (auto &q : s.points) {
			q.part.clear (); // (Resolved's and placed: in the ship's design frame)
			if (q.stiffness < k) {
				const double f = q.stiffness > 0 ? k / q.stiffness : 0;
				q.damping = f > 0 ? q.damping * f : 0.1 * k; // (as damped as it was: Orbiter's default, 0.1 s, if it had none)
				q.stiffness = k;
			}
		}
		return s;
	}
}

VesselDef Preview (const Model &m, const MeshNamer &mesh, bool stand)
{
	VesselDef d = *m.pieces[0].def;
	d.extra.erase ("stack");
	d.extra.erase ("sequence");
	// (the staging effects of the ship's actions: nothing to stage here)
	for (auto &a : d.actions)
		a.effects.erase (std::remove_if (a.effects.begin (), a.effects.end (), [](const vdef::ActionEffect &e) {
			return (e.op == "ignite" || e.op == "shutdown" || e.op == "separate" || e.op == "jettison"
				|| e.op == "wait" || e.op == "release" || e.op == "stage"); }), a.effects.end ());
	d.actions.erase (std::remove_if (d.actions.begin (), d.actions.end (), [](const vdef::Action &a) { return a.effects.empty (); }), d.actions.end ());
	// the engines lit at lift-off: the first step that ignites anything
	std::set<std::string> lift;
	bool shipStep = false;
	for (const auto &st : m.steps) {
		bool any = false;
		for (const auto &e : st.effects) if (e.op == "ignite") { any = true; for (auto &t : e.targets) lift.insert (t); }
		if (any) break;
	}
	for (const auto &st : m.steps) for (const auto &e : st.effects) if (e.op == "ignite") for (auto &t : e.targets) if (IsStdGroup (t)) shipStep = true;
	bool shipLift = lift.count ("ship") || lift.count ("main") || (!shipStep && !m.Staged ());
	std::vector<std::string> main = shipLift ? d.groups.main : std::vector<std::string> ();
	const std::string root = d.parts.empty () ? std::string () : d.parts[0].id;
	double size = d.size ? *d.size : 10.0;
	for (size_t i = 1; i < m.pieces.size (); i++) {
		const Piece &P = m.pieces[i];
		if (!P.def || !P.placed) continue;
		VesselDef r = vdef::Resolved (*P.def);
		const std::string pre = P.id + "_";
		const Xform &T = P.T;
		bool commutes = std::fabs (T.t[0]) < 1e-9 && std::fabs (T.R[1]) < 1e-9 && std::fabs (T.R[2]) < 1e-9 && std::fabs (T.R[3]) < 1e-9 && std::fabs (T.R[6]) < 1e-9;
		for (const auto &p : r.parts) {
			vdef::Part q = p;
			q.id = pre + p.id;
			q.parent = p.parent.empty () ? root : pre + p.parent;
			q.attachNode.clear (), q.attachAt.clear (), q.attachObj = false;
			q.attachExtra = json::object ();
			if (!p.mirrorOf.empty ()) {
				if (!commutes) continue; // (a mirror image turned off the x = 0 plane: not drawn)
				q.mirrorOf = pre + p.mirrorOf;
				d.parts.push_back (q);
				continue;
			}
			q.mesh = p.mesh.empty () ? std::string () : mesh (P.id, p.mesh);
			vdef::Placement pl = vdef::PlacementOf (r, p);
			Mat3 lin = MulMM (T.R, pl.lin);
			Vec3 rot; double sc;
			if (!vdef::FromLinear (lin, rot, sc)) continue;
			q.pos = T.Apply (pl.pos);
			for (double &c : rot) c = std::round (c * 1e6) / 1e6;
			for (double &c : q.pos) c = std::round (c * 1e6) / 1e6;
			q.rot = rot, q.scale = sc;
			d.parts.push_back (q);
		}
		for (const auto &t : r.tanks) { vdef::Tank k = t; k.id = pre + t.id; d.tanks.push_back (k); }
		bool lit = lift.count (P.id) != 0;
		for (const auto &id : r.groups.main) {
			const vdef::Thruster *t = r.FindThruster (id);
			if (!t) continue;
			vdef::Thruster x = *t;
			x.id = pre + t->id;
			x.part.clear ();
			x.pos = T.Apply (t->pos), x.dir = T.Dir (t->dir);
			{ // its own tanks as placed here ([r19] task 6.5: its feed too; another member's, "<member>/<tank>", below)
				std::string a, b;
				auto own = [&](const std::string &n) { return n.empty () || vdef::SplitMemberTank (n, a, b) ? n : pre + n; };
				x.tank = own (t->tank);
				auto f = x.extra.find ("feed");
				if (f != x.extra.end () && f->is_array ())
					for (auto &e : *f) if (e.is_string ()) e = own (e.get<std::string> ());
			}
			for (auto &e : x.exhausts) { if (e.pos) e.pos = T.Apply (*e.pos); if (e.dir) e.dir = T.Dir (*e.dir); }
			for (auto &s : x.streams) { if (s.pos) s.pos = T.Apply (*s.pos); if (s.dir) s.dir = T.Dir (*s.dir); }
			d.thrusters.push_back (x);
			if (lit) main.push_back (x.id);
		}
		size = std::max (size, Len (T.t) + (r.size ? *r.size : 10.0));
	}
	d.groups.main = main;
	// [r19] (task 6.5) a docked member's tank (a crossfeed: the ship's main engines burning the external tank's
	// propellant) is that member's tank as placed here, "<member>_<tank>"
	for (auto &x : d.thrusters)
		LocalTanks (x, [&](const std::string &mem, const std::string &tid) {
			const std::string n = mem + "_" + tid;
			const int p = m.PieceOf (mem);
			return p > 0 && m.pieces[p].placed && d.FindTank (n) ? n : std::string ();
		});
	vdef::TouchdownSet low;
	int lp = -1;
	const bool launch = tech::StackLaunch (*m.pieces[0].def); // [r19] (task 6.6: it stands on its footprint; the stand below: on low)
	if (LowestGear (m, low, lp) && lp > 0) {
		low.id = "stack";
		low.when.clear ();
		d.gear.sets = { launch ? Footprint (m, low, vdef::ComputeMassProps (d).cg) : low };
	} else if (lp == 0 && launch && !d.gear.sets.empty ()) d.gear.sets[0] = Footprint (m, low, vdef::ComputeMassProps (d).cg); // (the root's own base lowest)
	d.size = size;
	d.clipRadius.reset ();
	if (stand) {
		if (lp >= 0) AddStandAttachment (d, &low);
		else AddStandAttachment (d);
	}
	return d;
}

VesselDef ShipAlone (const VesselDef &ship)
{
	VesselDef d = ship;
	d.extra.erase ("stack");
	d.extra.erase ("sequence");
	for (auto &x : d.thrusters) LocalTanks (x, [](const std::string &, const std::string &) { return std::string (); }); // (no member is made)
	return d;
}

// =======================================================================
// The sequence from the stack

json WriteSequence (const Model &m)
{
	json seq = json::array ();
	std::set<std::string> ids;
	auto uid = [&](const std::string &b) {
		std::string id = b;
		for (int k = 2; ids.count (id); k++) id = b + std::to_string (k);
		ids.insert (id);
		return id;
	};
	// the stages along the axis, bottom first; the side pieces with engines at each
	std::vector<int> core;
	for (size_t g = 1; g < m.groups.size (); g++) if (m.groups[g].axial) core.push_back (m.groups[g].pieces[0]);
	std::reverse (core.begin (), core.end ());
	auto sides = [&](int piece) {
		std::vector<int> out;
		for (size_t i = 1; i < m.pieces.size (); i++)
			if (m.pieces[i].placed && !m.pieces[i].axial && m.pieces[i].parent == piece && HasEngines (m.pieces[i].def)) out.push_back ((int)i);
		return out;
	};
	auto boosterSteps = [&](int piece) {
		std::vector<int> sd = sides (piece);
		if (sd.empty ()) return;
		const Piece &f = m.pieces[sd[0]];
		std::string tank = Engines (*f.def).front ().tank;
		json st = json::object ();
		st["id"] = uid ("boosters");
		st["label"] = "Drop the boosters";
		st["auto"] = "stack:" + f.id + ".tank:" + tank + " <= 0";
		json j = json::array ();
		for (int i : sd) j.push_back (m.pieces[i].joint);
		st["do"] = json::array ({ json{ { "separate", j.size () == 1 ? j[0] : j } } });
		seq.push_back (st);
	};
	int bottom = core.empty () ? 0 : core.front ();
	{
		json t = json::array ();
		t.push_back (bottom == 0 ? std::string ("ship") : m.pieces[bottom].id);
		for (int i : sides (bottom)) t.push_back (m.pieces[i].id);
		json st = json::object ();
		st["id"] = uid ("ignite");
		st["label"] = "Ignite";
		st["do"] = json::array ({ json{ { "ignite", t.size () == 1 ? t[0] : t } } });
		seq.push_back (st);
	}
	boosterSteps (bottom);
	for (size_t k = 0; k < core.size (); k++) {
		const Piece &P = m.pieces[core[k]];
		int up = P.parent;
		const Group &G = m.groups[P.group];
		std::string n = G.title.size () > 6 ? G.title.substr (6) : std::to_string (k + 1);
		json st = json::object ();
		st["id"] = uid ("stage" + n);
		st["label"] = "Separate stage " + n;
		json next = json::array ();
		next.push_back (up <= 0 ? std::string ("ship") : m.pieces[up].id);
		if (up > 0) for (int i : sides (up)) next.push_back (m.pieces[i].id);
		st["do"] = json::array ({ json{ { "shutdown", P.id } }, json{ { "separate", P.joint } }, json{ { "wait", 2 } },
			json{ { "ignite", next.size () == 1 ? next[0] : next } } });
		seq.push_back (st);
		if (up > 0) boosterSteps (up);
	}
	return seq;
}

// =======================================================================
// Words

unsigned ColourRgb (int colour)
{
	static const unsigned PAL[] = { 0x4FC3F7, 0xF2A33A, 0x6FD08C, 0xB48CF2, 0xF27BA8, 0xE8D25A };
	return PAL[(colour < 0 ? 0 : colour) % 6];
}

std::string NameOf (const Model &m, const std::string &member)
{
	if (IsStdGroup (member)) return "the ship";
	int p = m.PieceOf (member);
	if (p < 0) return member;
	int g = m.pieces[p].group;
	if (g < 0) return member;
	const Group &G = m.groups[g];
	std::string t = G.title;
	if (!G.ship) t[0] = (char)std::tolower ((unsigned char)t[0]);
	if (G.pieces.size () > 1) t += " (" + member + ")";
	return t;
}

// [impl13] parts in words

namespace {
	// [accfixA] (a mirror twin's kit tag is its source's: a mirror image has none of its own - the twin of a side
	// decoupler was no decoupler, the hangar's sequence named it "decoupler2_m" and dropped one booster in a step)
	std::string KitTypeOf (const VesselDef &d, const vdef::Part &p)
	{
		const vdef::Part &s = vdef::DataOf (d, p);
		auto k = s.extra.find ("kit");
		if (k == s.extra.end () || !k->is_object ()) return std::string ();
		return k->value ("type", std::string ());
	}
	std::string KitSym (const VesselDef &d, const vdef::Part &p)
	{
		const vdef::Part &s = vdef::DataOf (d, p);
		auto k = s.extra.find ("kit");
		if (k == s.extra.end () || !k->is_object ()) return std::string ();
		return k->value ("sym", std::string ());
	}
	bool IsDecoupler (const std::string &kind) { return kind == "Decoupler" || kind == "Side decoupler"; }
	std::string Lower (std::string s) { if (!s.empty () && !(s.size () > 1 && std::isupper ((unsigned char)s[1]))) s[0] = (char)std::tolower ((unsigned char)s[0]); return s; } // ([impl16] "RCS" kept)
	std::string Plural (const std::string &kind)
	{
		if (kind.empty ()) return kind;
		if (kind.back () == 's') return kind;
		return kind + "s";
	}
}

std::string PartKind (const VesselDef &d, const std::string &part)
{
	const vdef::Part *p = d.FindPart (part);
	if (!p) return part;
	{ // [r19] (task 6.1) a shape holding a solid motor is a booster, as the kit's solid
		auto k = vdef::DataOf (d, *p).extra.find ("kit");
		if (k != vdef::DataOf (d, *p).extra.end () && k->is_object () && k->contains ("shape") && k->value ("params", json::object ()).contains ("solid")) return "Booster";
	}
	std::string t = KitTypeOf (d, *p);
	if (t.empty ()) return part;
	size_t sl = t.rfind ('/');
	std::string n = sl == std::string::npos ? t : t.substr (sl + 1);
	static const std::pair<const char*, const char*> K[] = {
		{ "solid", "Booster" }, { "decoupler_side", "Side decoupler" }, { "decoupler", "Decoupler" }, { "tank", "Tank" },
		{ "engine_plate", "Engine plate" }, { "pod", "Pod" }, { "parachute", "Parachute" }, { "rcs_block", "RCS block" },
		{ "bottle", "Bottle" }, { "leg", "Leg" }, { "interstage", "Interstage" }, { "fairing", "Fairing" }, { "nose", "Nose cone" },
	};
	for (const auto &k : K) if (n == k.first) return k.second;
	if (n.rfind ("engine", 0) == 0) return "Engine";
	if (n.rfind ("fin", 0) == 0) return "Fin";
	for (char &c : n) if (c == '_') c = ' ';
	if (!n.empty ()) n[0] = (char)std::toupper ((unsigned char)n[0]);
	return n;
}

std::string PartName (const VesselDef &d, const std::string &part)
{
	const vdef::Part *p = d.FindPart (part);
	if (!p) return part;
	std::string kind = PartKind (d, part);
	if (kind == part) return part;
	// the parts of its kind, top to bottom (the design frame's +z is up the ship), then round the axis
	struct K { std::string id; double z, a; };
	std::vector<K> same;
	for (const auto &q : d.parts) {
		if (PartKind (d, q.id) != kind) continue;
		vdef::Placement pl = vdef::PlacementOf (d, q);
		Vec3 c = pl.Apply (vdef::DataOf (d, q).cg.value_or (Vec3{ 0, 0, 0 }));
		double a = std::atan2 (c[0], c[1]); // (clockwise from +y, seen from above)
		if (a < -1e-6) a += 2 * 3.14159265358979;
		same.push_back ({ q.id, c[2], a });
	}
	if (same.size () <= 1) return kind;
	std::stable_sort (same.begin (), same.end (), [](const K &x, const K &y) {
		if (std::fabs (x.z - y.z) > 0.05) return x.z > y.z;
		return x.a < y.a - 1e-6;
	});
	for (size_t i = 0; i < same.size (); i++)
		if (same[i].id == part) return kind + " " + std::to_string (i + 1) + " of " + std::to_string (same.size ());
	return kind;
}

std::vector<std::string> PartsBelow (const VesselDef &d, const std::string &part)
{
	std::vector<std::string> out;
	if (!d.FindPart (part)) return out;
	out.push_back (part);
	for (size_t k = 0; k < out.size (); k++)
		for (const auto &q : d.parts)
			if (q.parent == out[k] && std::find (out.begin (), out.end (), q.id) == out.end ()) out.push_back (q.id);
	return out;
}

std::vector<std::pair<std::string, std::vector<std::string>>> DropPicks (const VesselDef &d)
{
	std::vector<std::pair<std::string, std::vector<std::string>>> out;
	std::set<std::string> done;
	for (const auto &p : d.parts) {
		std::string kind = PartKind (d, p.id);
		if (!IsDecoupler (kind) || p.parent.empty () || done.count (p.id)) continue;
		// (a symmetric set: all of it together)
		std::vector<std::string> set{ p.id };
		std::string sym = KitSym (d, p);
		if (!sym.empty ())
			for (const auto &q : d.parts) if (q.id != p.id && KitSym (d, q) == sym && PartKind (d, q.id) == kind) set.push_back (q.id);
		std::vector<std::string> parts;
		std::set<std::string> held; // (the kinds hanging from them)
		for (const auto &x : set) {
			done.insert (x);
			for (const auto &b : PartsBelow (d, x)) {
				if (std::find (parts.begin (), parts.end (), b) == parts.end ()) parts.push_back (b);
				if (b != x) held.insert (PartKind (d, b));
			}
		}
		std::string words;
		if (set.size () > 1) {
			words = "The " + std::to_string (set.size ()) + " " + Lower (Plural (kind));
			if (held.size () == 1) words += " and their " + Lower (Plural (*held.begin ()));
			else if (!held.empty ()) words += " and all below them";
		} else {
			std::string n = PartName (d, p.id);
			std::string the = n.find (" of ") == std::string::npos ? "the " + Lower (n) : Lower (n);
			words = held.empty () ? n : "Everything below " + the;
		}
		out.push_back ({ words + " (" + std::to_string (parts.size ()) + " part" + (parts.size () > 1 ? "s" : "") + ")", parts });
	}
	return out;
}

std::string StepName (const Model &m, const vs::Step &s)
{
	const VesselDef *d = m.pieces.empty () ? nullptr : m.pieces[0].def;
	for (const auto &e : s.effects) {
		if (e.op == "wait" || e.op == "shutdown" || e.targets.empty ()) continue;
		if (e.op == "jettison") {
			// by the kinds that leave (the decouplers that hold them not named)
			std::vector<std::string> kinds;
			for (const auto &t : e.targets) {
				std::string k = d ? PartKind (*d, t) : t;
				if (IsDecoupler (k)) continue;
				if (std::find (kinds.begin (), kinds.end (), k) == kinds.end ()) kinds.push_back (k);
			}
			if (kinds.empty ()) return e.targets.size () > 1 ? "Drop the decouplers" : "Drop the decoupler";
			auto count = [&](const std::string &k) { int n = 0; for (const auto &t : e.targets) if (d && PartKind (*d, t) == k) n++; return n; };
			std::string out = "Drop the ";
			for (size_t i = 0; i < kinds.size () && i < 3; i++) {
				if (i) out += i + 1 == std::min<size_t> (kinds.size (), 3) ? " and " : ", ";
				out += Lower (count (kinds[i]) > 1 ? Plural (kinds[i]) : kinds[i]);
			}
			if (kinds.size () > 3) out += " ...";
			return out;
		}
		if (e.op == "separate") {
			std::vector<std::string> who;
			for (const auto &t : e.targets) for (const auto &p : m.pieces) if (p.joint == t) who.push_back (NameOf (m, p.id));
			return "Separate " + (who.empty () ? e.targets[0] : who[0]);
		}
		if (e.op == "ignite") return "Fire " + NameOf (m, e.targets[0]);
		if (e.op == "release") return "Release from the stand";
		if (e.op == "action") {
			if (d) for (const auto &a : d->actions) if (a.id == e.targets[0] && !a.label.empty ()) return a.label;
			return "Run " + e.targets[0];
		}
		if (e.op == "stage") return "Next step";
	}
	for (const auto &e : s.effects) if (e.op == "shutdown" && !e.targets.empty ()) return "Shut down " + NameOf (m, e.targets[0]);
	for (const auto &e : s.effects) if (e.op == "wait") return "Wait " + Fmt ("%.1f s", e.seconds);
	return "New step";
}

std::string EffectText (const Model &m, const vs::Effect &e)
{
	auto list = [&](bool names) {
		std::string s;
		for (size_t i = 0; i < e.targets.size (); i++) {
			if (i) s += i + 1 == e.targets.size () ? " and " : ", ";
			s += names ? NameOf (m, e.targets[i]) : e.targets[i];
		}
		return s;
	};
	if (e.op == "ignite") return "Fire " + list (true);
	if (e.op == "shutdown") return "Shut down " + list (true);
	if (e.op == "wait") return "Wait " + Fmt ("%.1f s", e.seconds);
	if (e.op == "separate") {
		std::string s = "Separate " + list (false);
		std::vector<std::string> who;
		for (const auto &t : e.targets) for (const auto &p : m.pieces) if (p.joint == t) who.push_back (NameOf (m, p.id));
		if (!who.empty ()) { s += " ("; for (size_t i = 0; i < who.size (); i++) s += (i ? ", " : "") + who[i]; s += " leaves)"; }
		return s;
	}
	if (e.op == "jettison") { // [impl13] (by kind and count: "Drop 4 boosters and 4 side decouplers")
		const VesselDef *d = m.pieces.empty () ? nullptr : m.pieces[0].def;
		if (!d) return "Jettison " + list (false) + " (debris)";
		std::vector<std::pair<std::string, int>> kinds;
		for (const auto &t : e.targets) {
			std::string k = PartKind (*d, t);
			auto it = std::find_if (kinds.begin (), kinds.end (), [&](const auto &x) { return x.first == k; });
			if (it == kinds.end ()) kinds.push_back ({ k, 1 }); else it->second++;
		}
		if (kinds.empty ()) return std::string ("Drop nothing yet");
		std::string s = "Drop ";
		for (size_t i = 0; i < kinds.size (); i++) {
			if (i) s += i + 1 == kinds.size () ? " and " : ", ";
			s += kinds[i].second > 1 ? std::to_string (kinds[i].second) + " " + Lower (Plural (kinds[i].first)) : (kinds[i].first == e.targets[0] ? kinds[i].first : "the " + Lower (kinds[i].first));
		}
		return s + " (debris)";
	}
	if (e.op == "release") return "Release " + list (false);
	if (e.op == "action") return "Run the action " + list (false);
	if (e.op == "stage") return "Next step";
	return e.op;
}

std::string StepSummary (const Model &m, const vs::Step &s)
{
	std::string out;
	if (!s.autoWhen.empty ()) out = "by itself: " + s.autoWhen;
	std::string fx;
	double wait = 0;
	for (const auto &e : s.effects) {
		if (e.op == "wait") { wait += e.seconds; continue; }
		if (e.op == "shutdown") continue;
		std::string t = EffectText (m, e);
		t[0] = (char)std::tolower ((unsigned char)t[0]);
		if (!fx.empty ()) fx += wait > 0 ? ", then (" + Fmt ("%.1f s", wait) + ") " : ", ";
		wait = 0;
		fx += t;
	}
	if (out.empty ()) return fx;
	return out;
}

json EffectJson (const vs::Effect &e)
{
	json o = json::object ();
	if (e.op == "wait") { o["wait"] = e.seconds; return o; }
	if (e.op == "stage") { o["stage"] = e.targets.empty () ? std::string ("next") : e.targets[0]; return o; }
	if (e.targets.size () == 1) o[e.op] = e.targets[0];
	else o[e.op] = e.targets;
	if (e.push >= 0) o["push"] = e.push;
	if (e.spin >= 0) o["spin"] = e.spin;
	return o;
}

json StepJson (const vs::Step &s, const json &extra)
{
	json o = extra.is_object () ? extra : json::object ();
	o["id"] = s.id;
	if (!s.label.empty ()) o["label"] = s.label; else o.erase ("label");
	if (!s.autoWhen.empty ()) o["auto"] = s.autoWhen; else o.erase ("auto");
	if (!s.enabledWhen.empty ()) o["enabledWhen"] = s.enabledWhen; else o.erase ("enabledWhen");
	json d = json::array ();
	for (const auto &e : s.effects) d.push_back (EffectJson (e));
	o["do"] = d;
	return o;
}

std::string Describe (const Model &m)
{
	std::string s;
	char b[512];
	for (const auto &g : m.groups) {
		s += "group " + g.title + ":";
		for (int p : g.pieces) s += " " + m.pieces[p].id + "(" + m.pieces[p].cls + ")";
		s += "\n";
	}
	for (const auto &p : m.pieces) {
		snprintf (b, sizeof(b), "piece %s class %s joint %s parent %s %s at %.3f %.3f %.3f\n", p.id.c_str (), p.cls.c_str (),
			p.joint.empty () ? "-" : p.joint.c_str (), p.parent > 0 ? m.pieces[p.parent].id.c_str () : p.id == "ship" ? "-" : "ship",
			p.axial ? "axial" : "side", p.T.t[0], p.T.t[1], p.T.t[2]);
		s += b;
	}
	for (const auto &j : m.stack.joints) {
		snprintf (b, sizeof(b), "joint %s %s:%s %s:%s push %.3f spin %.3f\n", j.id.c_str (), j.a.member.c_str (), j.a.dock.c_str (),
			j.b.member.c_str (), j.b.dock.c_str (), j.push, j.spin);
		s += b;
	}
	for (const auto &st : m.steps) {
		s += "step " + st.id + " \"" + st.label + "\" auto \"" + st.autoWhen + "\" enabled \"" + st.enabledWhen + "\":";
		for (const auto &e : st.effects) s += " " + EffectJson (e).dump ();
		s += "\n";
	}
	return s;
}

std::vector<StageCheck> Checks (const Model &m)
{
	std::vector<StageCheck> out;
	for (const auto &p : m.problems) out.push_back ({ 1, p, "stack" });
	// [impl16] the decouplers of a ship of one vessel: why one does not split it
	if (!m.Staged () && !m.pieces.empty () && m.pieces[0].def)
		for (const Split &s : DecouplerProblems (*m.pieces[0].def)) out.push_back ({ 1, s.text, "parts/" + s.part, s.fix });
	if (!m.Staged () && !m.pieces.empty () && m.pieces[0].def) { // [impl18] upper engines firing while covered, drops out of order, the RCS
		const VesselDef &d = *m.pieces[0].def;
		for (const CoveredEngine &c : CoveredEngines (d)) out.push_back ({ 1, c.text, "parts/" + c.e.engine, "fire-engines" });
		std::string order = DropStepsOutOfOrder (d);
		if (!order.empty ()) {
			order[0] = (char)std::toupper ((unsigned char)order[0]);
			out.push_back ({ 1, order + ". Fix it puts the drop steps in that order.", "sequence", "order-steps" });
		}
		Rcs r = RcsEndurance (d);
		if (r.has) out.push_back ({ r.upperNone ? 1 : 2, r.text + ".", "groups/rcs" });
	}
	if (!m.Staged () && !m.pieces.empty () && m.pieces[0].def) { // [impl16] the parachute's opening, against the parts it shakes
		Chute c = ChuteOpening (*m.pieces[0].def);
		if (!c.text.empty ()) out.push_back ({ 1, c.text, "parts/" + c.weak[0] });
	}
	for (size_t k = 0; k < m.steps.size (); k++) // [impl16] (a jettison nothing is picked for yet)
		for (const auto &e : m.steps[k].effects)
			if (e.op == "jettison" && e.targets.empty ())
				out.push_back ({ 1, "Step " + std::to_string (k + 1) + " (" + (m.steps[k].label.empty () ? m.steps[k].id : m.steps[k].label)
					+ ") drops nothing yet: pick what it drops in Stages", "sequence" });
	if (!m.Staged () && m.steps.empty ()) return out;
	const Burn &B = m.burn;
	if (!B.phases.empty () && B.twrLiftoff < 1.0)
		out.push_back ({ 1, "At lift-off the thrust is " + Fmt ("%.2f", B.twrLiftoff) + " of the weight: it cannot leave the pad", "sequence" });
	for (size_t g = 0; g < m.groups.size (); g++) {
		const Group &G = m.groups[g];
		if (G.burns && !G.seaLevel && G.twr < 0.3)
			out.push_back ({ 2, G.title + " lights with TWR " + Fmt ("%.2f", G.twr), "stack" });
		if (!G.ship && G.leaves < 0 && !m.steps.empty ())
			out.push_back ({ 2, G.title + " is never separated by the sequence", "stack" });
	}
	for (const auto &n : B.notes) out.push_back ({ 1, n, "sequence" });
	if (m.Staged () && m.steps.empty ()) out.push_back ({ 1, "The ship has stages but no sequence: write one in Stages", "sequence" });
	return out;
}

// =======================================================================
// [impl16] The steps written from the decouplers

bool IsCommandKind (const std::string &kind) { return kind == "Pod" || kind == "Probe" || kind == "Cabin"; }

namespace {
	std::string CommandPart (const VesselDef &d)
	{
		for (const auto &p : d.parts) if (IsCommandKind (PartKind (d, p.id))) return p.id;
		return std::string ();
	}
	// a part's height (its cg along the design frame's z)
	double Height (const VesselDef &d, const std::string &id)
	{
		const vdef::Part *p = d.FindPart (id);
		if (!p) return 0;
		return vdef::PlacementOf (d, *p).Apply (vdef::DataOf (d, *p).cg.value_or (Vec3{ 0, 0, 0 }))[2];
	}
	bool Has (const std::vector<std::string> &l, const std::string &s) { return std::find (l.begin (), l.end (), s) != l.end (); }
	// [impl18] the decouplers that leave in a step of their own: each step's own decoupler (of those it
	// drops, the one with the most below it: a stage's step lists the decouplers further down too, which
	// leave only with it) and its symmetric set
	std::set<std::string> Dropped (const VesselDef &d)
	{
		std::set<std::string> out;
		vs::Stack st;
		std::vector<vs::Step> steps;
		vs::Read (d, st, steps, nullptr);
		for (const auto &s : steps)
			for (const auto &e : s.effects) {
				if (e.op != "jettison") continue;
				std::string dec;
				size_t most = 0;
				for (const auto &t : e.targets) {
					if (!IsDecoupler (PartKind (d, t))) continue;
					size_t n = PartsBelow (d, t).size ();
					if (n > most) most = n, dec = t;
				}
				if (dec.empty ()) continue;
				out.insert (dec);
				const vdef::Part *p = d.FindPart (dec);
				std::string sym = p ? KitSym (d, *p) : std::string ();
				if (!sym.empty ())
					for (const auto &t : e.targets) { const vdef::Part *q = d.FindPart (t); if (q && KitSym (d, *q) == sym) out.insert (t); }
			}
		return out;
	}
	json ReleaseJson (const std::string &id = "release")
	{
		return json{ { "id", id }, { "label", "Release from the stand" }, { "do", json{ { "release", "stand" } } } };
	}
	json DropJson (const VesselDef &d, const std::string &id, const std::vector<std::string> &parts)
	{
		Model m;
		Piece p;
		p.def = &d;
		m.pieces.push_back (p);
		vs::Step s;
		vs::Effect e;
		e.op = "jettison", e.targets = parts;
		s.effects.push_back (e);
		return json{ { "id", id }, { "label", StepName (m, s) }, { "do", json{ { "jettison", parts } } } };
	}
	bool ReleaseOnly (const json &q)
	{
		if (!q.is_array () || q.size () != 1 || !q[0].is_object ()) return false;
		json dd = q[0].value ("do", json ());
		if (dd.is_array () && dd.size () == 1) dd = dd[0];
		return dd.is_object () && dd.size () == 1 && dd.value ("release", json ()) == json ("stand");
	}
}

std::vector<std::pair<std::string, std::vector<std::string>>> DropOrder (const VesselDef &d)
{
	std::string cmd = CommandPart (d);
	struct P { std::pair<std::string, std::vector<std::string>> pick; bool side; double z; int depth; };
	std::vector<P> v;
	for (auto &pk : DropPicks (d)) {
		if (pk.second.empty ()) continue;
		const std::string &dec = pk.second[0];
		std::string kind = PartKind (d, dec);
		// (it splits the ship: something hangs from a decoupler of it, and the command part stays)
		const vdef::Part *dp = d.FindPart (dec);
		std::string sym = dp ? KitSym (d, *dp) : std::string ();
		bool holds = false;
		for (const auto &q : d.parts)
			if ((q.id == dec || (!sym.empty () && KitSym (d, q) == sym)) && PartKind (d, q.id) == kind && PartsBelow (d, q.id).size () >= 2) holds = true;
		if (!holds || (!cmd.empty () && Has (pk.second, cmd))) continue;
		// [impl18] (the height of its own decoupler: the pick lists every decoupler below it too, and the
		// lowest of those put the pod's separation first)
		double z = Height (d, dec);
		v.push_back ({ pk, kind == "Side decoupler", z, 0 });
	}
	// [accfixA] (M7) a side set hanging below another side set (boosters on side decouplers on the external tank, the
	// tank on a side decoupler) leaves before it: by height alone the tank's decoupler, lower on the orbiter, went first
	// and took the boosters with it. depth: how many other side sets it hangs below
	for (P &a : v)
		if (a.side) for (const P &b : v) if (&b != &a && b.side && Has (b.pick.second, a.pick.second[0])) a.depth++;
	std::stable_sort (v.begin (), v.end (), [](const P &a, const P &b) {
		if (a.side != b.side) return a.side;  // (boosters first)
		if (a.depth != b.depth) return a.depth > b.depth; // ([accfixA] the outer side sets before what they hang on)
		return a.z < b.z;                     // (then from the bottom up)
	});
	std::vector<std::pair<std::string, std::vector<std::string>>> out;
	for (auto &x : v) out.push_back (x.pick);
	return out;
}

namespace { // [impl18] (below)
	void AddFire (json &st, const std::vector<std::string> &engines);
	json DoList (const json &st);
	std::vector<std::pair<int, int>> DropRanks (const VesselDef &d);
	// a drop step for a pick, with the fires of the engines over it (a stack decoupler's)
	json DropStep (const VesselDef &d, const std::string &id, const std::vector<std::string> &pick, const std::vector<UpperEngine> &upper)
	{
		json st = DropJson (d, id, pick);
		std::vector<std::string> fire;
		for (const auto &u : upper) if (!pick.empty () && pick[0] == u.decoupler && !Has (fire, u.engine)) fire.push_back (u.engine);
		if (!fire.empty ()) AddFire (st, fire);
		return st;
	}
	// a drop step put where DropOrder has its pick: before the first step dropping a decoupler that leaves after it
	void InsertDrop (VesselDef &d, json st, const std::string &dec)
	{
		json &q = d.extra["sequence"];
		if (!q.is_array ()) q = json::array ();
		auto order = DropOrder (d);
		int mine = -1;
		for (size_t r = 0; r < order.size (); r++) if (Has (order[r].second, dec)) { mine = (int)r; break; }
		size_t at = q.size ();
		if (mine >= 0)
			for (const auto &x : DropRanks (d)) if (x.second > mine) { at = (size_t)x.first; break; }
		q.insert (q.begin () + at, st);
	}
	// [impl18] a sequence as what its steps do: "do" a list, each effect's targets a list
	json Canon (const json &q)
	{
		if (!q.is_array ()) return q;
		json out = json::array ();
		for (const auto &st : q) {
			if (!st.is_object ()) { out.push_back (st); continue; }
			json c = st;
			json dd = DoList (st);
			for (auto &e : dd) {
				if (!e.is_object ()) continue;
				for (auto it = e.begin (); it != e.end (); ++it)
					if (it.key () != "wait" && it.key () != "push" && it.key () != "spin" && it.value ().is_string ()) it.value () = json::array ({ it.value () });
			}
			c["do"] = dd;
			out.push_back (c);
		}
		return out;
	}
}

json DecouplerSequence (const VesselDef &d)
{
	json q = json::array ();
	auto order = DropOrder (d);
	if (order.empty ()) return q;
	q.push_back (ReleaseJson ());
	auto upper = UpperEngines (d);
	int k = 1;
	for (const auto &pk : order) q.push_back (DropStep (d, "drop" + std::to_string (k++), pk.second, upper));
	return q;
}

bool UpdateDecouplerSequence (const VesselDef &before, VesselDef &after)
{
	auto seqOf = [](const VesselDef &d) { auto it = d.extra.find ("sequence"); return it == d.extra.end () ? json () : *it; };
	json was = seqOf (before), now = seqOf (after);
	if (was != now) return false; // (the edit changed the sequence itself: the author's)
	if (after.extra.contains ("stack")) return false; // (a ship with stack members: its own sequence)
	bool own = was.is_null () || (was.is_array () && was.empty ()) || ReleaseOnly (was) || Canon (was) == Canon (DecouplerSequence (before));
	if (!own) {
		// [impl18] the author's own sequence: a decoupler that splits the ship only since this edit gets its step
		if (!was.is_array ()) return false;
		std::set<std::string> had;
		for (const auto &pk : DropOrder (before)) if (!pk.second.empty ()) had.insert (pk.second[0]);
		auto upper = UpperEngines (after);
		std::set<std::string> ids;
		for (const json &st : was) if (st.is_object ()) ids.insert (st.value ("id", std::string ()));
		int n = 0;
		for (const auto &pk : DropOrder (after)) {
			if (pk.second.empty () || had.count (pk.second[0]) || Dropped (after).count (pk.second[0])) continue;
			std::string id = "drop";
			for (int k = (int)ids.size (); ids.count (id); k++) id = "drop" + std::to_string (k);
			ids.insert (id);
			InsertDrop (after, DropStep (after, id, pk.second, upper), pk.second[0]);
			n++;
		}
		return n > 0;
	}
	json q = DecouplerSequence (after);
	if (q.empty ()) {
		// (no decoupler left: a release step stays, if there was one)
		if (was.is_array () && !was.empty () && !ReleaseOnly (was)) { after.extra["sequence"] = json::array ({ ReleaseJson () }); return true; }
		return false;
	}
	if (q == now) return false;
	after.extra["sequence"] = q;
	return true;
}

int ReleaseStep (const VesselDef &d)
{
	auto it = d.extra.find ("sequence");
	if (it == d.extra.end () || !it->is_array ()) return -1;
	for (size_t i = 0; i < it->size (); i++) {
		const json &st = (*it)[i];
		if (!st.is_object ()) continue;
		json dd = st.value ("do", json ());
		if (dd.is_object ()) dd = json::array ({ dd });
		if (!dd.is_array ()) continue;
		for (const json &e : dd) {
			if (!e.is_object () || !e.contains ("release")) continue;
			const json &r = e["release"];
			if (r == json ("stand")) return (int)i;
			if (r.is_array ()) for (const json &t : r) if (t == json ("stand")) return (int)i;
		}
	}
	return -1;
}

int AddMissingDropSteps (VesselDef &d)
{
	json &q = d.extra["sequence"];
	if (!q.is_array ()) q = json::array ();
	std::set<std::string> ids;
	for (const json &st : q) if (st.is_object ()) ids.insert (st.value ("id", std::string ()));
	auto fresh = [&](const std::string &base) {
		std::string id = base;
		for (int k = 2; ids.count (id); k++) id = base + std::to_string (k);
		ids.insert (id);
		return id;
	};
	int n = 0;
	if (ReleaseStep (d) < 0) { q.insert (q.begin (), ReleaseJson (fresh ("release"))); n++; }
	std::set<std::string> gone = Dropped (d);
	auto upper = UpperEngines (d);
	for (const auto &pk : DropOrder (d)) {
		bool named = !pk.second.empty () && gone.count (pk.second[0]); // [impl18] (its own decoupler, not one below it)
		if (named) continue;
		// [impl18] put where it leaves (bottom up, side sets first), with the fires of the engines over it
		InsertDrop (d, DropStep (d, fresh ("drop" + std::to_string (d.extra["sequence"].size ())), pk.second, upper), pk.second[0]);
		n++;
	}
	return n;
}

std::vector<Split> DecouplerProblems (const VesselDef &d)
{
	std::vector<Split> out;
	std::string cmd = CommandPart (d);
	std::string cmdKind = cmd.empty () ? std::string () : Lower (PartKind (d, cmd));
	std::set<std::string> gone = Dropped (d);
	bool sequence = d.extra.contains ("sequence") && d.extra["sequence"].is_array ();
	std::set<std::string> done;
	for (const auto &p : d.parts) {
		std::string kind = PartKind (d, p.id);
		if (!IsDecoupler (kind) || done.count (p.id)) continue;
		// (a symmetric set: said once for all of it)
		std::vector<std::string> set{ p.id };
		std::string sym = KitSym (d, p);
		if (!sym.empty ())
			for (const auto &q : d.parts) if (q.id != p.id && KitSym (d, q) == sym && PartKind (d, q.id) == kind) set.push_back (q.id);
		for (const auto &x : set) done.insert (x);
		std::string who = set.size () > 1 ? "The " + std::to_string (set.size ()) + " " + Lower (Plural (kind)) : PartName (d, p.id);
		std::string verb = set.size () > 1 ? " do" : " does";
		std::string head = who + verb + " not split the ship: ";
		if (p.parent.empty ()) {
			out.push_back ({ p.id, head + "it is the ship's first part, so nothing can leave from it." + (cmd.empty () ? std::string () : " Fix it makes the " + cmdKind + " the first part."), cmd.empty () ? "" : "reroot" });
			continue;
		}
		int empty = 0;
		bool withCmd = false;
		for (const auto &x : set) {
			std::vector<std::string> below = PartsBelow (d, x);
			if (below.size () < 2) empty++;
			if (!cmd.empty () && Has (below, cmd)) withCmd = true;
		}
		if (empty > 0) {
			std::string t = head + (set.size () > 1 && empty < (int)set.size () ? std::to_string (empty) + " of them hold" : std::string (set.size () > 1 ? "they hold" : "it holds"))
				+ " nothing. " + (kind == "Side decoupler" ? "Put a booster on its outer node (pick the booster, then click the node on the decoupler)"
					: "Put the stage that should leave under it");
			// (a booster fixed to the tank beside it, not to the decoupler: it never leaves)
			const vdef::Part *host = d.FindPart (p.parent);
			for (const auto &q : d.parts)
				if (host && q.parent == host->id && PartKind (d, q.id) == "Booster") { t += "; " + Lower (PartName (d, q.id)) + " is fixed to the " + Lower (PartKind (d, host->id)) + " itself, so it stays on"; break; }
			out.push_back ({ p.id, t + ".", "" });
			continue;
		}
		if (withCmd) {
			std::string root;
			for (const auto &q : d.parts) if (q.parent.empty ()) root = q.id;
			out.push_back ({ p.id, head + "the " + cmdKind + " is on the side that would leave, because the ship is built up from the "
				+ Lower (PartKind (d, root)) + " (its first part). Fix it makes the " + cmdKind + " the first part.", "reroot" });
			continue;
		}
		bool named = false;
		for (const auto &x : set) if (gone.count (x)) named = true;
		if (!named)
			out.push_back ({ p.id, std::string (set.size () > 1 ? who + " leave" : who + " leaves") + " in no step: Space never drops "
				+ (set.size () > 1 ? "them" : "it") + (sequence ? "." : " (the ship has no sequence).") + " Fix it writes the steps from the decouplers.", "write-steps" });
	}
	// boosters fixed straight to a tank (not on a side decoupler) never leave
	std::vector<std::string> stuck;
	for (const auto &p : d.parts) {
		if (PartKind (d, p.id) != "Booster" || p.parent.empty ()) continue;
		bool onDec = false;
		for (std::string a = p.parent; !a.empty (); ) {
			if (IsDecoupler (PartKind (d, a))) { onDec = true; break; }
			const vdef::Part *q = d.FindPart (a);
			a = q ? q->parent : std::string ();
		}
		if (!onDec) stuck.push_back (p.id);
	}
	if (!stuck.empty ()) {
		std::string host = PartKind (d, d.FindPart (stuck[0])->parent);
		std::string t = stuck.size () > 1 ? "The " + std::to_string (stuck.size ()) + " boosters are" : PartName (d, stuck[0]) + " is";
		out.push_back ({ stuck[0], t + " fixed to the " + Lower (host) + ", not to a side decoupler: they stay on the ship when empty. "
			"Put side decouplers on the " + Lower (host) + " first, then the boosters on their outer nodes.", "" });
	}
	return out;
}

// [impl16] The parachute's opening on paper
Chute ChuteOpening (const VesselDef &d)
{
	Chute c;
	double K = 0;
	std::string channel;
	for (const auto &e : d.aero.dragElements)
		if (e.id.size () > 6 && e.id.compare (e.id.size () - 6, 6, "_chute") == 0) { K += e.factor; channel = e.channel; }
	if (K <= 0) return c;
	c.has = true;
	// its arming (the chute's action): 180 m/s, 5 km by default
	c.speed = 180, c.alt = 5000;
	for (const auto &a : d.actions)
		if (a.event == "CHUTE") {
			auto arm = a.extra.find ("arm");
			if (arm != a.extra.end () && arm->is_object ()) c.speed = arm->value ("speed", c.speed), c.alt = arm->value ("alt", c.alt);
		}
	// what comes down: the parts no step drops, their attitude store
	Model m = Build (d, {});
	std::set<std::string> gone;
	for (const auto &dr : m.drops) gone.insert (dr.parts.begin (), dr.parts.end ());
	for (const auto &p : d.parts) if (!gone.count (p.id)) c.mass += vdef::DataOf (d, p).mass;
	for (const auto &t : d.tanks) {
		auto fr = t.extra.find ("from");
		bool rcs = t.id == "rcs" || t.id.find ("_rcs") != std::string::npos || t.id.rfind ("attitude", 0) == 0;
		bool kept = fr != t.extra.end ();
		if (kept && fr->is_array ()) for (const auto &x : *fr) if (x.is_string () && gone.count (x.get<std::string> ())) kept = false;
		if (rcs && kept) c.mass += t.capacity;
	}
	if (c.mass <= 0) return c;
	// the deploy as the channel makes it (a reefed expression: evaluated at the deploy's value)
	vdef::Expr x;
	std::string err;
	bool expr = !channel.empty () && x.Parse (channel, err) && !x.Empty ();
	auto area = [&](double s) {
		if (!expr) return s;
		return x.Eval ([&](int) { return s; });
	};
	double T = 8.0; // [s] the deploy animation's (the kit parachute's)
	for (const auto &an : d.animations) if (channel.find ("anim:" + an.id) != std::string::npos && an.duration && *an.duration > 0) T = *an.duration;
	double rho = 1.225 * std::exp (-c.alt / 8500.0), v = c.speed, g0 = 9.80665;
	for (double t = 0; t < 3 * T; t += 0.002) {
		double a = 0.5 * rho * v * v * K * std::max (0.0, area (std::min (1.0, t / T))) / c.mass;
		c.peakG = std::max (c.peakG, a / g0);
		v -= (a - g0) * 0.002;
		if (v < 0) break;
	}
	// the parts rated below twice that
	std::map<std::string, int> kinds;
	for (const auto &p : d.parts) {
		if (gone.count (p.id) || p.parent.empty ()) continue;
		const vdef::Part &pd = vdef::DataOf (d, p);
		if (pd.structure.strength) continue; // (a joint given its own strength: the chute's riser)
		double rated = pd.structure.loadFactor.value_or (6.0) * 1.5;
		if (rated >= 2 * c.peakG) continue;
		c.weak.push_back (p.id);
		kinds[PartKind (d, p.id)]++;
		c.weakRated = c.weakRated > 0 ? std::min (c.weakRated, rated) : rated;
	}
	if (!c.weak.empty ()) {
		std::string who;
		size_t i = 0;
		for (const auto &k : kinds) {
			who += (i ? (i + 1 == kinds.size () ? " and " : ", ") : "") + (k.second > 1 ? std::to_string (k.second) + " " + Lower (Plural (k.first)) : "the " + Lower (k.first));
			i++;
		}
		c.text = "The parachute opens at about " + Fmt ("%.1f g", c.peakG) + " (from " + Fmt ("%.0f m/s", c.speed) + " at " + Fmt ("%.1f km", c.alt / 1000)
			+ "); " + who + " " + (c.weak.size () > 1 ? "are" : "is") + " rated for " + Fmt ("%.0f g", c.weakRated)
			+ ", and the swing under the canopy can double the load: they may break off";
	}
	return c;
}

// =======================================================================
// [impl18] Upper-stage engines, the drop steps' order, the RCS's endurance

namespace {
	std::string PartOfThruster (const vdef::Thruster &t)
	{
		if (!t.part.empty ()) return t.part;
		auto f = t.extra.find ("from");
		return f != t.extra.end () && f->is_string () ? f->get<std::string> () : std::string ();
	}
	// a part's engines: its thrusters in main, hover or retro
	std::vector<std::string> EngineThrusters (const VesselDef &d, const std::string &part)
	{
		std::vector<std::string> out;
		for (const auto &t : d.thrusters)
			if (PartOfThruster (t) == part && (Has (d.groups.main, t.id) || Has (d.groups.hover, t.id) || Has (d.groups.retro, t.id)))
				out.push_back (t.id);
		return out;
	}
	bool HollowPart (const VesselDef &d, const vdef::Part &p)
	{
		const vdef::Part &x = vdef::DataOf (d, p);
		auto k = x.extra.find ("kit");
		return k != x.extra.end () && k->is_object () && k->value ("hollow", false);
	}
	// the parts reachable from a part without crossing a decoupler (its stage)
	std::set<std::string> StageOf (const VesselDef &d, const std::string &part)
	{
		std::map<std::string, std::vector<std::string>> nbr;
		for (const auto &p : d.parts) if (!p.parent.empty ()) nbr[p.id].push_back (p.parent), nbr[p.parent].push_back (p.id);
		std::set<std::string> isl{ part };
		std::vector<std::string> q{ part };
		for (size_t i = 0; i < q.size (); i++)
			for (const auto &n : nbr[q[i]])
				if (!isl.count (n) && !IsDecoupler (PartKind (d, n))) isl.insert (n), q.push_back (n);
		return isl;
	}
	// a step's effects as a list (the editor writes {"do": {...}} and [{...}] alike)
	json DoList (const json &st)
	{
		json dd = st.is_object () ? st.value ("do", json ()) : json ();
		if (dd.is_object ()) return json::array ({ dd });
		return dd.is_array () ? dd : json::array ();
	}
	std::vector<std::string> TargetsOf (const json &e, const char *op)
	{
		std::vector<std::string> out;
		auto it = e.find (op);
		if (it == e.end ()) return out;
		if (it->is_string ()) out.push_back (it->get<std::string> ());
		else if (it->is_array ()) for (const auto &x : *it) if (x.is_string ()) out.push_back (x.get<std::string> ());
		return out;
	}
	std::string StepWords (const json &st, int k)
	{
		std::string l = st.is_object () ? st.value ("label", std::string ()) : std::string ();
		if (l.empty () && st.is_object ()) l = st.value ("id", std::string ());
		return "step " + std::to_string (k + 1) + (l.empty () ? std::string () : " (\"" + l + "\")");
	}
	// a step that fires engines ({"wait": 1}, then {"ignite": [...]})
	void AddFire (json &st, const std::vector<std::string> &engines)
	{
		json dd = DoList (st);
		for (auto &e : dd)
			if (e.is_object () && e.contains ("ignite")) {
				std::vector<std::string> t = TargetsOf (e, "ignite");
				for (const auto &x : engines) if (!Has (t, x)) t.push_back (x);
				e["ignite"] = t;
				st["do"] = dd;
				return;
			}
		dd.push_back (json{ { "wait", 1 } });
		dd.push_back (json{ { "ignite", engines } });
		st["do"] = dd;
	}
}

std::vector<UpperEngine> UpperEngines (const VesselDef &d)
{
	std::vector<UpperEngine> out;
	std::string cmd = CommandPart (d);
	for (const auto &p : d.parts) {
		if (EngineThrusters (d, p.id).empty ()) continue;
		std::set<std::string> stage = StageOf (d, p.id);
		for (const auto &c : d.parts) {
			// (a stack decoupler hanging from its stage, with something under it, the command part not among it)
			if (PartKind (d, c.id) != "Decoupler" || c.parent.empty () || !stage.count (c.parent)) continue;
			std::vector<std::string> below = PartsBelow (d, c.id);
			if (below.size () < 2 || (!cmd.empty () && Has (below, cmd))) continue;
			UpperEngine u;
			u.engine = p.id, u.decoupler = c.id;
			// in front of its nozzle: the adapter sharing its node (it is inside it), else what hangs under the decoupler
			if (!p.parent.empty () && !p.attachNode.empty ())
				for (const auto &a : d.parts)
					if (a.id != p.id && a.parent == p.parent && a.attachNode == p.attachNode && HollowPart (d, a)) { u.cover = a.id; u.inAdapter = true; break; }
			if (u.cover.empty ()) u.cover = below[1];
			out.push_back (u);
			break;
		}
	}
	return out;
}

int StepDropping (const VesselDef &d, const std::string &part)
{
	auto it = d.extra.find ("sequence");
	if (it == d.extra.end () || !it->is_array ()) return -1;
	for (size_t k = 0; k < it->size (); k++)
		for (const auto &e : DoList ((*it)[k]))
			for (const auto &t : TargetsOf (e, "jettison"))
				if (Has (PartsBelow (d, t), part)) return (int)k;
	return -1;
}

int StepFiring (const VesselDef &d, const std::string &part)
{
	auto it = d.extra.find ("sequence");
	if (it == d.extra.end () || !it->is_array ()) return -1;
	std::vector<std::string> names = EngineThrusters (d, part);
	names.push_back (part);
	for (size_t k = 0; k < it->size (); k++)
		for (const auto &e : DoList ((*it)[k]))
			for (const auto &t : TargetsOf (e, "ignite"))
				if (Has (names, t)) return (int)k;
	return -1;
}

std::vector<CoveredEngine> CoveredEngines (const VesselDef &d)
{
	std::vector<CoveredEngine> out;
	auto it = d.extra.find ("sequence");
	for (const UpperEngine &u : UpperEngines (d)) {
		CoveredEngine c;
		c.e = u;
		c.fires = StepFiring (d, u.engine);
		c.drops = StepDropping (d, u.decoupler);
		if (c.fires >= 0 && c.drops >= 0 && c.fires >= c.drops) continue; // (lit when the stage below leaves)
		std::string n = PartName (d, u.engine);
		std::string where = u.inAdapter ? "inside the " + Lower (PartName (d, u.cover))
			: "with the " + Lower (PartName (d, u.cover)) + " in front of its nozzle";
		std::string dropWords = c.drops >= 0 ? StepWords ((*it)[c.drops], c.drops) : std::string ();
		if (c.fires < 0)
			c.text = n + " fires from lift-off " + where + ": no step lights it, so it burns its stage's propellant into the stage below."
				+ " Fix it lights it in the step that drops the stage below" + (c.drops >= 0 ? ", " + dropWords : std::string ()) + ".";
		else
			c.text = n + " is lit in " + StepWords ((*it)[c.fires], c.fires) + ", " + (c.drops >= 0 ? "before " + dropWords + " drops the stage below it" : "and no step drops the stage below it")
				+ ": it fires " + where + ". Fix it lights it in the step that drops the stage below.";
		out.push_back (c);
	}
	return out;
}

int FireUpperEngines (VesselDef &d)
{
	int n = 0;
	for (const CoveredEngine &c : CoveredEngines (d)) {
		if (StepDropping (d, c.e.decoupler) < 0) AddMissingDropSteps (d);
		int k = StepDropping (d, c.e.decoupler);
		if (k < 0) continue;
		json &q = d.extra["sequence"];
		std::vector<std::string> names = EngineThrusters (d, c.e.engine);
		names.push_back (c.e.engine);
		for (size_t i = 0; i < q.size (); i++) { // (its earlier fires taken out)
			if ((int)i == k || !q[i].is_object ()) continue;
			json dd = DoList (q[i]), kept = json::array ();
			bool ch = false;
			for (const auto &e : dd) {
				if (!e.is_object () || !e.contains ("ignite")) { kept.push_back (e); continue; }
				std::vector<std::string> t = TargetsOf (e, "ignite"), left;
				for (const auto &x : t) if (!Has (names, x)) left.push_back (x);
				if (left.size () != t.size ()) ch = true;
				if (!left.empty ()) { json e2 = e; e2["ignite"] = left; kept.push_back (e2); }
			}
			if (ch) q[i]["do"] = kept;
		}
		AddFire (q[k], { c.e.engine });
		n++;
	}
	return n;
}

namespace {
	// the drop steps: (step index, its rank in DropOrder) for each step that drops a decoupler
	std::vector<std::pair<int, int>> DropRanks (const VesselDef &d)
	{
		std::vector<std::pair<int, int>> out;
		auto it = d.extra.find ("sequence");
		if (it == d.extra.end () || !it->is_array ()) return out;
		auto order = DropOrder (d);
		for (size_t k = 0; k < it->size (); k++) {
			// (the step's decoupler: the one with the most below it - a stage's drop lists the decouplers
			// further down too)
			std::string dec;
			size_t most = 0;
			for (const auto &e : DoList ((*it)[k]))
				for (const auto &t : TargetsOf (e, "jettison")) {
					if (!IsDecoupler (PartKind (d, t))) continue;
					size_t n = PartsBelow (d, t).size ();
					if (n > most) most = n, dec = t;
				}
			if (dec.empty ()) continue;
			for (size_t r = 0; r < order.size (); r++)
				if (!order[r].second.empty () && IsDecoupler (PartKind (d, order[r].second[0])) && (order[r].second[0] == dec
					|| (PartKind (d, order[r].second[0]) == "Side decoupler" && Has (order[r].second, dec)))) { out.push_back ({ (int)k, (int)r }); break; }
		}
		return out;
	}
}

std::string DropStepsOutOfOrder (const VesselDef &d)
{
	auto r = DropRanks (d);
	if (r.size () < 2) return std::string (); // (no sequence, or one drop: nothing out of order)
	const json &q = d.extra.at ("sequence");
	for (size_t i = 1; i < r.size (); i++)
		if (r[i].second < r[i - 1].second) {
			// (what the earlier step takes with it)
			return StepWords (q[r[i - 1].first], r[i - 1].first) + " drops its decoupler before " + StepWords (q[r[i].first], r[i].first)
				+ ", which is lower on the ship: the stages leave from the bottom up (side boosters first, the "
				+ (CommandPart (d).empty () ? std::string ("top stage") : Lower (PartKind (d, CommandPart (d))) + "'s") + " last)";
		}
	return std::string ();
}

bool OrderDropSteps (VesselDef &d)
{
	auto r = DropRanks (d);
	if (r.size () < 2) return false;
	auto sorted = r;
	std::stable_sort (sorted.begin (), sorted.end (), [](const auto &a, const auto &b) { return a.second < b.second; });
	if (sorted == r) return false;
	json &q = d.extra["sequence"];
	json was = q;
	for (size_t i = 0; i < r.size (); i++) q[r[i].first] = was[sorted[i].first];
	return true;
}

Rcs RcsEndurance (const VesselDef &d)
{
	Rcs out;
	std::set<std::string> big (d.groups.main.begin (), d.groups.main.end ());
	big.insert (d.groups.hover.begin (), d.groups.hover.end ());
	big.insert (d.groups.retro.begin (), d.groups.retro.end ());
	std::set<std::string> jets;
	for (const auto &g : d.groups.rcs) for (const auto &id : g.second) if (!big.count (id)) jets.insert (id);
	if (jets.empty ()) return out;
	// the stores the jets draw on (their tank, then their feed)
	auto storesOf = [&](const std::set<std::string> &gone) {
		std::vector<std::string> st;
		for (const auto &id : jets) {
			const vdef::Thruster *t = d.FindThruster (id);
			if (!t || gone.count (PartOfThruster (*t))) continue;
			std::vector<std::string> f;
			if (!t->tank.empty ()) f.push_back (t->tank);
			auto fd = t->extra.find ("feed");
			if (fd != t->extra.end () && fd->is_array ()) for (const auto &x : *fd) if (x.is_string ()) f.push_back (x.get<std::string> ());
			for (const auto &x : f) {
				const vdef::Tank *k = d.FindTank (x);
				if (!k || Has (st, x)) continue;
				bool lost = false;
				auto fr = k->extra.find ("from");
				if (fr != k->extra.end () && fr->is_array () && !fr->empty ()) {
					lost = true;
					for (const auto &p : *fr) if (p.is_string () && !gone.count (p.get<std::string> ())) lost = false;
				}
				if (!lost) st.push_back (x);
			}
		}
		return st;
	};
	std::vector<std::string> st = storesOf ({});
	for (const auto &x : st) out.kg += d.FindTank (x)->capacity;
	auto pitch = d.groups.rcs.find ("pitchup");
	if (pitch != d.groups.rcs.end ())
		for (const auto &id : pitch->second) {
			const vdef::Thruster *t = d.FindThruster (id);
			if (t && t->isp > 0) out.flow += t->thrust / t->isp;
		}
	if (out.kg <= 0 || out.flow <= 0) return out;
	out.has = true;
	out.seconds = out.kg / out.flow;
	auto secs = [](double s) { return s >= 120 ? Fmt ("%.0f min", s / 60) : Fmt ("%.0f s", s); };
	out.text = "RCS propellant " + Fmt ("%.0f kg", out.kg) + ", lasts about " + secs (out.seconds) + " of steady turning";
	// a stage flying on alone, after a step, with no attitude store of its own
	std::string cmd = CommandPart (d);
	std::set<std::string> cmdStage = cmd.empty () ? std::set<std::string> () : StageOf (d, cmd);
	auto it = d.extra.find ("sequence");
	if (it == d.extra.end () || !it->is_array () || cmd.empty ()) return out;
	std::set<std::string> gone;
	for (size_t k = 0; k < it->size (); k++) {
		bool dropped = false;
		for (const auto &e : DoList ((*it)[k]))
			for (const auto &t : TargetsOf (e, "jettison"))
				for (const auto &p : PartsBelow (d, t)) dropped |= gone.insert (p).second;
		if (!dropped) continue;
		// (main engines left that are not the command part's own: a stage flies on)
		std::string eng;
		for (const auto &p : d.parts)
			if (!gone.count (p.id) && !cmdStage.count (p.id) && !EngineThrusters (d, p.id).empty ()) { eng = p.id; break; }
		if (eng.empty ()) break;
		bool own = false;
		for (const auto &x : storesOf (gone)) {
			const vdef::Tank *tk = d.FindTank (x);
			auto fr = tk->extra.find ("from");
			if (fr != tk->extra.end () && fr->is_array ())
				for (const auto &p : *fr) if (p.is_string () && !cmdStage.count (p.get<std::string> ())) own = true;
		}
		if (own) continue;
		// (the last such step: the stage that flies on alone after it)
		out.upperNone = true;
		out.step = StepWords ((*it)[k], (int)k);
		out.stage = "the stage with " + Lower (PartName (d, eng));
	}
	if (out.upperNone)
		out.text += "; the upper stage has none after separation: after " + out.step + ", " + out.stage + " steers on the "
			+ Lower (PartKind (d, cmd)) + "'s RCS propellant, and the climb uses it up. Put RCS bottles on the upper stage: the RCS draws on them first";
	return out;
}

std::string TankName (const VesselDef &d, const std::string &tank)
{
	const vdef::Tank *t = d.FindTank (tank);
	if (!t) return tank;
	std::vector<std::string> from;
	auto fr = t->extra.find ("from");
	if (fr != t->extra.end ()) {
		if (fr->is_string ()) from.push_back (fr->get<std::string> ());
		else if (fr->is_array ()) for (const auto &x : *fr) if (x.is_string () && d.FindPart (x.get<std::string> ())) from.push_back (x.get<std::string> ());
	}
	if (from.empty ()) return tank;
	// what it holds: the part's chosen propellant, else what its parts are, else what burns it
	std::string prop;
	{
		const vdef::Part *p = d.FindPart (from[0]);
		if (p) {
			const json &ex = vdef::DataOf (d, *p).extra;
			auto k = ex.find ("kit");
			if (k != ex.end () && k->is_object ()) prop = k->value ("propellant", std::string ());
		}
		std::string kind = PartKind (d, from[0]);
		if (prop.empty () && kind == "Booster") prop = "solid";
		if (prop.empty () && (kind == "Bottle" || kind == "RCS block" || IsCommandKind (kind))) prop = "attitude";
		if (prop.empty ())
			for (const auto &th : d.thrusters) {
				if (th.tank != tank) continue;
				auto pl = th.extra.find ("plume");
				std::string ty = pl != th.extra.end () && pl->is_object () ? pl->value ("type", std::string ()) : std::string ();
				static const std::pair<const char*, const char*> P[] = { { "kerolox", "kerosene" }, { "hydrolox", "hydrogen" }, { "methalox", "methane" },
					{ "solid", "solid" }, { "hypergolic", "hypergolic" }, { "rcs", "attitude" } };
				for (const auto &x : P) if (ty == x.first) prop = x.second;
				if (!prop.empty ()) break;
			}
	}
	if (prop == "attitude") prop = "RCS";
	std::string who;
	if (from.size () == 1) {
		std::string kind = PartKind (d, from[0]);
		int tanks = 0;
		for (const auto &p : d.parts) if (PartKind (d, p.id) == kind) tanks++;
		who = PartName (d, from[0]);
		if (kind == "Tank" && tanks == 2) who = who == "Tank 1 of 2" ? "Upper tank" : "Lower tank";
	} else {
		std::string kind = PartKind (d, from[0]);
		bool same = true;
		for (const auto &x : from) if (PartKind (d, x) != kind) same = false;
		who = same ? std::to_string (from.size ()) + " " + Lower (Plural (kind)) : PartName (d, from[0]) + " and " + std::to_string (from.size () - 1) + " more";
		if (!who.empty ()) who[0] = (char)std::toupper ((unsigned char)who[0]);
	}
	return who + (prop.empty () ? std::string () : " (" + prop + ")");
}

} // namespace stages
} // namespace creator
