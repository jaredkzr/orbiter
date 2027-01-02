// The payload window (DgvPayloadWindow.h).
#include "DgvPayloadWindow.h"
#include "DeltaGliderV.h"
#include "DgvBayLines.h"
#include "DgvCockpit.h"
#include "DgvUi.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

using osys::PayloadShape;
using osys::PayloadType;

using namespace dgvui;

namespace {

const float BAY_FRONT = 2.9f, BAY_AFT = -2.1f;                 // z [m]
const float VIEW_NOSE = 7.6f, VIEW_LONG = 10.6f, TOP_HIGH = 4.375f, SIDE_HIGH = 3.275f;   // what the drawings show [m]
const double CG_AFT = -1.26, CG_FORE = -0.60;                  // the centres of mass flown (DGVPayloadLoadTest, DGVPayloadFlightTest)
const double BAR_AFT = -1.8, BAR_FORE = 0;                     // the balance bar's ends

const struct { const char *name, *load; } PLAN[] = {
	{"Week trip", "living_module 0 supply_pack 3 crate_small 4"}, {"Satellite launch", "satellite 0 satellite 2"},
	{"Cargo run", "crate_medium 0 crate_medium 2 crate_small 4"}, {"Long range", "hydrogen_tank 0"}, {"Warp", "warp_drive 0"}, {"Empty", "EMPTY"},
};

// a view's metres on the screen: z ahead to the left; v: across (from above, to the right of the nose: up) or height
struct View {
	ImDrawList *dl;
	ImVec2 o;
	float s;
	bool above;
	float X (float z) const { return o.x + (VIEW_NOSE - z) * s; }
	float Y (float v) const { return above ? o.y + (TOP_HIGH / 2 + v) * s : o.y + (1.8f - v) * s; }
	ImVec2 P (float z, float v) const { return ImVec2 (X (z), Y (v)); }
	void Rect (float z0, float v0, float z1, float v1, ImU32 fill, ImU32 line, float r = 0, float w = 1.5f) const
	{
		const ImVec2 a = P (z0, v0), b = P (z1, v1), lo (std::min (a.x, b.x), std::min (a.y, b.y)), hi (std::max (a.x, b.x), std::max (a.y, b.y));
		if (fill) dl->AddRectFilled (lo, hi, fill, r * s);
		if (line) dl->AddRect (lo, hi, line, r * s, 0, std::max (1.0f, w * s / 80));
	}
	void Line (float z0, float v0, float z1, float v1, ImU32 c, float w = 1.5f) const { dl->AddLine (P (z0, v0), P (z1, v1), c, std::max (1.0f, w * s / 80)); }
	void Text (float z, float v, ImU32 c, const char *t, float align = 0.5f, float size = 13) const
	{
		const float px = size * Unit ();
		const ImVec2 e = ImGui::GetFont ()->CalcTextSizeA (px, FLT_MAX, 0, t);
		dl->AddText (ImGui::GetFont (), px, ImVec2 (X (z) - e.x * align, Y (v) - e.y / 2), c, t);
	}
	// a body between two outlines given at the same z, rounded by a spline
	template<class R, class A, class B> void Shape (int n, R row, ImU32 fill, ImU32 line, A lo, B hi) const
	{
		std::vector<ImVec2> a, b;
		auto spline = [&](auto get, std::vector<ImVec2> &out) {
			auto pt = [&](int i) { const auto *r = row (std::clamp (i, 0, n - 1)); return P (r[0], get (r)); };
			for (int i = 0; i + 1 < n; i++) {
				const ImVec2 p = pt (i - 1), q = pt (i), r = pt (i + 1), t = pt (i + 2);
				for (int k = 0; k < 4; k++) {
					const float u = k / 4.0f, v = 1 - u, c0 = v * v * v, c1 = 3 * v * v * u, c2 = 3 * v * u * u, c3 = u * u * u;
					const ImVec2 h (q.x + (r.x - p.x) / 6, q.y + (r.y - p.y) / 6), j (r.x - (t.x - q.x) / 6, r.y - (t.y - q.y) / 6);
					out.push_back (ImVec2 (c0 * q.x + c1 * h.x + c2 * j.x + c3 * r.x, c0 * q.y + c1 * h.y + c2 * j.y + c3 * r.y));
				}
			}
			out.push_back (pt (n - 1));
		};
		spline (lo, a); spline (hi, b);
		const ImDrawListFlags was = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;         // (no seams between the strips)
		for (size_t i = 0; i + 1 < a.size (); i++) dl->AddQuadFilled (a[i], a[i + 1], b[i + 1], b[i], fill);
		dl->Flags = was;
		a.insert (a.end (), b.rbegin (), b.rend ());
		dl->AddPolyline (a.data (), (int)a.size (), line, ImDrawFlags_Closed, std::max (1.0f, 1.5f * s / 80));
	}
	template<int N> void Glass (const float (&tri)[N][6]) const
	{
		const ImDrawListFlags was = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
		for (auto &t : tri) dl->AddTriangleFilled (P (t[0], t[1]), P (t[2], t[3]), P (t[4], t[5]), Ink (0x2A4A6B));
		dl->Flags = was;
	}
	enum Look { PLAIN, SELECTED, GHOST };
	// a payload by its drawing, its front end at z
	void Payload (const PayloadType &t, float z, Look look) const
	{
		for (auto &q : above ? t.top : t.side) {
			ImU32 fill = 0, line = 0;
			if (look == GHOST) line = Ink (GOOD, q.style == PayloadShape::Style::Body ? 1 : 0.5f);
			else if (q.style == PayloadShape::Style::Body) { fill = look == SELECTED ? Ink (0x3B3214) : Ink (0x1D3350); line = look == SELECTED ? Ink (CAUTION) : Ink (ACCENT); }
			else { line = look == SELECTED ? Ink (CAUTION, 0.7f) : Ink (0x6FA8CF, 0.8f); if (q.style == PayloadShape::Style::Fill) fill = look == SELECTED ? Ink (CAUTION, 0.18f) : Ink (ACCENT, 0.16f); }
			const float w = q.style == PayloadShape::Style::Body ? 2.0f : 1.2f;
			if (q.kind == PayloadShape::Kind::Rect) Rect (z - (float)q.u0, (float)q.q0, z - (float)q.u1, (float)q.q1, fill, line, (float)q.r, w);
			else { if (fill) dl->AddCircleFilled (P (z - (float)q.u0, (float)q.q0), (float)q.r * s, fill); dl->AddCircle (P (z - (float)q.u0, (float)q.q0), (float)q.r * s, line, 0, std::max (1.0f, w * s / 80)); }
		}
	}
	void Seat (float z, float v, float half, bool taken) const
	{
		const ImU32 f = taken ? Ink (ACCENT, 0.33f) : 0, l = taken ? Ink (ACCENT) : Ink (FAINT);
		if (above) { Rect (z + 0.44f, v - half, z - 0.02f, v + half, f, l, 0.07f); Rect (z, v - half, z - 0.12f, v + half, f, l, 0.05f); }
		else { Rect (z + 0.46f, v, z, v - 0.12f, f, l, 0.04f); Rect (z, v + 0.62f, z - 0.12f, v - 0.05f, f, l, 0.04f); }
	}
	void Ship (int people, bool doorsOpen) const
	{
		using namespace dgvlines;
		const ImU32 none = 0, thin = Ink (0x3A4B6B), door = Ink (0x131F38), edge = Ink (FAINT);
		auto minus = [](const float *r) { return -r[1]; };
		auto plus = [](const float *r) { return r[1]; };
		if (above) {
			Shape ((int)std::size (SIL), [](int i) { return SIL[i]; }, Ink (0x111827), Ink (0x2C3B57), minus, plus);
			Shape ((int)std::size (TOP), [](int i) { return TOP[i]; }, Ink (0x161F30), edge, minus, plus);
			Glass (GT);
			if (doorsOpen) for (float side : {-1.f, 1.f}) for (auto z : {std::pair{2.9f, 0.42f}, std::pair{0.38f, -2.1f}}) {
				Rect (z.first, side * 1.62f, z.second, side * 2.1f, door, edge, 0.04f);
				for (float f : {0.25f, 0.5f, 0.75f}) { const float at = z.first + (z.second - z.first) * f; Line (at, side * 1.66f, at, side * 2.06f, thin); }
			}
			Rect (3.98f, -0.85f, 2.94f, 0.85f, none, thin, 0.07f);
			for (float z : {4.02f, 2.98f}) Rect (z, -0.34f, z - 0.08f, 0.34f, door, edge);
			Rect (BAY_FRONT, -1.25f, BAY_AFT, 1.25f, Ink (0x0A0E16), Ink (DIM), 0, 2);
			for (float z : FRAMES) for (float side : {-1.f, 1.f}) Rect (z + 0.05f, side * 1.25f, z - 0.05f, side * 0.99f, door, edge);
			for (int i = 0; i < 5; i++) for (float x : {-0.5f, 0.5f}) for (float u : {0.15f, 0.85f}) { const float z = BAY_FRONT - i - u; Line (z + 0.05f, x, z - 0.05f, x, thin); Line (z, x - 0.05f, z, x + 0.05f, thin); }
			const float seat[][2] = {{5.56f, 0}, {4.95f, -0.62f}, {4.95f, 0.62f}, {4.22f, -0.62f}, {4.22f, 0.62f}};
			for (int i = 0; i < 5; i++) Seat (seat[i][0], seat[i][1], 0.24f, i < people);
			Text (3.46f, -1.03f, Ink (0xA9B6CE), "Airlock");
			for (int i = 0; i <= 5; i++) {
				Line (BAY_FRONT - i, 1.31f, BAY_FRONT - i, 1.42f, edge);
				char b[8]; std::snprintf (b, sizeof b, i < 5 ? "%d" : "%d m", i);
				Text (BAY_FRONT - i + (i < 5 ? -0.05f : 0.05f), 1.5f, Ink (0x7384A3), b, i < 5 ? 0.0f : 1.0f, 11.5f);
			}
		} else {
			Shape ((int)std::size (SIDE), [](int i) { return SIDE[i]; }, Ink (0x161F30), edge, plus, [](const float *r) { return r[2]; });
			Glass (GS);
			const float cabin[][2] = {{3.98f, 1.5f}, {5.6f, 1.5f}, {6.75f, 0.9f}, {6.75f, -0.28f}, {3.98f, -0.28f}};
			for (int i = 0; i < 5; i++) Line (cabin[i][0], cabin[i][1], cabin[(i + 1) % 5][0], cabin[(i + 1) % 5][1], thin);
			Rect (3.98f, 1.2f, 2.94f, -0.5f, none, thin, 0.07f);
			for (float z : {4.02f, 2.98f}) Rect (z, 0.98f, z - 0.08f, -0.24f, door, edge);
			Rect (BAY_FRONT, 1.3f, BAY_AFT, -0.6f, Ink (0x0A0E16), Ink (DIM), 0, 2);
			for (float z : FRAMES) Rect (z + 0.05f, 1.2f, z - 0.05f, -0.6f, none, thin);
			Seat (5.56f, 0.33f, 0, people > 0); Seat (4.95f, 0.28f, 0, people > 1); Seat (4.22f, 0.28f, 0, people > 3);
			if (!doorsOpen) Rect (BAY_FRONT, 1.5f, BAY_AFT, 1.36f, door, edge);
		}
	}
};

const char *Reason (osys::PayloadBay::Why w, const PayloadType &t, char *buf, size_t n)
{
	using Why = osys::PayloadBay::Why;
	if (w == Why::Aboard) return "already on board";
	if (w == Why::Full) return "maximum four payloads";
	std::snprintf (buf, n, w == Why::FrontTaken ? "needs the front %d m" : "needs %d m of free space", t.length);
	return buf;
}

std::string Thousands (double v)
{
	std::string s = std::to_string ((long long)std::llround (v));
	for (int i = (int)s.size () - 3; i > (s[0] == '-' ? 1 : 0); i -= 3) s.insert (i, ",");
	return s;
}

void Value (const char *label, const std::string &v)
{
	const float right = ImGui::GetCursorPosX () + ImGui::GetContentRegionAvail ().x;
	ImGui::TextColored (Colour (DIM), "%s", label);
	ImGui::SameLine (right - ImGui::CalcTextSize (v.c_str ()).x);
	ImGui::TextUnformatted (v.c_str ());
}

void Heading (const char *t) { ImGui::TextColored (Colour (DIM), "%s", t); }

} // namespace

DgvPayloadWindow::DgvPayloadWindow (DeltaGliderV &s) : ImGuiDialog ((std::string ("Payload bay: ") + s.GetName ()).c_str (), {1080, 790}), ship (s), draft (s.Bay ())
{
	Reset ();
}

void DgvPayloadWindow::Reset ()
{
	draft = ship.Bay ();
	draft.Begin ();
	selected = -1;
	dragging = false;
}

void DgvPayloadWindow::Drawing (bool above, float s, bool open)
{
	const ImVec2 o = ImGui::GetCursorScreenPos (), size (VIEW_LONG * s, (above ? TOP_HIGH : SIDE_HIGH) * s);
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const View v {dl, o, s, above};
	const ImVec2 end (o.x + size.x, o.y + size.y);
	ImGui::InvisibleButton (above ? "Bay from above" : "Bay from the side", size);
	const bool hovered = ImGui::IsItemHovered ();
	const float mz = VIEW_NOSE - (ImGui::GetMousePos ().x - o.x) / s, mv = above ? (ImGui::GetMousePos ().y - o.y) / s - TOP_HIGH / 2 : 1.8f - (ImGui::GetMousePos ().y - o.y) / s;
	int under = -1;                                            // the payload under the pointer: its section
	if (hovered && std::fabs (mv) < (above ? 1.25f : 1.3f)) for (auto &i : draft.Items ()) if (mz < BAY_FRONT - i.at && mz > BAY_FRONT - i.at - draft.Type (i.type)->length) under = i.at;
	if (open) {
		if (ImGui::IsItemActivated ()) { selected = under; dragging = under >= 0; grip = BAY_FRONT - under - mz; }
		if (dragging && ImGui::IsItemActive ()) {
			const int to = (int)std::lround (BAY_FRONT - mz - grip);
			for (int i = 0; i < (int)draft.Items ().size (); i++) if (draft.Items ()[i].at == selected) { if (to != selected && draft.Move (i, to)) selected = to; break; }
		}
		if (under >= 0 || (dragging && ImGui::IsItemActive ())) ImGui::SetMouseCursor (ImGuiMouseCursor_ResizeEW);
	}
	dl->PushClipRect (o, end, true);
	dl->AddRectFilled (o, end, Ink (PAPER));
	v.Ship (1 + ship.Passengers (), ship.door[DeltaGliderV::BAY].pos > 0.5);
	Payloads (above, dl, o, s);
	// the drawing fades out at both ends
	const float w = size.x * 0.07f;
	dl->AddRectFilledMultiColor (o, ImVec2 (o.x + w, end.y), Ink (PAPER), Ink (PAPER, 0), Ink (PAPER, 0), Ink (PAPER));
	dl->AddRectFilledMultiColor (ImVec2 (end.x - w, o.y), end, Ink (PAPER, 0), Ink (PAPER), Ink (PAPER), Ink (PAPER, 0));
	dl->PopClipRect ();
}

void DgvPayloadWindow::Payloads (bool above, ImDrawList *dl, ImVec2 o, float s)
{
	const View v {dl, o, s, above};
	for (auto &i : draft.Items ()) {
		const PayloadType &t = *draft.Type (i.type);
		v.Payload (t, BAY_FRONT - i.at, i.at == selected ? View::SELECTED : View::PLAIN);
		if (above) continue;
		// its name under the bay, on two lines if it is a short one
		const float z = BAY_FRONT - i.at - 0.5f * t.length;
		const size_t gap = t.name.find (' ');
		if (t.length > 1 || gap == std::string::npos) v.Text (z, -0.82f, Ink (0xA9B6CE), t.name.c_str ());
		else { v.Text (z, -0.82f, Ink (0xA9B6CE), t.name.substr (0, gap).c_str ()); v.Text (z, -1.05f, Ink (0xA9B6CE), t.name.substr (gap + 1).c_str ()); }
	}
	const int at = ghost.empty () ? -1 : draft.Place (ghost);
	if (at >= 0) v.Payload (*draft.Type (ghost), BAY_FRONT - at, View::GHOST);
}

void DgvPayloadWindow::AddList (bool open)
{
	const float u = Unit (), h = 44 * u;
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	ghostNext.clear ();
	const std::vector<PayloadType> types = draft.Types ();
	for (auto &t : types) {
		const osys::PayloadBay::Why why = draft.Refusal (t.id);
		const bool can = open && why == osys::PayloadBay::Why::Fits;
		const ImVec2 o = ImGui::GetCursorScreenPos (), size (ImGui::GetContentRegionAvail ().x, h), e (o.x + size.x, o.y + h);
		ImGui::BeginDisabled (!can);
		const bool click = ImGui::InvisibleButton (("Add " + t.name).c_str (), size, ImGuiButtonFlags_EnableNav);
		const bool over = can && (ImGui::IsItemHovered () || ImGui::IsItemFocused ());
		ImGui::EndDisabled ();
		if (can) dl->AddRectFilled (o, e, Ink (over ? 0x1D2B49 : 0x17223A), 5 * u);
		dl->AddRect (o, e, Ink (0x26354F), 5 * u);
		// its drawing, small
		const float s = std::min (19.0f, 60.0f / t.length) * u;
		const View v {dl, ImVec2 (o.x + (8 + 28.5f) * u - 0.5f * t.length * s - VIEW_NOSE * s, o.y + h / 2 - TOP_HIGH / 2 * s), s, true};
		v.Payload (t, 0, View::PLAIN);
		if (!can) dl->AddRectFilled (ImVec2 (o.x + 2 * u, o.y + 2 * u), ImVec2 (o.x + 72 * u, e.y - 2 * u), Ink (0x101A2C, 0.6f), 5 * u);
		char buf[64];
		std::string note = std::to_string (t.length) + " m";
		if (open && !can) note = Reason (why, t, buf, sizeof buf);
		else if (open && !t.note.empty ()) note += ", " + t.note;
		ImFont *f = ImGui::GetFont ();
		dl->AddText (f, 14.5f * u, ImVec2 (o.x + 78 * u, o.y + 5 * u), Ink (can ? TEXT : DIM), t.name.c_str ());
		dl->AddText (f, 12.5f * u, ImVec2 (o.x + 78 * u, o.y + 23 * u), Ink (DIM), note.c_str ());
		const std::string kg = Thousands (t.mass) + " kg";
		dl->AddText (f, 13.5f * u, ImVec2 (e.x - 10 * u - f->CalcTextSizeA (13.5f * u, FLT_MAX, 0, kg.c_str ()).x, o.y + h / 2 - 7 * u), Ink (DIM), kg.c_str ());
		if (click) { const int at = draft.Place (t.id); if (draft.Add (t.id, at)) selected = at; }
		else if (over) ghostNext = t.id;
		ImGui::SetCursorScreenPos (ImVec2 (o.x, e.y + 5 * u));
	}
	ImGui::Dummy (ImVec2 (0, 0));
	ghost = ghostNext;
}

// the warp drive aboard: how it stands, its ring, its flywheels, its field
void DgvPayloadWindow::WarpDrive ()
{
	using Order = DgvWarpDrive::Order;
	using State = DgvWarpDrive::State;
	const DgvWarpDrive &d = ship.Warp ();
	const osys::ShipSystems &sys = ship.Host ().Sys ();
	const float u = Unit (), all = ImGui::GetContentRegionAvail ().x, w = (all - 8 * u) / 2;
	const State now = d.Now ();
	char s[64];
	std::snprintf (s, sizeof s, now == State::Deploying || now == State::Folding || now == State::Stopped ? "%s, %.0f%%" : "%s", now == State::Fault ? DgvWarpDrive::Name (d.Why ()) : DgvWarpDrive::Name (now), 100 * d.Way ());
	s[0] = (char)std::toupper ((unsigned char)s[0]);
	Value ("Warp drive", s);
	std::snprintf (s, sizeof s, "%.0f MJ", ship.WarpEnergy () * sys.Elec ().AccumulatorCapacity ("warp") / 1e6);
	Value ("Flywheels", s);
	auto button = [&](const char *label, const char *why, float wide) {
		ImGui::BeginDisabled (why != nullptr);
		const bool hit = ImGui::Button (label, ImVec2 (wide, 0));
		ImGui::EndDisabled ();
		if (why && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%c%s", std::toupper ((unsigned char)why[0]), why + 1);
		return hit;
	};
	const bool moves = now == State::Deploying || now == State::Folding, unfold = sys.Control ("wd_unfold") != 0;
	if (ship.WarpTrip ().phase) { WarpTrip (); return; }
	const bool charge = sys.Control ("wd_charge") != 0, field = sys.Control ("wd_field") != 0;
	if (now == State::Stopped || now == State::Fault) {           // (either way)
		if (button ("Unfold##warp", d.Way () < 1 ? ship.WarpRefusal (Order::Unfold) : "unfolded", w)) ship.WarpOrder (Order::Unfold);
		ImGui::SameLine (0, 8 * u);
		if (button ("Fold##warp", ship.WarpRefusal (Order::Fold), w)) ship.WarpOrder (Order::Fold);
	} else if (moves) { if (button ("Stop##warp", nullptr, all)) ship.WarpHold (true); }
	else {
		const bool open = d.Way () >= 1;
		const float b = open ? (all - 16 * u) / 3 : all;
		if (button (unfold ? "Fold##warp" : "Unfold##warp", ship.WarpRefusal (unfold ? Order::Fold : Order::Unfold), b)) ship.WarpOrder (unfold ? Order::Fold : Order::Unfold);
		if (open) {
			ImGui::SameLine (0, 8 * u);
			if (button (charge ? "Stop charging##warp" : "Charge##warp", charge ? nullptr : ship.WarpRefusal (Order::Charge), b)) ship.WarpOrder (Order::Charge, !charge);
			ImGui::SameLine (0, 8 * u);
			if (button (field ? "Field down##warp" : "Field up##warp", field ? nullptr : ship.WarpRefusal (Order::Field), b)) ship.WarpOrder (Order::Field, !field);
		}
	}
	// what is missing for the next of them, and the way to it
	if (const DeltaGliderV::WarpLack lack = ship.WarpLacks (); !lack.why.empty ()) {
		ImGui::AlignTextToFramePadding ();
		ImGui::TextColored (Colour (CAUTION), "%s", lack.why.c_str ());
		if (lack.fix) {
			ImGui::SameLine (all - 110 * u);
			if (button ((std::string (lack.fix) + "##warplack").c_str (), nullptr, 110 * u)) ship.WarpMend (lack);
		}
	}
	WarpTrip ();
}

// where the drive takes the ship: the target, what it costs there against what the ship has left, and the trip itself
void DgvPayloadWindow::WarpTrip ()
{
	const float u = Unit (), all = ImGui::GetContentRegionAvail ().x;
	const WARPSTATE &t = ship.WarpTrip ();
	auto value = [&](const char *label, const std::string &v, unsigned colour = TEXT) {
		const float right = ImGui::GetCursorPosX () + ImGui::GetContentRegionAvail ().x;
		ImGui::TextColored (Colour (DIM), "%s", label);
		ImGui::SameLine (right - ImGui::CalcTextSize (v.c_str ()).x);
		ImGui::TextColored (Colour (colour), "%s", v.c_str ());
	};
	auto action = [&](const char *label, const char *why) {
		ImGui::BeginDisabled (why != nullptr);
		ImGui::PushStyleColor (ImGuiCol_Button, Colour (ACCENT)); ImGui::PushStyleColor (ImGuiCol_ButtonHovered, Colour (0x7AD3FF)); ImGui::PushStyleColor (ImGuiCol_ButtonActive, Colour (0x2FA6E2)); ImGui::PushStyleColor (ImGuiCol_Text, Colour (0x04131F));
		const bool hit = ImGui::Button (label, ImVec2 (all, 0));
		ImGui::PopStyleColor (4);
		ImGui::EndDisabled ();
		if (why && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%c%s", std::toupper ((unsigned char)why[0]), why + 1);
		return hit;
	};
	if (t.phase) {
		value ("Target", ship.WarpText ("target"));
		value ("Distance", ship.WarpText ("distance"));
		value ("Time left", ship.WarpText ("left"));
		value ("Speed", t.phase == 1 ? "Turning" : ship.WarpText ("speed"));
		if (action ("Drop out##warp", nullptr)) ship.WarpGo (false);
		return;
	}
	// the Sun's planets in their order, their moons under each
	const OBJHANDLE now = ship.WarpTarget ();
	auto name = [](OBJHANDLE h) { char s[64]; oapiGetObjectName (h, s, sizeof s); return std::string (s); };
	ImGui::AlignTextToFramePadding ();
	ImGui::TextColored (Colour (DIM), "Target");
	ImGui::SameLine (110 * u);
	ImGui::SetNextItemWidth (all - 110 * u);
	if (ImGui::BeginCombo ("##warptarget", now ? name (now).c_str () : "Choose", ImGuiComboFlags_HeightLarge)) {
		const OBJHANDLE sun = oapiGetGbodyByName ((char*)"Sun");
		auto list = [&](auto &self, OBJHANDLE parent, int deep) -> void {
			std::vector<std::pair<double, OBJHANDLE>> found;
			VECTOR3 r;
			for (DWORD i = 0; i < oapiGetGbodyCount (); i++) {
				const OBJHANDLE h = oapiGetGbodyByIndex (i);
				if (h && h != parent && oapiGetObjectType (h) == OBJTP_PLANET && oapiGetGbodyParent (h) == parent) { oapiGetRelativePos (h, parent, &r); found.push_back ({length (r), h}); }
			}
			std::sort (found.begin (), found.end ());
			for (auto &f : found) {
				const std::string n = name (f.second);
				if (deep) ImGui::Indent (16 * u);
				if (ImGui::Selectable (n.c_str (), f.second == now)) ship.SetWarpTarget (n);
				char brief[48];
				if (oapiGetWorldBrief (f.second, brief, sizeof brief)) {       // (what it is like there, at the right)
					ImGui::SameLine (ImGui::GetContentRegionMax ().x - ImGui::CalcTextSize (brief).x);
					ImGui::TextColored (Colour (DIM), "%s", brief);
				}
				if (deep) ImGui::Unindent (16 * u);
				if (!deep) self (self, f.second, 1);
			}
		};
		if (sun) list (list, sun, 0);
		ImGui::EndCombo ();
	}
	if (!now) return;
	if (ship.WarpPassAhead () && now == t.target) {                                // (arrived: what is left is the burn)
		if (ship.GetManeuverNodeCount ()) value ("Arrival burn", "Planned");
		else if (action ("Plan arrival burn##warp", nullptr)) oapiWarpPlanBurn (ship.GetHandle ());
		return;
	}
	const WARPPLAN &p = ship.WarpPlan ();
	if (p.why) value ("Trip", std::string (1, (char)std::toupper ((unsigned char)p.why[0])) + (p.why + 1), p.why == DeltaGliderV::PLANNING ? DIM : CAUTION);
	else {
		value ("Trip time", ship.WarpText ("time"));
		value ("Lowest point", ship.WarpText ("height"));
		value ("Arrival burn", ship.WarpText ("burn"), p.burn > ship.DeltaVLeft () ? CAUTION : TEXT);
		value ("Delta-v left", ship.WarpText ("dv"));
		value ("Least burn", ship.WarpText ("best"));
	}
	if (ship.Warp ().Way () < 1) return;
	const char *why = ship.WarpGoRefusal ();
	if (action ("Engage##warp", why)) ship.WarpGo (true);
	if (why && !p.why) ImGui::TextColored (Colour (DIM), "%c%s", std::toupper ((unsigned char)why[0]), why + 1);
}

void DgvPayloadWindow::Sums ()
{
	const float u = Unit ();
	auto kg = [&](const char *id) { double x = 0; ship.Host ().Channel (std::string ("sys:store:") + id, x); return x; };
	Value ("Payload", Thousands (draft.Mass ()) + " kg");
	Value ("Mass with full tanks", Thousands (ship.MassWith (draft, 1)) + " kg");
	const int people = 1 + ship.Passengers ();
	const float right = ImGui::GetCursorPosX () + ImGui::GetContentRegionAvail ().x, b = 26 * u;
	const bool board = ship.Host ().Active () && !ship.Host ().CrewLocked () && (ship.GroundContact () || ship.DockingStatus (0));
	ImGui::AlignTextToFramePadding ();
	ImGui::TextColored (Colour (DIM), "On board");
	ImGui::SameLine (right - 2 * b - 26 * u);
	ImGui::BeginDisabled (!board || people < 2);
	if (ImGui::Button ("-##people", ImVec2 (b, 0))) ship.Board (people - 2);
	ImGui::EndDisabled ();
	const std::string n = std::to_string (people);
	ImGui::SameLine (right - b - 13 * u - ImGui::CalcTextSize (n.c_str ()).x / 2);
	ImGui::TextUnformatted (n.c_str ());
	ImGui::SameLine (right - b);
	ImGui::BeginDisabled (!board || people > DeltaGliderV::MAX_PASSENGERS);
	if (ImGui::Button ("+##people", ImVec2 (b, 0))) ship.Board (people);
	ImGui::EndDisabled ();
	if (!ship.HasWarpDrive ()) Value ("Beds", draft.Beds () ? std::to_string (draft.Beds ()) : "None");      // (no room for any beside it)
	if (ship.Host ().Active () && ship.Host ().Sys ().Control ("module") != 0) {   // the living module: day or night, a look inside
		const bool night = ship.Host ().Sys ().Control ("mod_night") != 0;
		const float w = (ImGui::GetContentRegionAvail ().x - 8 * u) / 2;
		if (ImGui::Button (night ? "Stow beds##night" : "Deploy beds##night", ImVec2 (w, 0))) ship.Host ().SetControl ("mod_night", night ? 0 : 1);
		ImGui::SameLine (0, 8 * u);
		if (ImGui::Button ("Cabin view##module", ImVec2 (w, 0))) oapiSetPanel (DgvCockpit::MODULE);
		for (const auto &[name, control] : {std::pair {"Lights", "mod_light"}, std::pair {"Emergency lights", "mod_emer"}}) {
			bool on = ship.Host ().Sys ().Control (control) != 0;
			if (ImGui::Checkbox (name, &on)) ship.Host ().SetControl (control, on ? 1 : 0);
			if (!std::strcmp (control, "mod_light")) ImGui::SameLine (w + 8 * u + ImGui::GetStyle ().WindowPadding.x);
		}
	}
	char s[32] = "No data";
	if (ship.Host ().Active ()) {
		const double d = draft.SupplyDays (people, kg ("food"), kg ("o2"));
		if (d < 1) std::snprintf (s, sizeof s, "%.0f hours", d * 24);
		else if (d < 10) std::snprintf (s, sizeof s, d < 1.05 ? "1 day" : std::fabs (d - std::round (d)) < 0.05 ? "%.0f days" : "%.1f days", d);
		else std::snprintf (s, sizeof s, "%.0f days", std::floor (d));
	}
	Value ("Supplies", s);

	// the balance: the range flown, the centre of mass with empty (white) and full tanks (blue)
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	ImGui::Dummy (ImVec2 (0, 4 * u));
	const ImVec2 o = ImGui::GetCursorScreenPos ();
	const float w = ImGui::GetContentRegionAvail ().x, h = 14 * u;
	auto at = [&](double z) { return o.x + w * (float)std::clamp ((BAR_FORE - z) / (BAR_FORE - BAR_AFT), 0.0, 1.0); };
	dl->AddRectFilled (o, ImVec2 (o.x + w, o.y + h), Ink (0x17223A), h / 2);
	dl->AddRectFilled (ImVec2 (at (CG_FORE), o.y), ImVec2 (at (CG_AFT), o.y + h), Ink (GOOD, 0.33f), h / 2);
	for (double full : {0.0, 1.0}) { const float x = at (ship.CentreZ (draft, full)); dl->AddRectFilled (ImVec2 (x - 2 * u, o.y - 4 * u), ImVec2 (x + 2 * u, o.y + h + 4 * u), full ? Ink (ACCENT) : Ink (TEXT), 2 * u); }
	ImGui::Dummy (ImVec2 (w, h + 4 * u));
	if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Centre of mass: white with empty tanks, blue with full tanks\nGreen: safe range");
	Heading ("Nose");
	ImGui::SameLine (ImGui::GetCursorPosX () + (w - ImGui::CalcTextSize ("Balance").x) / 2);
	Heading ("Balance");
	ImGui::SameLine (right - ImGui::CalcTextSize ("Tail").x);
	Heading ("Tail");
}

void DgvPayloadWindow::OnDraw ()
{
	// (the key that opens it, while the keyboard is the window's; not the press that has just opened it)
	if (ImGui::IsWindowAppearing ()) shownAt = ImGui::GetFrameCount ();
	if (ImGui::GetFrameCount () > shownAt + 2 && ImGui::IsWindowFocused (ImGuiFocusedFlags_RootAndChildWindows) && ImGui::GetIO ().KeyAlt && ImGui::IsKeyPressed (ImGuiKey_P, false)) { Deactivate (); return; }
	const std::string locked = ship.BayLocked ();
	const bool open = locked.empty ();
	if (!open || !draft.Follow (ship.Bay ())) Reset ();       // (the bay as it is; also after a load changed from elsewhere)
	else if (!draft.Changed (ship.Bay ())) { const int s = selected; const bool d = dragging; Reset (); selected = s; dragging = d; }
	if (std::none_of (draft.Items ().begin (), draft.Items ().end (), [&](const osys::BayItem &i) { return i.at == selected; })) selected = -1;
	if (!open) ghost.clear ();

	const float u = Unit (), side = 330 * u, gap = 18 * u, foot = ImGui::GetFrameHeight () + 3 * ImGui::GetStyle ().ItemSpacing.y + 8 * u;
	const ImVec2 all = ImGui::GetContentRegionAvail ();
	ImGui::BeginChild ("##bay", ImVec2 (0, std::max (200 * u, all.y - foot)));
	const float left = ImGui::GetContentRegionAvail ().x - side - gap;
	ImGui::BeginGroup ();
	const float x0 = ImGui::GetCursorPosX ();
	float x = x0;                                             // (the plans go on in a second row where the first is full)
	for (auto &p : PLAN) {
		osys::PayloadBay b = draft;
		std::string err;
		if (!b.Load (p.load, err)) continue;                  // (its payload files are not there)
		const float wide = ImGui::CalcTextSize (p.name).x + 2 * ImGui::GetStyle ().FramePadding.x;
		if (x > x0) { if (x + wide <= x0 + left) ImGui::SameLine (0, 6 * u); else x = x0; }
		x += wide + 6 * u;
		const bool cur = b.Save () == draft.Save ();
		ImGui::BeginDisabled (!open);
		if (cur) { ImGui::PushStyleColor (ImGuiCol_Border, Colour (ACCENT)); ImGui::PushStyleVar (ImGuiStyleVar_FrameBorderSize, std::max (1.0f, u)); }
		if (ImGui::Button (p.name)) { b.Keep (ship.Bay ()); draft = b; selected = -1; }
		if (cur) { ImGui::PopStyleColor (); ImGui::PopStyleVar (); }
		ImGui::EndDisabled ();
	}
	ImGui::Dummy (ImVec2 (0, 2 * u));
	const auto ground = ship.Nearby ();                       // (payloads set down here: a line under the drawings)
	const float rows = 2 * ImGui::GetTextLineHeightWithSpacing () + ImGui::GetFrameHeight () + 26 * u + (ground.empty () ? 0 : ImGui::GetFrameHeightWithSpacing ());
	const float s = std::max (30 * u, std::min (left / VIEW_LONG, (ImGui::GetContentRegionAvail ().y - rows) / (TOP_HIGH + SIDE_HIGH)));
	Heading ("Top view");
	Drawing (true, s, open);
	Heading ("Side view");
	Drawing (false, s, open);
	ImGui::Dummy (ImVec2 (0, 2 * u));
	ImGui::AlignTextToFramePadding ();
	int sel = -1;
	for (int i = 0; i < (int)draft.Items ().size (); i++) if (draft.Items ()[i].at == selected) sel = i;
	if (!open) {
		std::string t;
		for (auto &i : draft.Items ()) t += (t.empty () ? "" : "  |  ") + draft.Type (i.type)->name + (draft.Type (i.type)->releasable ? ": release key " + std::to_string (i.key) : ": fixed");
		Heading (t.empty () ? "Bay empty" : t.c_str ());
	} else if (sel >= 0) {
		const osys::BayItem item = draft.Items ()[sel];
		// (a narrow window: the name without its mass, which is in the list, and buttons no wider than their labels)
		const std::string &name = draft.Type (item.type)->name, full = name + ", " + Thousands (draft.ItemMass (item)) + " kg";
		const bool narrow = ImGui::CalcTextSize (full.c_str ()).x + 4 * (108 + 8) * u > left;
		const std::string &shown = narrow ? name : full;
		ImGui::TextUnformatted (shown.c_str ());
		const int fore = draft.Step (sel, -1), aft = draft.Step (sel, 1);
		auto bw = [&](const char *label) { return narrow ? ImGui::CalcTextSize (label).x + 2 * ImGui::GetStyle ().FramePadding.x : 108 * u; };
		const float x = left - bw ("Move forward") - bw ("Move back") - bw ("Unload") - bw ("Remove") - 24 * u;
		ImGui::SameLine (std::max (x, 0.0f));
		ImGui::BeginDisabled (fore < 0);
		const bool f = ImGui::Button ("Move forward", ImVec2 (bw ("Move forward"), 0));
		ImGui::EndDisabled ();
		ImGui::SameLine (0, 8 * u);
		ImGui::BeginDisabled (aft < 0);
		const bool a = ImGui::Button ("Move back", ImVec2 (bw ("Move back"), 0));
		ImGui::EndDisabled ();
		ImGui::SameLine (0, 8 * u);
		const bool changed = draft.Changed (ship.Bay ()), loose = draft.Type (item.type)->releasable;
		ImGui::BeginDisabled (changed || !loose);
		const bool down = ImGui::Button ("Unload", ImVec2 (bw ("Unload"), 0));
		ImGui::EndDisabled ();
		if (ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip (!loose ? "Fixed to the ship" : changed ? "Apply or undo changes first" : "Place on the ground beside the ship");
		ImGui::SameLine (0, 8 * u);
		const bool r = ImGui::Button ("Remove", ImVec2 (bw ("Remove"), 0));
		if (f || a) { if (draft.Move (sel, f ? fore : aft)) selected = f ? fore : aft; }
		else if (r) { draft.Remove (sel); selected = -1; }
		else if (down && ship.SetDown (sel)) Reset ();
	} else Heading (draft.Items ().empty () ? "Bay empty" : "Drag to move, click to select");
	if (!ground.empty ()) {
		ImGui::AlignTextToFramePadding ();
		ImGui::TextColored (Colour (DIM), "On the ground");
		const bool changed = draft.Changed (ship.Bay ());
		int n = 0;
		for (auto &g : ground) {
			char label[96];
			std::snprintf (label, sizeof label, "Load %s, %.0f m##%s", draft.Type (g.type)->name.c_str (), g.dist, oapiGetVesselInterface (g.h)->GetName ());
			ImGui::SameLine (0, 8 * u);
			if (ImGui::GetCursorPosX () + ImGui::CalcTextSize (label, nullptr, true).x + 2 * ImGui::GetStyle ().FramePadding.x > left) { ImGui::TextColored (Colour (DIM), "and %d more", (int)ground.size () - n); break; }
			n++;
			const bool room = draft.Place (g.type) >= 0;
			ImGui::BeginDisabled (!open || changed || !room);
			const bool up = ImGui::Button (label);
			ImGui::EndDisabled ();
			if (open && (changed || !room) && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip (changed ? "Apply or undo changes first" : "No room in the bay");
			if (up) { if (ship.TakeUp (g.h)) Reset (); break; }
		}
	}
	ImGui::EndGroup ();

	ImGui::SameLine (left + gap);
	ImGui::BeginGroup ();
	ImGui::BeginChild ("##side", ImVec2 (side, 0));
	if (ship.HasWarpDrive ()) { WarpDrive (); ImGui::Dummy (ImVec2 (0, 2 * u)); }
	if (open || !ship.HasWarpDrive ()) {                      // (it fills the bay: in flight there is nothing to add)
		Heading ("Payloads");
		AddList (open);
		ImGui::Dummy (ImVec2 (0, 2 * u));
	}
	Heading ("Loadout");
	Sums ();
	ImGui::EndChild ();
	ImGui::EndGroup ();
	ImGui::EndChild ();

	ImGui::Separator ();
	ImGui::Dummy (ImVec2 (0, 2 * u));
	const bool changed = open && draft.Changed (ship.Bay ());
	bool balanced = true;
	for (double full : {0.0, 1.0}) { const double z = ship.CentreZ (draft, full); balanced &= z > CG_AFT - 0.01 && z < CG_FORE + 0.01; }
	ImGui::AlignTextToFramePadding ();
	if (!open) Heading (("View only: " + locked).c_str ());
	else if (!balanced) ImGui::TextColored (Colour (WARNING), "Out of balance: move or remove a payload");
	else if (changed) ImGui::TextColored (Colour (CAUTION), "Changes not applied");
	else ImGui::TextColored (Colour (GOOD), draft.Items ().empty () ? "Ready to load" : "Loaded");
	const float bw = 130 * u;
	ImGui::SameLine (ImGui::GetCursorPosX () + ImGui::GetContentRegionAvail ().x - 2 * bw - 8 * u);
	ImGui::BeginDisabled (!changed);
	if (ImGui::Button ("Undo changes", ImVec2 (bw, 0))) Reset ();
	ImGui::EndDisabled ();
	ImGui::SameLine (0, 8 * u);
	ImGui::BeginDisabled (!changed || !balanced);
	ImGui::PushStyleColor (ImGuiCol_Button, Colour (ACCENT)); ImGui::PushStyleColor (ImGuiCol_ButtonHovered, Colour (0x7AD3FF)); ImGui::PushStyleColor (ImGuiCol_ButtonActive, Colour (0x2FA6E2)); ImGui::PushStyleColor (ImGuiCol_Text, Colour (0x04131F));
	if (ImGui::Button ("Apply", ImVec2 (bw, 0)) && ship.LoadBay (draft)) Reset ();
	ImGui::PopStyleColor (4);
	ImGui::EndDisabled ();
}
