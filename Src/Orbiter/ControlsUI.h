// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// What there is to see of the controls: the settings' Keys page, this ship's
// keys while their key is held (Tab), and the rows of the key sheet. All of it
// from the one table (ControlsHost).

#ifndef __CONTROLSUI_H
#define __CONTROLSUI_H

#include "OrbiterAPI.h"
#include "../Controls/Table.h"
#include <string>
#include <utility>
#include <vector>

class Orbiter;
class Vessel;

namespace controlsui {

struct Row {
	std::string label;
	std::vector<std::string> ids;                 // its functions, each with a key
};
struct Section { std::string title; std::vector<Row> rows; };

/// All that has a key now: the ship's functions first. (Rows of two functions that belong together.)
std::vector<Section> Sheet (Orbiter *o, Vessel *v);
/// The keys of a row as text, two spaces between two
std::string KeysOf (Orbiter *o, const Row &r);

/// The settings' page: groups, search, two keys for each function, the two layouts
class KeysPage {
public:
	void Draw (Orbiter *o);
private:
	void Function (Orbiter *o, const controls::Function &f, float w);
	void Assign (Orbiter *o);
	std::string group = "Attitude";
	char filter[64] = "";
	std::string id;                               // being given a key
	int slot = 0;
	controls::Combo key;                          // pressed: asked whether to swap
	std::vector<std::string> taken;               // ... with these
	bool open = false, reset = false;
};

/// This ship's keys, as long as their key is held; and how far quick load is
class Overlay: public ImGuiDialog {
public:
	Overlay (): ImGuiDialog ("Keys") { active = true; }
	void OnDraw () override {}
	void Display () override;
};
/// The bar of quick load, while its key is held (over everything)
void LoadBar (Orbiter *o);

} // namespace controlsui

#endif // !__CONTROLSUI_H
