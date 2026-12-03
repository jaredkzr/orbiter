// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [refimg19] Creator mode: Shape mode's reference images (design 19, 7.2;
// task 4.4). Per flat view (Side, Top, Front) an image under the grid to
// trace a shape from: loaded from a PNG or JPG, scaled by two points on it
// and the metres between them, at an opacity; kept with the ship as an
// editor key the runtime ignores:
//   def.extra["creator"]["refImages"] = { "side": { "file": "ref/side.png",
//     "a": [x, y], "b": [x, y], "metres": 17.8, "opacity": 0.5,
//     "at": [a, b] }, ... }
// (a, b: points of the image [px]; at: where point a is in the pane [m]).
// Save copies each image into the ship's folder (<ship>/ref/<view>.<ext>)
// and writes its path relative to it. The checks here are pure (Creator.Model):
// a file's header is read for its kind and size; the pixels go to the
// graphics client's texture loader only to be drawn (ShapePanes.cpp).
// =======================================================================

#ifndef __CREATOR_REFIMAGES_H
#define __CREATOR_REFIMAGES_H

#include "nlohmann/json.hpp"
#include "imgui.h"
#include <string>

namespace creator {
namespace refimg {

	using json = nlohmann::ordered_json;
	constexpr int MAX_SIDE = 8192;            ///< [px] the largest side an image may have

	/// An image file's kind ("png", "jpg") and size from its header. False: missing, not a PNG or JPG; note says
	bool Header (const std::string &path, std::string &kind, int &w, int &h, std::string &note);
	/// The checks before an image is used: it exists, is a PNG or JPG, at most MAX_SIDE a side. False: note says
	bool Load (const std::string &path, std::string &note);
	/// An entry scaled: points a and b of the image [px] are metres apart. False: the points too close, no distance
	bool Calibrate (json &entry, const ImVec2 &a, const ImVec2 &b, double metres);
	/// An entry's scale [m per image px] (0: not scaled)
	double MetresPerPixel (const json &entry);
	/// An entry's file, resolved against the ship's folder (a relative path is the ship's)
	std::string Resolve (const std::string &file, const std::string &shipDir);
	/// The reference images (the editor key's object; null: none)
	const json *Entries (const json &defExtra);
	/// Each reference image copied into <shipDir>/ref/<view>.<ext>, its path made relative ("ref/side.png"). True:
	/// all there (none: nothing done); false: note says which could not be
	bool CopyIntoShip (json &defExtra, const std::string &shipDir, std::string &note);

} // namespace refimg
} // namespace creator

#endif // !__CREATOR_REFIMAGES_H
