// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [guided] Creator mode: the guide card (design 5, 1 and 1.1; M11).
// At the Guided level the guide names the next step: in Build and
// Systems a card over the checks (the steps ticked on the left, the step
// to do now on the right with Go there, Skip this step, Hide the guide),
// elsewhere one line that opens it. Skipped steps and a hidden guide are
// kept with the ship (GuideModel.h).
// =======================================================================

#include "GuideUI.h"
#include "Hangar.h"
#include "Kit.h"
#include "KitSession.h"
#include "FlightLog.h"
#include "FlightsModel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "ShapeEdit.h" // [r19] (Shape mode's part: the one-line guide's step held while it is shaped)
#include "ShapePanes.h" // [r19] (its place)
#include <set>
#include "imgui_internal.h"
#include <cfloat>

namespace creator {
namespace guideui {

namespace {
	struct State {
		bool collapsed = true;   // Build, Systems: the card folded to its line ([layout19] at first: one line, design 19, 6.1)
		bool expanded = false;   // elsewhere: the line opened to the card
		int flights = 0;
		int versions = 0;        // [r19] (the definitions flown: the flights' distinct hashes)
		double flightsAt = -1;   // (the flights counted then: once a second)
		std::string flightsOf;
		std::string shapeStep, shapeOf; // [r19] Shape mode's one line: the step held while a part is shaped (shapeOf: the
		                                //   ship's definition and the part); cleared whenever the line is not drawn
		void ReleaseShapeStep () { shapeStep.clear (), shapeOf.clear (); }
	};
	State &S () { static State s; return s; }

	const char *BenchName (int w)
	{
		static const char *n[] = { "Build", "Systems", "Stages", "Cockpit", "Flights" };
		return w >= 0 && w < 5 ? n[w] : "";
	}

	int Flights ()
	{
		State &s = S ();
		double t = ImGui::GetTime ();
		std::string dir = flightlog::FlightsDir (H().doc.Dir ());
		if (s.flightsOf != dir || t - s.flightsAt > 1.0) {
			std::vector<flights::Row> rows = flights::List (dir);
			s.flights = (int)rows.size ();
			std::set<std::string> hashes; // [r19]
			for (const flights::Row &r : rows) if (!r.hash.empty ()) hashes.insert (r.hash);
			s.versions = (int)hashes.size ();
			s.flightsAt = t;
			s.flightsOf = dir;
		}
		return s.flights;
	}

	bool BeginCard (const char *id, ImVec2 pos, ImVec2 size)
	{
		ImGui::SetNextWindowPos (pos);
		ImGui::SetNextWindowSize (size);
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 0.97f));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::ACCENT, 0.35f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (12)));
		bool r = ImGui::Begin (id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor (2);
		if (r) ui::BringToFront (); // (over a workbench's own panels: Flights covers the view)
		return r;
	}
	void Header (const char *text)
	{
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text (ICON_LC_COMPASS "  GUIDE: %s", text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	std::string Upper (std::string s) { for (char &c : s) c = (char)toupper ((unsigned char)c); return s; }

	void Edit (std::function<void (vdef::VesselDef &)> f)
	{
		if (H().doc.readOnly) return;
		f (H().doc.def);
		Edited ();
	}
}

std::vector<guide::Step> Steps ()
{
	guide::Facts f;
	const Figures &fg = H().fig;
	if (fg.hasMain) f.twr = fg.twrMain;
	f.flights = Flights ();
	f.versions = S ().versions; // [r19] (counted with the flights)
	f.balanced = H().balanced; // [r19] (Changed: the checks' margin)
	f.staged = stages::Staged ();
	return guide::Steps (H().doc.def, &kit::Installed (), f);
}

void DrawSteps (const std::vector<guide::Step> &steps)
{
	int cur = guide::Current (steps);
	for (size_t i = 0; i < steps.size (); i++) {
		const guide::Step &st = steps[i];
		bool now = (int)i == cur;
		const char *icon = st.done ? ICON_LC_CIRCLE_CHECK : st.skipped ? ICON_LC_CIRCLE_SLASH : now ? ICON_LC_CIRCLE_DOT : ICON_LC_CIRCLE;
		ui::Colour c = st.done ? ui::SUCCESS : now ? ui::ACCENT : ui::TEXT_FAINT;
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (c));
		ImGui::TextUnformatted (icon);
		ImGui::PopStyleColor ();
		ImGui::SameLine ();
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (now ? ui::TEXT : st.done ? ui::TEXT_DIM : ui::TEXT_FAINT));
		ImGui::TextUnformatted (st.title.c_str ());
		ImGui::PopStyleColor ();
		uianchor::SetItem (("guide.step." + st.id).c_str ());
	}
}

void ChecksLine ()
{
	Hangar &h = H();
	int bench = stages::GetBench ();
	if (stages::Full () || guide::Hidden (h.doc.def) || bench == guide::BUILD || bench == guide::SYSTEMS || bench == guide::FLIGHTS || S ().expanded) return;
	std::vector<guide::Step> steps = Steps ();
	int cur = guide::Current (steps);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
	ImGui::TextUnformatted (ICON_LC_COMPASS);
	ImGui::PopStyleColor ();
	ImGui::SameLine ();
	if (cur >= 0) ImGui::Text ("Step %d of %d: %s", cur + 1, (int)steps.size (), steps[cur].title.c_str ());
	else ImGui::TextUnformatted ("Guide: all done");
	ImGui::SameLine ();
	ImGui::SetCursorPosY (ImGui::GetCursorPosY () - ui::Px (4));
	if (ui::SecondaryButton ("Show##guide")) S ().expanded = true;
	uianchor::SetItem ("guide.show");
	ImGui::SameLine ();
}

namespace {
	float stripH = 0, usedH = 0; // [layout19] (this frame's)
	// (for the input tests: the step to do now, when it changes)
	void LogStep (const std::vector<guide::Step> &steps, int cur)
	{
		static std::string last;
		std::string now = cur >= 0 ? steps[cur].id : std::string ("done");
		if (now != last) { oapiWriteLogV ("Creator: guide step %s", now.c_str ()); last = now; }
	}
}
float StripHeight () { return stripH; }
float Height () { return usedH; }

void Draw (const stages::Layout &l)
{
	Hangar &h = H();
	stripH = usedH = 0; // [layout19]
	S ().ReleaseShapeStep (); // [r19] fix1 (out of Shape mode: the next visit holds the step to do then)
	if (stages::Full () || guide::Hidden (h.doc.def)) return;
	State &s = S ();
	std::vector<guide::Step> steps = Steps ();
	int cur = guide::Current (steps);
	LogStep (steps, cur);
	int bench = stages::GetBench ();
	bool home = bench == guide::BUILD || bench == guide::SYSTEMS;
	bool full = home ? !s.collapsed : s.expanded;
	float x = l.lw + l.m * 2, w = l.ds.x - l.rw - l.lw - l.m * 4;
	float bottom = l.ds.y - l.m - l.chkH - l.m;
	std::string title = guide::Title (h.doc.def, &kit::Installed ());
	int ndone = 0;
	for (const auto &st : steps) if (st.done || st.skipped) ndone++;
	if (!full && bench != guide::FLIGHTS && !home) return; // (Stages, Cockpit: the line is in the checks bar, ChecksLine)
	if (!full) {
		// [layout19] one line, a strip at the foot of the view: the step to do now (its words cut to the
		// line), Skip for an optional step, Show; a click on it opens the card
		float lw = std::min (w, ui::Px (1000)), lh = ui::Px (42);
		float lx = x + (w - lw) * 0.5f, ly = bottom - lh;
		stripH = lh / ui::Scale (), usedH = lh;
		if (!BeginCard ("##guideline", ImVec2(lx, ly), ImVec2(lw, lh))) { ImGui::End (); return; }
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		const ui::Fonts &f = ui::GetFonts ();
		float cy = ly + lh * 0.5f, tx = lx + ui::Px (16);
		ui::PushFont (f.medium, ui::SIZE_BODY);
		dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::ACCENT), ICON_LC_COMPASS);
		tx += ImGui::CalcTextSize (ICON_LC_COMPASS).x + ui::Px (10);
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
		std::string n = cur >= 0 ? "STEP " + std::to_string (cur + 1) + " OF " + std::to_string (steps.size ()) : std::string ("GUIDE");
		dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), n.c_str ());
		tx += ImGui::CalcTextSize (n.c_str ()).x + ui::Px (12);
		ui::PopFont ();
		ui::PushFont (f.strong, ui::SIZE_BODY - 1);
		std::string t = cur >= 0 ? steps[cur].title : std::string ("All done: fly, tune, fly again");
		dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT), t.c_str ());
		tx += ImGui::CalcTextSize (t.c_str ()).x + ui::Px (14);
		ui::PopFont ();
		bool opt = cur >= 0 && steps[cur].optional; // [impl18] (an optional step: skipped from the line too)
		float btnW = ui::Px (opt ? 150 : 84);
		float textEnd = lx + lw - btnW - ui::Px (12);
		if (cur >= 0 && tx < textEnd - ui::Px (40)) { // (the step's words, cut to the line)
			ui::PushFont (f.body, ui::SIZE_SMALL);
			std::string words = steps[cur].text;
			float ell = ImGui::CalcTextSize ("...").x;
			bool cut = tx + ImGui::CalcTextSize (words.c_str ()).x > textEnd;
			dl->PushClipRect (ImVec2(tx, ly), ImVec2(cut ? textEnd - ell : textEnd, ly + lh), true);
			dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), words.c_str ());
			dl->PopClipRect ();
			if (cut) dl->AddText (ImVec2(textEnd - ell, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), "...");
			ui::PopFont ();
		}
		uianchor::Set ("guide.strip", lx + lw * 0.3f, cy);
		ImGui::SetCursorScreenPos (ImVec2(lx + lw - btnW, cy - ImGui::GetFrameHeight () * 0.5f));
		if (opt) {
			if (ui::SecondaryButton ("Skip")) { std::string id = steps[cur].id; Edit ([&](vdef::VesselDef &d) { guide::Skip (d, id); }); }
			uianchor::SetItem ("guide.skipline");
			ImGui::SameLine ();
		}
		if (ui::SecondaryButton (ICON_LC_CHEVRON_UP " Show")) { if (home) s.collapsed = false; else s.expanded = true; }
		uianchor::SetItem ("guide.show");
		// (a click on the strip, off its buttons, opens it too)
		if (ImGui::IsWindowHovered () && !ImGui::IsAnyItemHovered () && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) { if (home) s.collapsed = false; else s.expanded = true; }
		ImGui::End ();
		return;
	}
	// the card: the steps on the left, the one to do now on the right
	float ch = std::max (ui::Px (150), ImGui::GetTextLineHeightWithSpacing () * (float)steps.size () + ui::Px (52));
	usedH = ch; // [layout19]
	if (!BeginCard ("##guidecard", ImVec2(x, bottom - ch), ImVec2(w, ch))) { ImGui::End (); return; }
	float half = (ImGui::GetContentRegionAvail ().x - ui::Px (20)) * 0.5f;
	ImGui::BeginGroup ();
	Header (Upper (title).c_str ());
	DrawSteps (steps);
	ImGui::EndGroup ();
	ImGui::SameLine (half + ui::Px (36));
	ImGui::BeginGroup ();
	ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + half);
	if (cur >= 0) {
		const guide::Step &st = steps[cur];
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted (st.title.c_str ());
		ui::PopFont ();
		uianchor::SetItem ("guide.now");
		ui::TextDim ("%s", st.text.c_str ());
		ImGui::Dummy (ImVec2(0, ui::Px (4)));
		if (st.where >= 0 && st.where != bench) {
			std::string go = std::string (ICON_LC_ARROW_RIGHT "  Go to ") + BenchName (st.where);
			if (ui::PrimaryButton (go.c_str ())) stages::SetBench ((stages::Bench)st.where);
			uianchor::SetItem ("guide.go");
			ImGui::SameLine ();
		}
		if (ui::SecondaryButton (st.optional ? "Skip this step" : "Skip it for now")) { std::string id = st.id; Edit ([&](vdef::VesselDef &d) { guide::Skip (d, id); }); }
		uianchor::SetItem ("guide.skip");
		ImGui::SameLine ();
	} else {
		ui::PushFont (ui::GetFonts ().strong, ui::SIZE_LARGE);
		ImGui::TextUnformatted ("All done");
		ui::PopFont ();
		ui::TextDim ("Fly, read the report in Flights, change one thing, fly again. Goals in Flights say when it is good enough.");
		if (ndone < (int)steps.size ()) (void)0;
	}
	if (ui::SecondaryButton (ICON_LC_X "  Hide the guide")) Edit ([](vdef::VesselDef &d) { guide::Hide (d, true); });
	uianchor::SetItem ("guide.hide");
	ImGui::SameLine ();
	if (ui::IconButton (ICON_LC_CHEVRON_DOWN, "Fold the guide to one line", false)) { if (home) s.collapsed = true; else s.expanded = false; }
	uianchor::SetItem ("guide.fold");
	ImGui::PopTextWrapPos ();
	ImGui::EndGroup ();
	ImGui::End ();
}

float ShapeLineHeight ()
{
	return stages::Full () || guide::Hidden (H().doc.def) ? 0.0f : ui::Px (40);
}

void DrawShapeLine ()
{
	stripH = usedH = 0;
	State &s = S ();
	if (ShapeLineHeight () <= 0 || !shapeedit::Active ()) { s.ReleaseShapeStep (); return; } // [r19] fix1 (not drawn: nothing held)
	std::vector<guide::Step> steps = Steps ();
	int cur = guide::Current (steps);
	LogStep (steps, cur);
	// the step held: the one to do as this visit to Shape mode on this part began (a step shaping finishes shows its
	// tick here, not the next one's title); another part, another ship, a new visit or the step gone (skipped) takes
	// the one to do now
	const std::string part = H().doc.path + "#" + shapeedit::S ().part;
	const guide::Step *st = nullptr;
	if (s.shapeOf == part) for (const guide::Step &x : steps) if (x.id == s.shapeStep && !x.skipped) st = &x;
	if (!st) {
		s.shapeOf = part;
		s.shapeStep = cur >= 0 ? steps[cur].id : std::string ();
		st = cur >= 0 ? &steps[cur] : nullptr;
	}
	int n = 0;
	for (size_t i = 0; i < steps.size (); i++) if (st && &steps[i] == st) n = (int)i + 1;
	ImVec4 r = panes::ShapeGuideRect ();
	ImVec2 p0 (r.x, r.y), sz (r.z - r.x, r.w - r.y);
	if (sz.x <= 0 || sz.y <= 0) return;
	if (!BeginCard ("##guideshape", p0, sz)) { ImGui::End (); return; }
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const ui::Fonts &f = ui::GetFonts ();
	float cy = p0.y + sz.y * 0.5f, tx = p0.x + ui::Px (14), x1 = p0.x + sz.x - ui::Px (14);
	bool done = st ? st->done : true;
	// the tick (or the step's dot) at the right; the compass, "n/N" and the title at the left, cut to the line
	const char *tick = done ? ICON_LC_CIRCLE_CHECK : ICON_LC_CIRCLE_DOT;
	ui::PushFont (f.medium, ui::SIZE_BODY);
	float tw = ImGui::CalcTextSize (tick).x;
	dl->AddText (ImVec2(x1 - tw, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (done ? ui::SUCCESS : ui::ACCENT), tick);
	if (done) uianchor::Set ("guide.shapeline.done", x1 - tw * 0.5f, cy);
	dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::ACCENT), ICON_LC_COMPASS);
	tx += ImGui::CalcTextSize (ICON_LC_COMPASS).x + ui::Px (8);
	ui::PopFont ();
	x1 -= tw + ui::Px (10);
	dl->PushClipRect (ImVec2(p0.x, p0.y), ImVec2(x1, p0.y + sz.y), true);
	if (st) {
		ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
		std::string k = std::to_string (n) + "/" + std::to_string (steps.size ());
		dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (ui::TEXT_DIM), k.c_str ());
		tx += ImGui::CalcTextSize (k.c_str ()).x + ui::Px (8);
		ui::PopFont ();
	}
	ui::PushFont (f.strong, ui::SIZE_SMALL);
	std::string t = st ? st->title : std::string ("Guide: all done");
	dl->AddText (ImVec2(tx, cy - ImGui::GetFontSize () * 0.5f), ui::Col32 (done ? ui::TEXT_DIM : ui::TEXT), t.c_str ());
	ui::PopFont ();
	dl->PopClipRect ();
	uianchor::Set ("guide.shapeline", p0.x + sz.x * 0.4f, cy);
	if (st) uianchor::Set (("guide.shapeline." + st->id).c_str (), p0.x + sz.x * 0.4f, cy);
	if (ImGui::IsWindowHovered () && st) ImGui::SetTooltip ("%s", st->text.c_str ()); // (the step's words: the card's, in Assemble)
	ImGui::End ();
}

} // namespace guideui
} // namespace creator
