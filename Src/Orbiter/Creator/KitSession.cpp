// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the kit catalogue in the hangar (design 5, M2b) - the
// installed kits (Parts/, read once), Save copying the kit's values into
// the ship, and the offer of a newer kit's values when a ship made with an
// older one is opened (never taken silently). The Build workbench (M3)
// uses the catalogue and kit model through Kit.h and Installed ().
// =======================================================================

#include "Hangar.h"
#include "Kit.h"
#include "KitSession.h"
#include "Tech.h" // [r19]
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "Log.h"
#include <cstdio>

namespace creator {
namespace kit {

namespace {
	struct Offer {
		bool open = false;
		std::vector<Newer> parts;
	};
	Offer &O () { static Offer o; return o; }
}

const Catalogue &Installed ()
{
	static Catalogue c;
	static bool loaded = false;
	if (!loaded) {
		std::vector<std::string> problems;
		c.Load (".", &problems);
		for (const std::string &p : problems) LOGOUT_WARN ("Creator: parts kit: %s", p.c_str ());
		AddShapeTypes (c); // [shapes] (the shape primitives, as the kit "Shapes")
		std::string err; // [r19] the tech levels' profiles, from the catalogue's root (a Real or Future ship needs them)
		if (!tech::Load (".", &err)) LOGOUT_WARN ("Creator: tech levels: %s (Real and Future ships get the kit's values until it is read)", err.c_str ());
		loaded = true;
	}
	return c;
}

bool BeforeSave ()
{
	Hangar &h = H();
	{ // [shapes] the shapes' meshes in the ship's folder (gen/), none that no part names
		std::vector<std::string> notes;
		BakeShapes (h.doc.def, h.doc.Dir (), &notes);
		PruneShapes (h.doc.def, h.doc.Dir ());
		for (const std::string &n : notes) LOGOUT_WARN ("Creator: %s", n.c_str ());
	}
	bool any = false;
	for (const vdef::Part &p : h.doc.def.parts) if (IsKitPart (h.doc.def, p.id)) { any = true; break; }
	if (!any) return false;
	std::vector<std::string> notes;
	CopyKitValues (h.doc.def, Installed (), &notes);
	for (const std::string &n : notes) LOGOUT_WARN ("Creator: %s", n.c_str ());
	creator::Edited (); // (an undo step when it changed anything)
	return true;
}

void Opened ()
{
	// [accfixA] a ship saved on its belly before the stance rule took it (a stack built on decouplers): on its tail now,
	// an unsaved change (Fly saves it) - the editor's, not the author's: no undo step (fix 1)
	if (!H().doc.readOnly && Restance (H().doc.def, Installed ()) && H().doc.Amend ()) {
		printf ("Creator: a stack launch: its base made again, on its tail\n");
		creator::Changed ();
	}
	Offer &o = O();
	o.parts = NewerKit (H().doc.def, Installed ());
	o.open = !o.parts.empty () && !H().doc.readOnly;
	if (o.open) printf ("Creator: %d part(s) made with an older kit: the newer kit's values offered\n", (int)o.parts.size ());
}

void DrawOffer (const ImVec2 &ds)
{
	Offer &o = O();
	if (!o.open) return;
	const ui::Fonts &f = ui::GetFonts ();
	ImGui::SetNextWindowPos (ImVec2(ds.x * 0.5f, ui::Px (250)), 0, ImVec2(0.5f, 0.0f)); // [build] (below the view bar and the figures card)
	ImGui::SetNextWindowSize (ImVec2(ui::Px (560), 0));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
	ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (20), ui::Px (16)));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
	ImGui::Begin ("##kitnewer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor (2);
	ui::PushFont (f.strong, ui::SIZE_LARGE);
	ImGui::TextUnformatted ("A newer parts kit is installed");
	ui::PopFont ();
	std::string s;
	for (const Newer &n : o.parts) {
		char buf[256];
		std::string fl;
		for (const std::string &x : n.fields) fl += (fl.empty () ? "" : ", ") + x;
		snprintf (buf, sizeof (buf), "%s (%s): version %d, installed %d%s%s", n.part.c_str (), n.type.c_str (), n.has, n.installed,
			fl.empty () ? "" : ": changes ", fl.c_str ());
		ui::TextDim (buf);
	}
	ui::TextDim ("This ship keeps its own copy of the kit's values until you take the newer ones. Fields you edited are kept either way.");
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	float bh = ImGui::GetFrameHeight () * 1.4f, sp = ImGui::GetStyle().ItemSpacing.x;
	float bw = (ImGui::GetContentRegionAvail().x - sp) / 2.0f;
	if (ui::SecondaryButton ("Keep this ship's", ImVec2(bw, bh))) o.open = false;
	uianchor::SetItem ("hangar.kit.keep");
	ImGui::SameLine ();
	if (ui::PrimaryButton (ICON_LC_REFRESH_CW "  Take the newer kit's values", ImVec2(bw, bh))) {
		o.open = false;
		int n = TakeNewer (H().doc.def, Installed ());
		creator::Edited ();
		printf ("Creator: the newer kit's values taken (%d part(s))\n", n);
	}
	uianchor::SetItem ("hangar.kit.take");
	ImGui::End ();
}

} // namespace kit
} // namespace creator
