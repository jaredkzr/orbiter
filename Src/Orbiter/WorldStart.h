// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] How a player's world begins, and which one opens: the places a
// new world can start at, its first save's text (a ship there, by day),
// and the note kept beside the worlds (<root>/Player.cfg): the world played
// last, and whether opening it was ever finished - a start that never was
// (an add-on, the graphics) is not tried again unasked. No Orbiter state.
// =======================================================================

#ifndef __WORLDSTART_H
#define __WORLDSTART_H

#include <string>
#include <vector>

namespace worldstart {

struct Place {
	std::string id, title, line, body;
	int where;               // what a ship needs to stand there (shiplist::Where)
	double lng, lat;         // [deg]
	std::string status;      // the ship's lines in the save ("" on an orbit)
	std::string camera;      // the camera's
};
const std::vector<Place> &Places ();

/// The first time at or after mjd that the sun stands high enough at the place, and is not setting
double DayTime (const Place &p, double mjd);
/// The first save: a ship of class cls named ship at the place, at mjd, its
/// tanks full (ground: its lines when it stands on the ground; first: its lines anywhere; shiplist::Ship)
std::string Text (const Place &p, const std::string &cls, const std::string &ship, double mjd, const std::vector<std::string> &ground = {}, const std::vector<std::string> &first = {});

/// a ship's name: prefix-01, -02, ... (taken: the names in use)
std::string ShipName (const std::string &prefix, const std::vector<std::string> &taken);

/// The planetary system a save asks for ("" none said)
std::string SystemOf (const std::string &savePath);

struct State {
	std::string world;       // the folder's name ("" none yet)
	bool opening = false;    // it was being opened when the program ended
};
State ReadState (const std::string &root);
void WriteState (const std::string &root, const State &s);

} // namespace worldstart

#endif // !__WORLDSTART_H
