// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The player's worlds in one window: the list, a world's saves,
// new, save, save as, load, rename, duplicate, delete (asked first). Used
// over the world map (WorldShell) and, when no world can be opened, on the
// start screen (PlayerRun.cpp: no session then, nothing to save).
//
// The rule about saving, as the window states it: a world saves itself -
// every few minutes of flight, when a ship is left for the map, and before
// anything else opens (the last five are kept). "Save" makes one that
// stays until its world is deleted.
// =======================================================================

#ifndef __WORLDSWINDOW_H
#define __WORLDSWINDOW_H

#include "OrbiterAPI.h"
#include "ShipList.h"
#include "WorldStore.h"
#include "imgui.h"
#include <ctime>
#include <map>
#include <string>
#include <vector>

class Orbiter;

/// Pictures drawn in the user interface, loaded once and kept until released
class PictureCache {
public:
	explicit PictureCache (Orbiter *o): orbiter (o) {}
	~PictureCache () { Release (); }
	/// Draw a file's picture, filling w x h at the cursor (cropped); without one, icon on a dark field
	void Draw (const std::string &file, float w, float h, const char *icon, float rounding);
	void Release ();
private:
	struct Pic { SURFHANDLE s = nullptr; DWORD w = 0, h = 0; int retry = 0; };
	Orbiter *orbiter;
	std::map<std::string, Pic> pics;
};

class WorldsWindow {
public:
	enum Result { NONE, CLOSED, OPEN, LEAVE }; ///< OPEN: Path(); LEAVE: the open world was deleted (its folder goes once the session ends)

	explicit WorldsWindow (Orbiter *orbiter);
	/// the worlds read again; the open one (if a session runs) chosen; making: the new-world form
	void Show (bool making = false);
	/// The window over the view (centred); one frame
	Result Draw ();
	/// The save to open (absolute path)
	const std::string &Path () const { return path; }
	void Release () { pics.Release (); }
	/// One step back (Esc): a question, the form; false: nothing was open
	bool Back ();
	/// a mission was made of the world since the last time this was asked
	bool MissionMade () { const bool m = missionMade; missionMade = false; return m; }

private:
	void Scan ();
	const worlds::WorldInfo *Selected () const;
	bool IsOpen (const worlds::WorldInfo &w) const; ///< the session's world
	void DrawList ();
	void DrawWorld (Result &res);
	void DrawNew (Result &res);
	void DrawName (); ///< rename, duplicate, save as: the new name asked
	void DrawDelete (Result &res);
	void Open (const std::string &save, Result &res);

	Orbiter *orbiter;
	std::string root, path, sel, selSave, note, error;
	std::vector<worlds::WorldInfo> list;
	std::vector<worlds::SaveInfo> saves;
	std::vector<bool> good;          // (of saves: can be opened)
	std::vector<shiplist::Ship> ships;
	PictureCache pics;
	bool making = false, deleting = false;
	enum Ask { NO, RENAME, DUPLICATE, SAVEAS, MISSION } ask = NO;
	char name[64] = "", askName[64] = "";
	int place = 0, ship = 0;
	bool focusName = false;
	char about[2000] = ""; // (what a mission is about)
	bool missionMade = false;
};

namespace playerui {
/// an anchor's name (UiAnchor.h) made of a player's: no spaces in it
inline std::string Anchor (std::string s) { for (char &c : s) if (c == ' ') c = '_'; return s; }

	/// "24 Dec, 14:02"
	std::string When (std::time_t t);
	/// what a save is called: "Saved by you", "Autosave", "The start"
	const char *SaveLabel (const std::string &kind);
	/// the picture beside a save
	std::string SavePicture (const std::string &save);
	/// a window of the shell: panel colours, no title, fixed place (h 0: as high as its content). Then ImGui::End ()
	bool Begin (const char *id, float x, float y, float w, float h, float alpha = 0.95f);
	/// the full screen while something loads
	void Cover (const std::string &title, const char *kicker);
	/// spaced capitals into the current window; returns the width
	float Spaced (const char *text, float spacing, ImU32 col, float size, ImVec2 p);
	/// wrapped text in a palette colour (ui::Colour)
	void Wrapped (const std::string &s, int colour);
	/// a card's title; its big buttons (main: the one Enter presses); a sentence's capital (WorldShell.cpp)
	void Title (const std::string &s);
	bool Big (const char *label, bool main = true);
	std::string Capital (std::string s);
	/// "28.52° N, 80.67° W" [rad]
	std::string Coord (double lng, double lat);
}

#endif // !__WORLDSWINDOW_H
