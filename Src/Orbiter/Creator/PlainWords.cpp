// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [guided] Conditions in plain words (PlainWords.h).

#include "PlainWords.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "imgui.h"
#include <cfloat>

namespace creator {
namespace plainwords {

bool Condition (const char *label, std::string &expr, const std::vector<cockpit::Choice> &choices,
	const vdef::VesselDef &def, const char *emptyWords, const char *anchor)
{
	bool changed = false;
	ImGui::PushID (label);
	if (label && *label) {
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (label);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	std::string preview = emptyWords;
	bool known = expr.empty ();
	for (const auto &c : choices) if (c.expr == expr) { preview = c.words; known = true; }
	if (!known) preview = cockpit::Words (def, expr);
	ImVec2 p = ImGui::GetCursorScreenPos ();
	float w = ImGui::GetContentRegionAvail ().x;
	if (anchor) uianchor::Set (anchor, p.x + w * 0.5f, p.y + ImGui::GetFrameHeight () * 0.5f);
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ui::BeginCombo ("##cond", preview.c_str ())) {
		if (ui::ComboItem (emptyWords, expr.empty ())) { expr.clear (); changed = true; }
		if (!known && ui::ComboItem (preview.c_str (), true)) {}
		std::string group;
		for (const auto &c : choices) {
			if (c.group != group) { group = c.group; ui::TextDim ("%s", group.c_str ()); }
			ImGui::PushID (c.expr.c_str ());
			if (ui::ComboItem (c.words.c_str (), c.expr == expr)) { expr = c.expr; changed = true; }
			ImGui::PopID ();
		}
		ui::EndCombo ();
	}
	ImGui::PopID ();
	return changed;
}

bool Condition (const char *label, std::string &expr, const vdef::VesselDef &def, const char *emptyWords, const char *anchor)
{
	return Condition (label, expr, cockpit::LampChoices (def), def, emptyWords, anchor);
}

std::string Target (const vdef::VesselDef &def, const std::string &t)
{
	if (t.compare (0, 7, "switch:") == 0) {
		const vdef::Switch *s = def.FindSwitch (t.substr (7));
		return (s && !s->label.empty () ? s->label : t.substr (7)) + " switch";
	}
	if (t.compare (0, 6, "state:") == 0) {
		for (const auto &s : def.states) if (s.id == t.substr (6)) return s.label.empty () ? s.id : s.label;
		return t.substr (6);
	}
	if (t.compare (0, 5, "anim:") == 0) return t.substr (5);
	if (t.compare (0, 6, "group:") == 0) return t.substr (6) + " engines";
	if (t.compare (0, 5, "tank:") == 0) return "tank " + t.substr (5);
	if (t.compare (0, 4, "nav:") == 0) return cockpit::Words (def, t);
	return t;
}

} // namespace plainwords
} // namespace creator
