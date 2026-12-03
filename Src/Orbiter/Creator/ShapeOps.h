// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [shapeops19] Creator mode: Shape mode's edits of a freeform loft (design
// 19, 7.2; task 4.2), pure on the loft's parameters (json; no drawing, no
// session: unit tested in Creator.Model). ShapeEdit.cpp and ShapeEditUI.cpp
// call them; a false return leaves the parameters as they were.
//
// A points loft (ShapeGen.h, [v2]): sections {at, raise, points: [{x, y,
// sharp?}]} (y from the raise), the same number of points on each; with
// "mirror" (the default) the points are the right half, top centre
// (x = 0) to bottom centre (x = 0). A section index sec counts from 0
// (aft); a point index idx from 0 (the top centre). Coordinates are the
// part's frame [m].
// =======================================================================

#ifndef __CREATOR_SHAPEOPS_H
#define __CREATOR_SHAPEOPS_H

#include "nlohmann/json.hpp"
#include <array>
#include <vector>

namespace creator {
namespace shapeedit {

	using json = nlohmann::ordered_json;

	/// The views a silhouette is dragged in (their values are panes::SIDE and panes::TOP)
	enum SilhouetteView { SIL_SIDE = 0, SIL_TOP = 1 };

	/// A loft of points sections (not superellipses)
	bool IsPoints (const json &p);
	/// A superellipse loft's sections turned into points (perHalf a half, shapegen::SectionToPoints); the rest
	/// kept. False: not a superellipse loft
	bool ToPoints (json &p, int perHalf = 16);
	/// The sections an edit changed (station, raise or points; as many sections before and after) no longer "on the
	/// skin": a split's section shapes the loft once edited (ShapeGen.h, "onSkin"); [fix1] those still on it made the
	/// skin at their stations again (their neighbours may have moved). Every op here does it
	void Touched (const json &before, json &after);
	/// A section fitted to a kit ring (an end "ring": the generator puts its points on the ring's circle)
	bool FittedSection (const json &p, int sec);

	/// Point idx of section sec to (x, y) (y from the raise). Soft select: the same point of every other
	/// section within softRadius along the spine moves by the same offset times (1 + cos (pi d / softRadius)) / 2
	/// (d its distance; fitted ends stay). Mirror: x >= 0, the centre points on the centre line. False (nothing
	/// changed): no such point, or an outline would cross itself
	bool MovePoint (json &p, int sec, int idx, double x, double y, double softRadius);
	/// [U13] A silhouette dragged to value (the part's frame):
	/// - Side: the section's top to value (above its centre, the raise: every point above it scaled in
	///   proportion) or its bottom (below: every point below);
	/// - Top: its widest point to value (|value|: the half-widths scaled; without mirror, the side of value's sign).
	/// softRadius: the sections around take the same stretch in part, as MovePoint's falloff
	bool MoveSilhouette (json &p, int view, int sec, double value, double softRadius = 0);
	/// A section's station to at, kept between its neighbours with the generator's gap (2 cm, 15 cm beside a ring
	/// end; at least 1 mm)
	bool MoveStation (json &p, int sec, double at);
	/// Point idx sharp (a chine) or smooth again, on every section
	bool ToggleSharp (json &p, int idx);
	/// The points idx of section sec scaled by (sx, sy) about their box's centre (mirror: x >= 0)
	bool ScalePoints (json &p, int sec, const std::vector<int> &idx, double sx, double sy);
	/// A section's outline (its points and the mirror flag) / put on another section of a loft of as many points
	bool CopyOutline (const json &p, int sec, json &clip);
	bool PasteOutline (json &p, int sec, const json &clip);
	/// The sections between from and to evened out: their points and raise straight between the two, by station
	bool BlendSections (json &p, int from, int to);
	/// An end section takes an outline (closed, the part's frame, the raise included): each point moved along its
	/// ray from the section's centre to where the ray meets the outline
	bool MatchNeighbour (json &p, int endSec, const std::vector<std::array<double, 2>> &outline);
	/// A point put on every section after point after, at t of the span (shapegen::InsertPoint) / point idx taken off
	bool InsertPoint (json &p, int after, double t);
	bool DeletePoint (json &p, int idx);
	/// Mirror within a section on (the right half kept: the outline must be symmetric within 1 mm) or off (the
	/// left half made from the right)
	bool SetMirror (json &p, bool mirror);
	/// A section added after sec (midway to the next, or before the last) / split there / deleted (the ends stay).
	/// A points loft's new section is the skin there, marked "onSkin" (the shape kept, part-way sharp points too)
	bool AddSection (json &p, int sec, bool split);
	bool DeleteSection (json &p, int sec);

} // namespace shapeedit
} // namespace creator

#endif // !__CREATOR_SHAPEOPS_H
